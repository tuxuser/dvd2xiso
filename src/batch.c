#include "batch.h"

#include "split.h"

static uint64_t min_u64(uint64_t a, uint64_t b)
{
    return a < b ? a : b;
}

struct batch_step batch_next(struct byte_count done, struct byte_count total, struct byte_count buffered)
{
    uint64_t in_part = split_locate(done).remaining_in_part;
    uint64_t in_disc = total.value - done.value;
    uint64_t in_batch = BATCH_WRITE_BYTES - buffered.value;
    uint64_t len = min_u64(min_u64(BATCH_READ_BYTES, in_part), min_u64(in_disc, in_batch));
    return (struct batch_step){
        .read = bytes_of(len),
        .flush_after = len == in_part || len == in_disc || len == in_batch,
    };
}
