#include <hal/video.h>
#include <nxdk/mount.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "config.h"
#include "disc.h"
#include "fatx_name.h"
#include "fs.h"
#include "gfx.h"
#include "input.h"
#include "layout.h"
#include "xdvdfs.h"
#include "progress.h"
#include "rip.h"
#include "tray.h"

#define CONFIG_FILE "D:\\dvd2xiso.ini"
/* Used when no configuration file exists yet: E: is the standard data
 * partition and most loaders scan E:\Games. */
#define DEFAULT_ROOT "E:\\Games"

#define BROWSER_MAX 256
#define BROWSER_ROWS 18
#define REDRAW_INTERVAL_MS 250
#define TRAY_POLL_MS 200
/* The drive needs a few seconds to spin up and authenticate a new disc. */
#define DETECT_ATTEMPTS 8
#define DETECT_RETRY_MS 1000

#define SMC_ADDRESS 0x20
#define SMC_TRAY_COMMAND 0x0C
#define SMC_TRAY_EJECT 0
#define SMC_TRAY_LOAD 1

#define COLOR_BG 0xFF101410u
#define COLOR_BAR 0xFF1E6E1Eu
#define COLOR_TEXT 0xFFE8ECE8u
#define COLOR_DIM 0xFF8A948Au
#define COLOR_ACCENT 0xFF5CDC48u
#define COLOR_ERROR 0xFFFF6A5Au
#define COLOR_TRACK 0xFF2A322Au

enum screen {
    SCREEN_MAIN,
    SCREEN_SETTINGS,
    SCREEN_BROWSER,
    SCREEN_RIP,
    SCREEN_RESULT,
};

enum detect_state {
    DETECT_IDLE,
    DETECT_PENDING,
    DETECT_DONE,
    DETECT_FAILED,
};

struct drive {
    enum tray_phase phase;
    bool raw_valid;
    struct tray_raw raw;
    DWORD next_poll;
    enum detect_state detect;
    int attempts;
    DWORD next_attempt;
};

struct browser {
    /* The top level lists drives; below it, path names a folder. */
    bool at_drives;
    char path[PATH_MAX_LEN];
    char names[BROWSER_MAX][FATX_NAME_MAX + 1];
    int count;
    int selected;
    int top;
};

struct app {
    enum screen screen;
    struct config cfg;
    char message[160];
    uint32_t message_color;

    struct drive drive;
    bool disc_ready;
    struct disc disc;
    struct disc_error disc_error;
    char stem[FATX_STEM_MAX + 1];
    struct layout full;
    struct layout rebuilt;
    struct layout_result rebuilt_result;

    int settings_selected;
    struct browser browser;
    struct rip rip;
    bool rip_ok;
    struct duration_ms rip_time;
};

static struct app app;

static void set_message(uint32_t color, const char *text)
{
    snprintf(app.message, sizeof(app.message), "%s", text);
    app.message_color = color;
}

static void load_config(void)
{
    strcpy(app.cfg.root, DEFAULT_ROOT);
    app.cfg.mode = OUTPUT_REBUILT;
    FILE *f = fopen(CONFIG_FILE, "rb");
    if (!f)
        return;
    char text[CONFIG_TEXT_MAX];
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';

    struct config parsed;
    enum config_error err = config_parse(text, &parsed);
    if (err == CONFIG_OK) {
        app.cfg = parsed;
    } else {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s: %s; using %s", CONFIG_FILE, config_error_name(err), DEFAULT_ROOT);
        set_message(COLOR_ERROR, msg);
    }
}

