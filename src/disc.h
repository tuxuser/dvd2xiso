#ifndef DISC_H
#define DISC_H

#include <stdbool.h>
#include <xboxkrnl/xboxkrnl.h>

#include "chunk.h"
#include "units.h"
#include "xbe.h"
#include "xpr.h"

enum disc_error_kind {
    DISC_ERR_NONE,
    DISC_ERR_OPEN_XBE,
    DISC_ERR_READ_XBE,
    DISC_ERR_PARSE_XBE,
    DISC_ERR_XBE_TOO_LARGE,
    DISC_ERR_NO_MEMORY,
    DISC_ERR_OPEN_DEVICE,
    DISC_ERR_GEOMETRY,
    DISC_ERR_SECTOR_SIZE,
    DISC_ERR_READ,
    DISC_ERR_NOT_XDVDFS,
};

struct disc_error {
    enum disc_error_kind kind;
    NTSTATUS status;
    enum xbe_error xbe;
    struct sector_index sector;
    uint32_t sector_size;
    size_t xbe_headers_size;
};

struct disc_title_image {
    bool present;
    struct xpr_size size;
    uint32_t *pixels;
};

struct disc {
    HANDLE device;
    /* Status of the last failed or refused read. */
    NTSTATUS last_read_status;
    struct sector_count sectors;
    struct xbe_info xbe;
    struct disc_title_image image;
};

/* Mounts the inserted disc afresh, opens its game partition and reads its
 * default.xbe. No handle from an earlier disc_open may still be open. */
struct disc_error disc_open(struct disc *out);
void disc_close(struct disc *d);

/* sector_reader for chunk_read; ctx is a struct disc. */
enum sector_read_status disc_read_sectors(void *ctx, struct sector_index first, struct sector_count count,
                                          uint8_t *buf);

struct disc_error disc_read(struct disc *d, struct sector_index first, struct sector_count count, void *buf);
struct byte_count disc_size(const struct disc *d);

void disc_describe(struct disc_error err, char *out, size_t cap);

#endif
