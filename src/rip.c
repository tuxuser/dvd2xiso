#include "rip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "batch.h"
#include "fs.h"
#include "progress.h"
#include "xdvdfs.h"

static struct rip_error rip_fail(enum rip_error_kind kind, DWORD win32)
{
    return (struct rip_error){.kind = kind, .win32 = win32};
}

static bool ensure_dir(const char *path, DWORD *win32)
{
    if (fs_dir_exists(path) || CreateDirectoryA(path, NULL))
        return true;
    *win32 = GetLastError();
    return false;
}

static DWORD WINAPI writer_main(LPVOID param)
{
    struct rip_writer *w = param;
    for (;;) {
        WaitForSingleObject(w->ready, INFINITE);
        if (w->quit)
            return 0;
        DWORD written = 0;
        BOOL wrote = WriteFile(w->file, w->data, w->len, &written, NULL);
        w->ok = wrote && written == w->len;
        /* A successful but short write means the volume is full. */
        w->error = w->ok ? ERROR_SUCCESS : wrote ? ERROR_DISK_FULL : GetLastError();
        SetEvent(w->done);
    }
}

static bool writer_start(struct rip_writer *w, DWORD *win32)
{
    w->ready = CreateEventA(NULL, FALSE, FALSE, NULL);
    w->done = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (w->ready && w->done)
        w->thread = CreateThread(NULL, 0, writer_main, w, 0, NULL);
    if (!w->thread) {
        *win32 = GetLastError();
        return false;
    }
    return true;
}

/* Waits for the pending write. Returns false with its error on failure. */
static bool writer_wait(struct rip_writer *w, DWORD *win32)
{
    if (!w->busy)
        return true;
    WaitForSingleObject(w->done, INFINITE);
    w->busy = false;
    *win32 = w->error;
    return w->ok;
}

static void writer_submit(struct rip_writer *w, HANDLE file, const uint8_t *data, DWORD len)
{
    w->file = file;
    w->data = data;
    w->len = len;
    w->busy = true;
    SetEvent(w->ready);
}

static void writer_stop(struct rip_writer *w)
{
    DWORD ignored;
    writer_wait(w, &ignored);
    if (w->thread) {
        w->quit = true;
        SetEvent(w->ready);
        WaitForSingleObject(w->thread, INFINITE);
        CloseHandle(w->thread);
    }
    if (w->ready)
        CloseHandle(w->ready);
    if (w->done)
        CloseHandle(w->done);
    memset(w, 0, sizeof(*w));
}

bool rip_part_path(const struct rip *r, struct split_part_index index, char *out, size_t cap)
{
    char name[FATX_NAME_MAX + 1];
    if (!split_part_name(name, sizeof(name), r->stem, index, r->parts))
        return false;
    int n = snprintf(out, cap, "%s\\%s", r->dir, name);
    return n >= 0 && (size_t)n < cap;
}

static struct rip_error open_part(struct rip *r)
{
    char path[PATH_MAX_LEN];
    if (!rip_part_path(r, r->part, path, sizeof(path)))
        return rip_fail(RIP_ERR_PATH_TOO_LONG, 0);
    r->file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (r->file == INVALID_HANDLE_VALUE) {
        r->file = NULL;
        return rip_fail(RIP_ERR_CREATE_FILE, GetLastError());
    }
    r->created_parts++;
    return rip_fail(RIP_ERR_NONE, 0);
}

static struct rip_error check_free_space(const struct rip *r)
{
    char drive[4] = {r->dir[0], ':', '\\', '\0'};
    ULARGE_INTEGER available, total, free_total;
    if (!GetDiskFreeSpaceExA(drive, &available, &total, &free_total))
        return rip_fail(RIP_ERR_FREE_SPACE_QUERY, GetLastError());
    if (available.QuadPart < r->total.value) {
        struct rip_error err = rip_fail(RIP_ERR_NO_SPACE, 0);
        err.needed = r->total;
        err.available = bytes_of(available.QuadPart);
        return err;
    }
    return rip_fail(RIP_ERR_NONE, 0);
}

struct rip_error rip_begin(struct rip *r, struct disc *disc, const struct layout *layout, const char *root,
                           const char *stem)
{
    memset(r, 0, sizeof(*r));
    r->disc = disc;
    r->layout = layout;
    r->total = bytes_of((uint64_t)layout->total.value * XDVDFS_SECTOR_SIZE);
    r->parts = split_part_count(r->total);
    snprintf(r->stem, sizeof(r->stem), "%s", stem);

    DWORD win32 = 0;
    if (strlen(root) >= sizeof(r->dir))
        return rip_fail(RIP_ERR_PATH_TOO_LONG, 0);
    strcpy(r->dir, root);
    if (!ensure_dir(r->dir, &win32))
        return rip_fail(RIP_ERR_CREATE_DIR, win32);
    if (!path_join(r->dir, sizeof(r->dir), stem))
        return rip_fail(RIP_ERR_PATH_TOO_LONG, 0);
    if (fs_dir_exists(r->dir))
        return rip_fail(RIP_ERR_EXISTS, 0);
    if (!CreateDirectoryA(r->dir, NULL))
        return rip_fail(RIP_ERR_CREATE_DIR, GetLastError());
    r->created_dir = true;

    struct rip_error err = check_free_space(r);
    if (err.kind == RIP_ERR_NONE)
        err = open_part(r);
    if (err.kind == RIP_ERR_NONE) {
        r->batch[0] = malloc(BATCH_WRITE_BYTES);
        r->batch[1] = malloc(BATCH_WRITE_BYTES);
        if (!r->batch[0] || !r->batch[1])
            err = rip_fail(RIP_ERR_NO_MEMORY, 0);
    }
    if (err.kind == RIP_ERR_NONE && !writer_start(&r->writer, &win32))
        err = rip_fail(RIP_ERR_WRITER_START, win32);
    r->start_tick = GetTickCount();
    return err;
}