static bool save_config(void)
{
    char text[CONFIG_TEXT_MAX];
    if (!config_format(&app.cfg, text, sizeof(text)))
        return false;
    FILE *f = fopen(CONFIG_FILE, "wb");
    if (!f)
        return false;
    bool ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

static void forget_disc(void)
{
    if (app.disc_ready) {
        layout_free(&app.full);
        layout_free(&app.rebuilt);
        disc_close(&app.disc);
    }
    app.disc_ready = false;
}

/* The image the configured mode produces, or NULL when it cannot be made. */
static const struct layout *output_layout(void)
{
    if (!app.disc_ready)
        return NULL;
    if (app.cfg.mode == OUTPUT_FULL)
        return app.full.total.value ? &app.full : NULL;
    return app.rebuilt_result.kind == LAYOUT_OK ? &app.rebuilt : NULL;
}

static void request_detect(void)
{
    forget_disc();
    app.drive.detect = DETECT_PENDING;
    app.drive.attempts = 0;
    app.drive.next_attempt = GetTickCount();
}

static void poll_tray(void)
{
    struct drive *d = &app.drive;
    DWORD now = GetTickCount();
    if ((LONG)(now - d->next_poll) < 0)
        return;
    d->next_poll = now + TRAY_POLL_MS;

    ULONG raw;
    d->raw_valid = NT_SUCCESS(HalReadSMCTrayState(&raw, NULL));
    if (!d->raw_valid)
        return;
    d->raw.value = raw;
    enum tray_phase next = tray_phase_next(d->raw, d->phase);
    if (next == TRAY_PHASE_MEDIA && d->phase != TRAY_PHASE_MEDIA)
        request_detect();
    if (next != TRAY_PHASE_MEDIA && next != d->phase) {
        forget_disc();
        d->detect = DETECT_IDLE;
    }
    d->phase = next;
}

/* Blocks while the drive spins up; call after the "Detecting" frame is shown. */
static void detect_step(void)
{
    struct drive *d = &app.drive;
    if (d->detect != DETECT_PENDING || (LONG)(GetTickCount() - d->next_attempt) < 0)
        return;
    app.disc_error = disc_open(&app.disc);
    app.disc_ready = app.disc_error.kind == DISC_ERR_NONE;
    if (app.disc_ready) {
        fatx_stem_from_title(app.stem, app.disc.xbe.title, app.disc.xbe.title_id);
        /* A full layout is a single segment and only fails on an empty partition. */
        layout_full(app.disc.sectors, &app.full);
        app.rebuilt_result = layout_rebuilt(disc_read_sectors, &app.disc, app.disc.sectors, &app.rebuilt);
        d->detect = DETECT_DONE;
        set_message(COLOR_TEXT, "");
    } else if (++d->attempts >= DETECT_ATTEMPTS) {
        d->detect = DETECT_FAILED;
    } else {
        d->next_attempt = GetTickCount() + DETECT_RETRY_MS;
    }
}

static bool tray_is_open(void)
{
    return app.drive.phase == TRAY_PHASE_OPEN || app.drive.phase == TRAY_PHASE_OPENING;
}

/* Detection is offered when a disc may be present, including tray values
 * the phase table does not know. */
static bool may_detect(void)
{
    enum tray_phase p = app.drive.phase;
    return p == TRAY_PHASE_MEDIA || p == TRAY_PHASE_MOVING || p == TRAY_PHASE_UNKNOWN;
}

static void toggle_tray(void)
{
    bool open = tray_is_open();
    forget_disc();
    app.drive.detect = DETECT_IDLE;
    HalWriteSMBusValue(SMC_ADDRESS, SMC_TRAY_COMMAND, FALSE, open ? SMC_TRAY_LOAD : SMC_TRAY_EJECT);
}

static const char *drive_status(uint32_t *color)
{
    *color = COLOR_TEXT;
    if (!may_detect() || app.drive.detect == DETECT_IDLE)
        return tray_phase_name(app.drive.phase);
    switch (app.drive.detect) {
    case DETECT_PENDING:
        return "Detecting";
    case DETECT_DONE:
        *color = COLOR_ACCENT;
        return "Detected";
    case DETECT_FAILED:
        *color = COLOR_ERROR;
        return "Unreadable disc";
    case DETECT_IDLE:
        break;
    }
    return tray_phase_name(app.drive.phase);
}

static int compare_names(const void *a, const void *b)
{
    return _stricmp((const char *)a, (const char *)b);
}

static void browser_load(void)
{
    struct browser *b = &app.browser;
    b->count = b->selected = b->top = 0;

    if (b->at_drives) {
        static const char drives[] = "EFG";
        for (const char *d = drives; *d; d++) {
            char root[4] = {*d, ':', '\\', '\0'};
            ULARGE_INTEGER avail, total, free_total;
            if (nxIsDriveMounted(*d) && GetDiskFreeSpaceExA(root, &avail, &total, &free_total))
                snprintf(b->names[b->count++], sizeof(b->names[0]), "%c:", *d);
        }
        return;
    }

    char pattern[PATH_MAX_LEN + 2];
    snprintf(pattern, sizeof(pattern), "%s\\*", b->path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && b->count < BROWSER_MAX)
            snprintf(b->names[b->count++], sizeof(b->names[0]), "%s", fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    qsort(b->names, (size_t)b->count, sizeof(b->names[0]), compare_names);
}

static void browser_open(void)
{
    struct browser *b = &app.browser;
    snprintf(b->path, sizeof(b->path), "%s", app.cfg.root);
    b->at_drives = false;
    /* A missing configured folder starts the browser at the drive list. */
    b->at_drives = !fs_dir_exists(b->path);
    browser_load();
    app.screen = SCREEN_BROWSER;
}

static void browser_move(int delta)
{
    struct browser *b = &app.browser;
    if (b->count == 0)
        return;
    b->selected += delta;
    if (b->selected < 0)
        b->selected = 0;
    if (b->selected >= b->count)
        b->selected = b->count - 1;
    if (b->selected < b->top)
        b->top = b->selected;
    if (b->selected >= b->top + BROWSER_ROWS)
        b->top = b->selected - BROWSER_ROWS + 1;
}

static void browser_input(enum button btn)
{
    struct browser *b = &app.browser;
    switch (btn) {
    case BUTTON_UP:
        browser_move(-1);
        break;
    case BUTTON_DOWN:
        browser_move(1);
        break;
    case BUTTON_LEFT:
        browser_move(-BROWSER_ROWS);
        break;
    case BUTTON_RIGHT:
        browser_move(BROWSER_ROWS);
        break;
    case BUTTON_A:
        if (b->count == 0)
            break;
        if (b->at_drives) {
            snprintf(b->path, sizeof(b->path), "%s", b->names[b->selected]);
            b->at_drives = false;
        } else if (!path_join(b->path, sizeof(b->path), b->names[b->selected])) {
            set_message(COLOR_ERROR, "Path too long");
            break;
        }
        browser_load();
        break;
    case BUTTON_B:
        if (b->at_drives) {
            app.screen = SCREEN_SETTINGS;
        } else {
            b->at_drives = !path_parent(b->path);
            browser_load();
        }
        break;
    case BUTTON_START:
        if (b->at_drives)
            break;
        snprintf(app.cfg.root, sizeof(app.cfg.root), "%s", b->path);
        if (save_config())
            set_message(COLOR_ACCENT, "Destination saved");
        else
            set_message(COLOR_ERROR, "Destination set, but " CONFIG_FILE " could not be written");
        app.screen = SCREEN_SETTINGS;
        break;
    default:
        break;
    }
}

#define SETTINGS_ITEMS 2

static void settings_input(enum button btn)
{
    switch (btn) {
    case BUTTON_UP:
    case BUTTON_DOWN:
        app.settings_selected = (app.settings_selected + 1) % SETTINGS_ITEMS;
        break;
    case BUTTON_A:
    case BUTTON_LEFT:
    case BUTTON_RIGHT:
        if (app.settings_selected == 0) {
            if (btn == BUTTON_A)
                browser_open();
            break;
        }
        app.cfg.mode = app.cfg.mode == OUTPUT_REBUILT ? OUTPUT_FULL : OUTPUT_REBUILT;
        if (!save_config())
            set_message(COLOR_ERROR, "Mode set, but " CONFIG_FILE " could not be written");
        break;
    case BUTTON_B:
        app.screen = SCREEN_MAIN;
        break;
    default:
        break;
    }
}

static void start_rip(void)
{
    if (!app.disc_ready) {
        if (may_detect())
            request_detect();
        return;
    }
    const struct layout *layout = output_layout();
    if (!layout) {
        char msg[128];
        if (app.cfg.mode == OUTPUT_FULL)
            snprintf(msg, sizeof(msg), "Game partition is empty");
        else
            snprintf(msg, sizeof(msg), "Cannot rebuild: %s at sector %lu. Use Full in settings.",
                     layout_error_name(app.rebuilt_result.kind), (unsigned long)app.rebuilt_result.sector.value);
        set_message(COLOR_ERROR, msg);
        return;
    }
    struct rip_error err = rip_begin(&app.rip, &app.disc, layout, app.cfg.root, app.stem);
    if (err.kind != RIP_ERR_NONE) {
        rip_abort(&app.rip);
        char msg[128];
        rip_describe(err, msg, sizeof(msg));
        set_message(COLOR_ERROR, msg);
        return;
    }
    set_message(COLOR_TEXT, "");
    app.screen = SCREEN_RIP;
}

static void draw_frame(const char *heading, const char *help)
{
    gfx_clear(COLOR_BG);
    gfx_rect(0, 0, GFX_WIDTH, 40, COLOR_BAR);
    gfx_text(40, 12, COLOR_TEXT, "dvd2xiso");
    gfx_text(GFX_WIDTH - 40 - (int)strlen(heading) * GFX_CHAR_WIDTH, 12, COLOR_TEXT, heading);
    gfx_rect(0, GFX_HEIGHT - 40, GFX_WIDTH, 40, COLOR_TRACK);
    gfx_text(40, GFX_HEIGHT - 28, COLOR_DIM, help);
    if (app.message[0])
        gfx_text(40, GFX_HEIGHT - 64, app.message_color, app.message);
}

static void draw_title(int x, int y)
{
    if (app.disc.image.present) {
        gfx_image(x, y, 128, 128, app.disc.image.pixels, app.disc.image.size.width, app.disc.image.size.height);
    } else {
        gfx_rect(x, y, 128, 128, COLOR_TRACK);
        gfx_text(x + 40, y + 56, COLOR_DIM, "no image");
    }
}

static void draw_main(void)
{
    char help[96];
    const char *a_label = app.disc_ready ? "A: Rip   " : may_detect() ? "A: Detect   " : "";
    snprintf(help, sizeof(help), "%sX: Settings   Y: %s   BACK: Exit", a_label,
             tray_is_open() ? "Close tray" : "Eject");
    draw_frame("Disc", help);

    uint32_t color;
    const char *status = drive_status(&color);
    int x = 200, y = 72;
    gfx_text(x, y, COLOR_DIM, "Drive");
    gfx_text(x + 10 * GFX_CHAR_WIDTH, y, color, status);
    if (app.drive.raw_valid)
        gfx_textf(GFX_WIDTH - 40 - 9 * GFX_CHAR_WIDTH, y, COLOR_DIM, "SMC 0x%02lX", (unsigned long)app.drive.raw.value);
    else
        gfx_text(GFX_WIDTH - 40 - 11 * GFX_CHAR_WIDTH, y, COLOR_DIM, "SMC no data");
    y += 2 * GFX_LINE_HEIGHT;

    if (!app.disc_ready) {
        gfx_rect(40, 72, 128, 128, COLOR_TRACK);
        if (app.drive.detect == DETECT_FAILED) {
            char msg[128];
            disc_describe(app.disc_error, msg, sizeof(msg));
            gfx_text(40, 72 + 9 * GFX_LINE_HEIGHT, COLOR_ERROR, msg);
        }
        gfx_textf(40, 72 + 11 * GFX_LINE_HEIGHT, COLOR_DIM, "Destination: %s", app.cfg.root);
        return;
    }

    draw_title(40, 72);
    char partition[32], data[32], output[32];
    format_size(partition, sizeof(partition), disc_size(&app.disc));
    if (app.rebuilt_result.kind == LAYOUT_OK)
        format_size(data, sizeof(data), bytes_of((uint64_t)app.rebuilt.data.value * XDVDFS_SECTOR_SIZE));
    else
        snprintf(data, sizeof(data), "unknown (%s)", layout_error_name(app.rebuilt_result.kind));

    gfx_text(x, y, COLOR_ACCENT, app.disc.xbe.title);
    gfx_textf(x, y + 2 * GFX_LINE_HEIGHT, COLOR_TEXT, "Game data  %s", data);
    gfx_textf(x, y + 3 * GFX_LINE_HEIGHT, COLOR_TEXT, "Partition  %s", partition);
    gfx_textf(x, y + 4 * GFX_LINE_HEIGHT, COLOR_TEXT, "Title ID   %08X", (unsigned)app.disc.xbe.title_id.value);

    const char *mode = app.cfg.mode == OUTPUT_REBUILT ? "Rebuilt" : "Full";
    const struct layout *layout = output_layout();
    gfx_text(40, 72 + 9 * GFX_LINE_HEIGHT, COLOR_DIM, "Output");
    if (!layout) {
        gfx_textf(40, 72 + 10 * GFX_LINE_HEIGHT, COLOR_ERROR, "%s image not available", mode);
        return;
    }
    struct byte_count size = bytes_of((uint64_t)layout->total.value * XDVDFS_SECTOR_SIZE);
    struct split_part_count parts = split_part_count(size);
    char first_part[FATX_NAME_MAX + 1];
    format_size(output, sizeof(output), size);
    split_part_name(first_part, sizeof(first_part), app.stem, (struct split_part_index){0}, parts);
    gfx_textf(40 + 7 * GFX_CHAR_WIDTH, 72 + 9 * GFX_LINE_HEIGHT, COLOR_TEXT, "%s, %s, %u part%s", mode, output,
              (unsigned)parts.value, parts.value > 1 ? "s" : "");
    gfx_textf(40, 72 + 10 * GFX_LINE_HEIGHT, COLOR_TEXT, "%s\\%s\\", app.cfg.root, app.stem);
    gfx_textf(40, 72 + 11 * GFX_LINE_HEIGHT, COLOR_TEXT, "  %s%s", first_part, parts.value > 1 ? " ..." : "");
}

static void draw_settings(void)
{
    draw_frame("Settings", "A: Change   D-pad: Select   B: Back");
    static const char *const labels[SETTINGS_ITEMS] = {"Destination", "Output"};
    const char *values[SETTINGS_ITEMS] = {
        app.cfg.root,
        app.cfg.mode == OUTPUT_REBUILT ? "Rebuilt: files only, no unused space" : "Full: whole game partition",
    };
    for (int i = 0; i < SETTINGS_ITEMS; i++) {
        int y = 72 + i * 2 * GFX_LINE_HEIGHT;
        if (i == app.settings_selected)
            gfx_rect(32, y - 1, GFX_WIDTH - 64, GFX_LINE_HEIGHT, COLOR_BAR);
        gfx_text(40, y, COLOR_DIM, labels[i]);
        gfx_text(40 + 13 * GFX_CHAR_WIDTH, y, COLOR_TEXT, values[i]);
    }
}

static void draw_browser(void)
{
    struct browser *b = &app.browser;
    draw_frame("Destination", "A: Open   B: Up   START: Use this folder   L/R: Page");
    gfx_textf(40, 56, COLOR_ACCENT, "%s", b->at_drives ? "Select a drive" : b->path);
    if (b->count == 0)
        gfx_text(56, 56 + 2 * GFX_LINE_HEIGHT, COLOR_DIM, b->at_drives ? "No drives found" : "(no sub-folders)");
    for (int i = 0; i < BROWSER_ROWS && b->top + i < b->count; i++) {
        int idx = b->top + i, y = 56 + (i + 2) * GFX_LINE_HEIGHT;
        if (idx == b->selected)
            gfx_rect(48, y - 1, GFX_WIDTH - 96, GFX_LINE_HEIGHT, COLOR_BAR);
        gfx_text(56, y, COLOR_TEXT, b->names[idx]);
    }
}

static void draw_rip(void)
{
    const struct rip *r = &app.rip;
    draw_frame("Ripping", "B: Cancel");
    draw_title(40, 72);
    gfx_text(200, 72, COLOR_ACCENT, app.disc.xbe.title);
    gfx_textf(200, 72 + 2 * GFX_LINE_HEIGHT, COLOR_TEXT, "Part %u of %u", (unsigned)r->part.value + 1,
              (unsigned)r->parts.value);

    struct duration_ms elapsed = rip_elapsed(r);
    struct progress_stats s = progress_compute(r->done, r->total, elapsed);

    int bar_x = 40, bar_y = 240, bar_w = GFX_WIDTH - 80, bar_h = 28;
    gfx_rect(bar_x, bar_y, bar_w, bar_h, COLOR_TRACK);
    gfx_rect(bar_x, bar_y, (int)((uint64_t)bar_w * s.fraction.value / 1000), bar_h, COLOR_ACCENT);
    gfx_textf(bar_x + bar_w / 2 - 24, bar_y + 6, COLOR_TEXT, "%3u.%u%%", (unsigned)(s.fraction.value / 10),
              (unsigned)(s.fraction.value % 10));

    char done[32], total[32], rate[32], el[16], eta[16];
    format_size(done, sizeof(done), r->done);
    format_size(total, sizeof(total), r->total);
    format_rate(rate, sizeof(rate), s.rate);
    format_duration(el, sizeof(el), elapsed);
    if (s.eta.present)
        format_duration(eta, sizeof(eta), s.eta.value);
    else
        snprintf(eta, sizeof(eta), "--:--:--");

    int y = bar_y + bar_h + GFX_LINE_HEIGHT;
    gfx_textf(40, y, COLOR_TEXT, "%s / %s", done, total);
    gfx_textf(40, y + 2 * GFX_LINE_HEIGHT, COLOR_TEXT, "Rate      %s", rate);
    gfx_textf(40, y + 3 * GFX_LINE_HEIGHT, COLOR_TEXT, "Elapsed   %s", el);
    gfx_textf(40, y + 4 * GFX_LINE_HEIGHT, COLOR_TEXT, "ETA       %s", eta);
    gfx_textf(40, y + 5 * GFX_LINE_HEIGHT, COLOR_DIM, "Security sectors zero-filled: %lu",
              (unsigned long)r->zero_filled.value);
}

static void draw_result(void)
{
    draw_frame(app.rip_ok ? "Done" : "Failed", "A: Continue");
    draw_title(40, 72);
    gfx_text(200, 72, COLOR_ACCENT, app.disc.xbe.title);
    if (!app.rip_ok) {
        char msg[128];
        rip_describe(app.rip.error, msg, sizeof(msg));
        gfx_text(200, 72 + 2 * GFX_LINE_HEIGHT, COLOR_ERROR, msg);
        gfx_text(200, 72 + 3 * GFX_LINE_HEIGHT, COLOR_DIM, "Partial files were deleted.");
        return;
    }
    char el[16], rate[32];
    format_duration(el, sizeof(el), app.rip_time);
    format_rate(rate, sizeof(rate), progress_compute(app.rip.total, app.rip.total, app.rip_time).rate);
    gfx_textf(200, 72 + 2 * GFX_LINE_HEIGHT, COLOR_TEXT, "Time      %s", el);
    gfx_textf(200, 72 + 3 * GFX_LINE_HEIGHT, COLOR_TEXT, "Average   %s", rate);
    gfx_textf(200, 72 + 4 * GFX_LINE_HEIGHT, COLOR_DIM, "Security sectors zero-filled: %lu",
              (unsigned long)app.rip.zero_filled.value);
    gfx_text(40, 72 + 9 * GFX_LINE_HEIGHT, COLOR_DIM, "Written to");
    gfx_textf(40, 72 + 10 * GFX_LINE_HEIGHT, COLOR_TEXT, "%s\\", app.rip.dir);
}

static void finish_rip(bool ok)
{
    app.rip_ok = ok;
    app.rip_time = rip_elapsed(&app.rip);
    app.screen = SCREEN_RESULT;
}

static void run_rip(void)
{
    DWORD last_draw = GetTickCount() - REDRAW_INTERVAL_MS;
    for (;;) {
        if (input_poll() == BUTTON_B) {
            rip_abort(&app.rip);
            set_message(COLOR_ERROR, "Rip cancelled; partial files deleted");
            app.screen = SCREEN_MAIN;
            return;
        }
        enum rip_state state = rip_step(&app.rip);
        if (state != RIP_RUNNING) {
            finish_rip(state == RIP_DONE);
            return;
        }
        if (GetTickCount() - last_draw >= REDRAW_INTERVAL_MS) {
            last_draw = GetTickCount();
            draw_rip();
            gfx_present();
        }
    }
}

static void mount_drives(void)
{
    nxMountDrive('E', "\\Device\\Harddisk0\\Partition1\\");
    nxMountDrive('F', "\\Device\\Harddisk0\\Partition6\\");
    nxMountDrive('G', "\\Device\\Harddisk0\\Partition7\\");
}

int main(void)
{
    gfx_init();
    if (!input_init()) {
        draw_frame("Error", "");
        gfx_text(40, 72, COLOR_ERROR, "Controller support failed to start");
        gfx_present();
        Sleep(5000);
        return 1;
    }
    mount_drives();
    load_config();
    app.drive.next_poll = GetTickCount();

    for (;;) {
        enum button btn;
        while ((btn = input_poll()) != BUTTON_NONE) {
            switch (app.screen) {
            case SCREEN_MAIN:
                if (btn == BUTTON_A)
                    start_rip();
                else if (btn == BUTTON_X)
                    app.screen = SCREEN_SETTINGS;
                else if (btn == BUTTON_Y)
                    toggle_tray();
                else if (btn == BUTTON_BACK)
                    return 0;
                break;
            case SCREEN_SETTINGS:
                settings_input(btn);
                break;
            case SCREEN_BROWSER:
                browser_input(btn);
                break;
            case SCREEN_RESULT:
                if (btn == BUTTON_A) {
                    app.screen = SCREEN_MAIN;
                    if (!app.rip_ok && may_detect())
                        request_detect();
                }
                break;
            case SCREEN_RIP:
                break;
            }
        }

        if (app.screen == SCREEN_RIP) {
            run_rip();
            continue;
        }
        poll_tray();

        switch (app.screen) {
        case SCREEN_MAIN:
            draw_main();
            break;
        case SCREEN_SETTINGS:
            draw_settings();
            break;
        case SCREEN_BROWSER:
            draw_browser();
            break;
        case SCREEN_RESULT:
            draw_result();
            break;
        case SCREEN_RIP:
            break;
        }
        XVideoWaitForVBlank();
        gfx_present();
        detect_step();
    }
}
