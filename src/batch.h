#ifndef BATCH_H
#define BATCH_H

#include <stdbool.h>

#include "units.h"

/* DVD reads stay small so a refused chunk is cheap to re-read per sector;
 * HDD writes are large so the shared IDE channel switches devices rarely. */
#define BATCH_READ_BYTES (256u * 2048)
#define BATCH_WRITE_BYTES (8u << 20)
_Static_assert(BATCH_WRITE_BYTES % BATCH_READ_BYTES == 0, "a batch holds whole reads");

struct batch_step {
    struct byte_count read;
    /* Hand the batch to the writer after this read. */
    bool flush_after;
};

/* done counts bytes read so far, buffered the bytes not yet handed over. */
struct batch_step batch_next(struct byte_count done, struct byte_count total, struct byte_count buffered);

#endif
