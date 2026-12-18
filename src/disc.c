#include "disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xdvdfs.h"

#define DEVICE_PATH "\\Device\\CdRom0"
/* Opening a file through the file system mounts XDVDFS, which makes the
 * kernel authenticate the disc and expose the game partition. */
#define XBE_PATH DEVICE_PATH "\\default.xbe"

#define FILE_DEVICE_CD_ROM 0x00000002
#define IOCTL_CDROM_GET_DRIVE_GEOMETRY CTL_CODE(FILE_DEVICE_CD_ROM, 0x0013, METHOD_BUFFERED, FILE_READ_ACCESS)

#define READ_ATTEMPTS 4
#define XBE_HEADERS_MAX (1u << 20)
#define TITLE_IMAGE_MAX (1u << 20)
#define TITLE_IMAGE_DIM_MAX 512u

static struct disc_error ok(void)
{
    return (struct disc_error){.kind = DISC_ERR_NONE};
}

static struct disc_error fail(enum disc_error_kind kind, NTSTATUS status)
{
    return (struct disc_error){.kind = kind, .status = status};
}

static NTSTATUS open_path(const char *path, HANDLE *out)
{
    ANSI_STRING name;
    OBJECT_ATTRIBUTES attrs;
    IO_STATUS_BLOCK iosb;
    RtlInitAnsiString(&name, path);
    InitializeObjectAttributes(&attrs, &name, OBJ_CASE_INSENSITIVE, NULL, NULL);
    return NtOpenFile(out, GENERIC_READ | SYNCHRONIZE, &attrs, &iosb, FILE_SHARE_READ,
                      FILE_SYNCHRONOUS_IO_NONALERT);
}

static NTSTATUS read_at(HANDLE h, uint64_t offset, void *buf, ULONG len)
{
    IO_STATUS_BLOCK iosb;
    LARGE_INTEGER pos;
    pos.QuadPart = (LONGLONG)offset;
    NTSTATUS status = NtReadFile(h, NULL, NULL, NULL, &iosb, buf, len, &pos);
    if (NT_SUCCESS(status) && iosb.Information != len)
        return STATUS_END_OF_FILE;
    return status;
}

/* A title image that cannot be decoded is left absent; the rip does not
 * depend on it. */
static void load_title_image(HANDLE xbe, struct disc *d)
{
    struct xbe_file_span span = d->xbe.title_image.span;
    if (!d->xbe.title_image.present || span.size == 0 || span.size > TITLE_IMAGE_MAX)
        return;
    uint8_t *raw = malloc(span.size);
    if (!raw)
        return;
    struct xpr_size size;
    if (NT_SUCCESS(read_at(xbe, span.offset, raw, span.size)) && xpr_size(raw, span.size, &size) == XPR_OK &&
        size.width <= TITLE_IMAGE_DIM_MAX && size.height <= TITLE_IMAGE_DIM_MAX) {
        size_t count = (size_t)size.width * size.height;
        uint32_t *pixels = malloc(count * sizeof(*pixels));
        if (pixels && xpr_decode(raw, span.size, pixels, count) == XPR_OK) {
            d->image = (struct disc_title_image){.present = true, .size = size, .pixels = pixels};
        } else {
            free(pixels);
        }
    }
    free(raw);
}

static struct disc_error read_xbe(struct disc *d)
{
    HANDLE xbe;
    NTSTATUS status = open_path(XBE_PATH, &xbe);
    if (!NT_SUCCESS(status))
        return fail(DISC_ERR_OPEN_XBE, status);

    struct disc_error err = ok();
    uint8_t prefix[XBE_PREFIX_SIZE];
    size_t headers_size = 0;
    uint8_t *headers = NULL;
    enum xbe_error xerr;

    status = read_at(xbe, 0, prefix, sizeof(prefix));
    if (!NT_SUCCESS(status)) {
        err = fail(DISC_ERR_READ_XBE, status);
    } else if ((xerr = xbe_headers_size(prefix, sizeof(prefix), &headers_size)) != XBE_OK) {
        err = (struct disc_error){.kind = DISC_ERR_PARSE_XBE, .xbe = xerr};
    } else if (headers_size > XBE_HEADERS_MAX) {
        err = (struct disc_error){.kind = DISC_ERR_XBE_TOO_LARGE, .xbe_headers_size = headers_size};
    } else if (!(headers = malloc(headers_size))) {
        err = (struct disc_error){.kind = DISC_ERR_NO_MEMORY};
    } else if (!NT_SUCCESS(status = read_at(xbe, 0, headers, (ULONG)headers_size))) {
        err = fail(DISC_ERR_READ_XBE, status);
    } else if ((xerr = xbe_parse(headers, headers_size, &d->xbe)) != XBE_OK) {
        err = (struct disc_error){.kind = DISC_ERR_PARSE_XBE, .xbe = xerr};
    } else {
        load_title_image(xbe, d);
    }
    free(headers);
    NtClose(xbe);
    return err;
}

static struct disc_error open_device(struct disc *d)
{
    NTSTATUS status = open_path(DEVICE_PATH, &d->device);
    if (!NT_SUCCESS(status)) {
        d->device = NULL;
        return fail(DISC_ERR_OPEN_DEVICE, status);
    }

