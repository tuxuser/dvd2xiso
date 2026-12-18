#include "chunk.h"

#include <string.h>

struct chunk_result chunk_read(sector_reader read, void *ctx, struct sector_index first, struct sector_count count,
                               uint8_t *buf)
{
    struct chunk_result r = {.status = read(ctx, first, count, buf)};
    if (r.status == SECTOR_READ_OK)
        return r;

    /* Drives differ in how they report a security range inside a large
     * request, so any failure is narrowed down sector by sector. */
    r.status = SECTOR_READ_OK;
    for (uint32_t i = 0; i < count.value; i++) {
        struct sector_index s = {first.value + i};
        uint8_t *dst = buf + (size_t)i * CHUNK_SECTOR_SIZE;
        enum sector_read_status st = read(ctx, s, (struct sector_count){1}, dst);
        if (st == SECTOR_READ_REFUSED) {
            memset(dst, 0, CHUNK_SECTOR_SIZE);
            r.zero_filled.value++;
        } else if (st == SECTOR_READ_ERROR) {
            r.status = SECTOR_READ_ERROR;
            r.failed_sector = s;
            return r;
        }
    }
    return r;
}
