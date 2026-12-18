#include "check.h"
#include "batch.h"
#include "split.h"

static struct batch_step step(uint64_t done, uint64_t total, uint64_t buffered)
{
    return batch_next(bytes_of(done), bytes_of(total), bytes_of(buffered));
}

void test_batch(void)
{
    const uint64_t total = 3820880ull * 2048;

    struct batch_step s = step(0, total, 0);
    CHECK_EQ_U64(s.read.value, BATCH_READ_BYTES);
    CHECK(!s.flush_after);

    s = step(BATCH_WRITE_BYTES - BATCH_READ_BYTES, total, BATCH_WRITE_BYTES - BATCH_READ_BYTES);
    CHECK_EQ_U64(s.read.value, BATCH_READ_BYTES);
    CHECK(s.flush_after);

    /* The last read of a part is clamped and flushed so no write spans two files. */
    s = step(SPLIT_PART_BYTES - 4096, total, 1u << 20);
    CHECK_EQ_U64(s.read.value, 4096);
    CHECK(s.flush_after);

    /* After a part boundary the batch fills up to its size, not past it. */
    s = step(SPLIT_PART_BYTES + BATCH_WRITE_BYTES - 2048, total, BATCH_WRITE_BYTES - 2048);
    CHECK_EQ_U64(s.read.value, 2048);
    CHECK(s.flush_after);

    s = step(total - 6144, total, 0);
    CHECK_EQ_U64(s.read.value, 6144);
    CHECK(s.flush_after);
}
