#ifndef LAYOUT_H
#define LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

#include "chunk.h"
#include "units.h"

/* The output image as consecutive segments, each filled from zeros, a
 * rewritten header kept in memory, or a range of disc sectors. */

enum segment_source {
    SEGMENT_ZERO,
    SEGMENT_MEMORY,
    SEGMENT_DISC,
};

struct segment {
    struct sector_index out_first;
    struct sector_count count;
    enum segment_source source;
    struct sector_index disc_first;
    const uint8_t *memory;
};

struct layout {
    struct segment *segments;
    uint32_t segment_count;
    struct sector_count total;
    /* Sectors holding directory tables and file data. */
    struct sector_count data;
    /* Refused sectors become zeros in a full copy; in file data they are an error. */
    bool zero_fill_refused;
    uint8_t **owned;
    uint32_t owned_count;
};

enum layout_error {
    LAYOUT_OK,
    LAYOUT_ERR_READ,
    LAYOUT_ERR_NOT_XDVDFS,
    LAYOUT_ERR_CORRUPT,
    LAYOUT_ERR_NO_MEMORY,
};

struct layout_result {
    enum layout_error kind;
    /* Disc sector involved in a read or format error. */
    struct sector_index sector;
};

/* The whole partition, sector for sector. */
struct layout_result layout_full(struct sector_count disc, struct layout *out);

/* Directory tables and files packed without gaps, as extract-xiso -r does. */
struct layout_result layout_rebuilt(sector_reader read, void *ctx, struct sector_count disc, struct layout *out);

void layout_free(struct layout *l);
const char *layout_error_name(enum layout_error err);

/* Fills output sectors [first, first + count) through chunk_read. */
struct chunk_result layout_fill(const struct layout *l, sector_reader read, void *ctx, struct sector_index first,
                                struct sector_count count, uint8_t *buf);

#endif