    DISK_GEOMETRY geometry;
    IO_STATUS_BLOCK iosb;
    status = NtDeviceIoControlFile(d->device, NULL, NULL, NULL, &iosb, IOCTL_CDROM_GET_DRIVE_GEOMETRY, NULL, 0,
                                   &geometry, sizeof(geometry));
    if (!NT_SUCCESS(status))
        return fail(DISC_ERR_GEOMETRY, status);
    if (geometry.BytesPerSector != XDVDFS_SECTOR_SIZE)
        return (struct disc_error){.kind = DISC_ERR_SECTOR_SIZE, .sector_size = geometry.BytesPerSector};
    d->sectors.value = (uint32_t)(geometry.Cylinders.QuadPart * geometry.TracksPerCylinder * geometry.SectorsPerTrack);

    static uint8_t descriptor[XDVDFS_SECTOR_SIZE] __attribute__((aligned(16)));
    struct disc_error err = disc_read(d, (struct sector_index){XDVDFS_DESCRIPTOR_SECTOR}, (struct sector_count){1},
                                      descriptor);
    if (err.kind != DISC_ERR_NONE)
        return err;
    if (!xdvdfs_is_volume_descriptor(descriptor))
        return (struct disc_error){.kind = DISC_ERR_NOT_XDVDFS};
    return ok();
}

/* A mount survives an eject, and a new disc behind the old mount is never
 * authenticated. The status is ignored: no mounted volume is the usual case. */
static void dismount_volume(void)
{
    ANSI_STRING name;
    RtlInitAnsiString(&name, DEVICE_PATH);
    IoDismountVolumeByName(&name);
}

struct disc_error disc_open(struct disc *out)
{
    memset(out, 0, sizeof(*out));
    dismount_volume();
    struct disc_error err = read_xbe(out);
    if (err.kind == DISC_ERR_NONE)
        err = open_device(out);
    if (err.kind != DISC_ERR_NONE)
        disc_close(out);
    return err;
}

void disc_close(struct disc *d)
{
    if (d->device)
        NtClose(d->device);
    free(d->image.pixels);
    memset(d, 0, sizeof(*d));
}

enum sector_read_status disc_read_sectors(void *ctx, struct sector_index first, struct sector_count count,
                                          uint8_t *buf)
{
    struct disc *d = ctx;
    NTSTATUS status = STATUS_UNSUCCESSFUL;
    for (int attempt = 0; attempt < READ_ATTEMPTS; attempt++) {
        status = read_at(d->device, (uint64_t)first.value * XDVDFS_SECTOR_SIZE, buf,
                         count.value * XDVDFS_SECTOR_SIZE);
        if (NT_SUCCESS(status))
            return SECTOR_READ_OK;
        /* The drive's deterministic answer for Xbox security sectors. */
        if (status == STATUS_INVALID_DEVICE_REQUEST)
            break;
    }
    d->last_read_status = status;
    return status == STATUS_INVALID_DEVICE_REQUEST ? SECTOR_READ_REFUSED : SECTOR_READ_ERROR;
}

struct disc_error disc_read(struct disc *d, struct sector_index first, struct sector_count count, void *buf)
{
    if (disc_read_sectors(d, first, count, buf) == SECTOR_READ_OK)
        return ok();
    return (struct disc_error){.kind = DISC_ERR_READ, .status = d->last_read_status, .sector = first};
}

struct byte_count disc_size(const struct disc *d)
{
    return bytes_of((uint64_t)d->sectors.value * XDVDFS_SECTOR_SIZE);
}

void disc_describe(struct disc_error err, char *out, size_t cap)
{
    switch (err.kind) {
    case DISC_ERR_NONE:
        snprintf(out, cap, "No error");
        break;
    case DISC_ERR_OPEN_XBE:
        snprintf(out, cap, "No game disc (open default.xbe: 0x%08lX)", (unsigned long)err.status);
        break;
    case DISC_ERR_READ_XBE:
        snprintf(out, cap, "Cannot read default.xbe (0x%08lX)", (unsigned long)err.status);
        break;
    case DISC_ERR_PARSE_XBE:
        snprintf(out, cap, "Invalid default.xbe (%s)", xbe_error_name(err.xbe));
        break;
    case DISC_ERR_XBE_TOO_LARGE:
        snprintf(out, cap, "default.xbe headers too large (%lu bytes)", (unsigned long)err.xbe_headers_size);
        break;
    case DISC_ERR_NO_MEMORY:
        snprintf(out, cap, "Out of memory");
        break;
    case DISC_ERR_OPEN_DEVICE:
        snprintf(out, cap, "Cannot open DVD device (0x%08lX)", (unsigned long)err.status);
        break;
    case DISC_ERR_GEOMETRY:
        snprintf(out, cap, "Cannot get disc size (0x%08lX)", (unsigned long)err.status);
        break;
    case DISC_ERR_SECTOR_SIZE:
        snprintf(out, cap, "Unexpected sector size %lu", (unsigned long)err.sector_size);
        break;
    case DISC_ERR_READ:
        snprintf(out, cap, "Read error at sector %lu (0x%08lX)", (unsigned long)err.sector.value,
                 (unsigned long)err.status);
        break;
    case DISC_ERR_NOT_XDVDFS:
        snprintf(out, cap, "Game partition not readable (no XDVDFS volume)");
        break;
    }
}
