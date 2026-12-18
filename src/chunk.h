#ifndef CHUNK_H
#define CHUNK_H

#include <stdint.h>

#include "units.h"

#define CHUNK_SECTOR_SIZE 2048u

enum sector_read_status {
    SECTOR_READ_OK,
    /* The drive rejects the request by design: Xbox security sectors. */
    SECTOR_READ_REFUSED,
    SECTOR_READ_ERROR,
};

typedef enum sector_read_status (*sector_reader)(void *ctx, struct sector_index first, struct sector_count count,
                                                 uint8_t *buf);

struct chunk_result {
    enum sector_read_status status;
    /* Failing sector when status is SECTOR_READ_ERROR. */
    struct sector_index failed_sector;
    struct sector_count zero_filled;
};

/* Reads a chunk. When that fails, reads sector by sector: refused sectors
 * hold no file data and are filled with zeros; a sector that fails with a
 * media error fails the chunk. */
struct chunk_result chunk_read(sector_reader read, void *ctx, struct sector_index first, struct sector_count count,
                               uint8_t *buf);

#endif