static enum rip_state failed(struct rip *r, struct rip_error err)
{
    r->error = err;
    rip_abort(r);
    return RIP_FAILED;
}

static bool close_part(struct rip *r, DWORD *win32)
{
    HANDLE file = r->file;
    r->file = NULL;
    if (CloseHandle(file))
        return true;
    *win32 = GetLastError();
    return false;
}

static void free_batches(struct rip *r)
{
    free(r->batch[0]);
    free(r->batch[1]);
    r->batch[0] = r->batch[1] = NULL;
}

enum rip_state rip_step(struct rip *r)
{
    DWORD win32 = 0;
    if (r->done.value >= r->total.value) {
        if (!writer_wait(&r->writer, &win32) || !close_part(r, &win32))
            return failed(r, rip_fail(RIP_ERR_WRITE, win32));
        writer_stop(&r->writer);
        free_batches(r);
        return RIP_DONE;
    }

    struct batch_step step = batch_next(r->done, r->total, r->buffered);
    uint8_t *buf = r->batch[r->buffer] + r->buffered.value;
    struct sector_index first = {(uint32_t)(r->done.value / XDVDFS_SECTOR_SIZE)};
    struct sector_count count = {(uint32_t)(step.read.value / XDVDFS_SECTOR_SIZE)};
    struct chunk_result cr = layout_fill(r->layout, disc_read_sectors, r->disc, first, count, buf);
    if (cr.status != SECTOR_READ_OK) {
        struct rip_error err = rip_fail(RIP_ERR_DISC, 0);
        err.disc = (struct disc_error){
            .kind = DISC_ERR_READ, .status = r->disc->last_read_status, .sector = cr.failed_sector};
        return failed(r, err);
    }
    r->zero_filled.value += cr.zero_filled.value;
    r->done.value += step.read.value;
    r->buffered.value += step.read.value;
    if (!step.flush_after)
        return RIP_RUNNING;

    if (!writer_wait(&r->writer, &win32))
        return failed(r, rip_fail(RIP_ERR_WRITE, win32));
    struct split_part_index part = split_locate(bytes_of(r->done.value - r->buffered.value)).part;
    if (part.value != r->part.value) {
        if (!close_part(r, &win32))
            return failed(r, rip_fail(RIP_ERR_WRITE, win32));
        r->part = part;
        struct rip_error err = open_part(r);
        if (err.kind != RIP_ERR_NONE)
            return failed(r, err);
    }
    writer_submit(&r->writer, r->file, r->batch[r->buffer], (DWORD)r->buffered.value);
    r->buffer ^= 1;
    r->buffered.value = 0;
    return RIP_RUNNING;
}

void rip_abort(struct rip *r)
{
    writer_stop(&r->writer);
    free_batches(r);
    if (r->file) {
        CloseHandle(r->file);
        r->file = NULL;
    }
    char path[PATH_MAX_LEN];
    for (uint32_t i = 0; i < r->created_parts; i++) {
        if (rip_part_path(r, (struct split_part_index){i}, path, sizeof(path)))
            DeleteFileA(path);
    }
    r->created_parts = 0;
    if (r->created_dir)
        RemoveDirectoryA(r->dir);
    r->created_dir = false;
}

struct duration_ms rip_elapsed(const struct rip *r)
{
    return (struct duration_ms){GetTickCount() - r->start_tick};
}

void rip_describe(struct rip_error err, char *out, size_t cap)
{
    char a[32], b[32];
    switch (err.kind) {
    case RIP_ERR_NONE:
        snprintf(out, cap, "No error");
        break;
    case RIP_ERR_PATH_TOO_LONG:
        snprintf(out, cap, "Destination path too long");
        break;
    case RIP_ERR_CREATE_DIR:
        snprintf(out, cap, "Cannot create folder (error %lu)", (unsigned long)err.win32);
        break;
    case RIP_ERR_EXISTS:
        snprintf(out, cap, "Already ripped: delete the existing folder first");
        break;
    case RIP_ERR_FREE_SPACE_QUERY:
        snprintf(out, cap, "Cannot query free space (error %lu)", (unsigned long)err.win32);
        break;
    case RIP_ERR_NO_SPACE:
        format_size(a, sizeof(a), err.needed);
        format_size(b, sizeof(b), err.available);
        snprintf(out, cap, "Not enough space: need %s, have %s", a, b);
        break;
    case RIP_ERR_CREATE_FILE:
        snprintf(out, cap, "Cannot create file (error %lu)", (unsigned long)err.win32);
        break;
    case RIP_ERR_WRITE:
        snprintf(out, cap, "Write failed (error %lu)", (unsigned long)err.win32);
        break;
    case RIP_ERR_WRITER_START:
        snprintf(out, cap, "Cannot start writer thread (error %lu)", (unsigned long)err.win32);
        break;
    case RIP_ERR_NO_MEMORY:
        snprintf(out, cap, "Out of memory for write buffers");
        break;
    case RIP_ERR_DISC:
        disc_describe(err.disc, out, cap);
        break;
    }
}
