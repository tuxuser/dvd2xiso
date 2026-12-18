#include "check.h"
#include <stdbool.h>

#include "chunk.h"

#define SECTOR 2048u

/* Fake drive: sectors [refuse_first, refuse_end) are refused as a whole
 * request; sector bad_sector fails with a media error. Every readable sector
 * holds its index in each byte. */
struct fake_drive {
    uint32_t refuse_first;
    uint32_t refuse_end;
    uint32_t bad_sector;
    /* Multi-sector requests fail with a media error. */
    bool fail_multi;
    uint32_t calls;
};

static enum sector_read_status fake_read(void *ctx, struct sector_index first, struct sector_count count, uint8_t *buf)
{
    struct fake_drive *d = ctx;
    d->calls++;
    if (d->fail_multi && count.value > 1)
        return SECTOR_READ_ERROR;
    for (uint32_t s = first.value; s < first.value + count.value; s++) {
        if (s == d->bad_sector)
            return SECTOR_READ_ERROR;
        if (s >= d->refuse_first && s < d->refuse_end)
            return SECTOR_READ_REFUSED;
    }
    for (uint32_t i = 0; i < count.value; i++)
        memset(buf + i * SECTOR, (int)((first.value + i) & 0xFF), SECTOR);
    return SECTOR_READ_OK;
}

static uint8_t buf[16 * SECTOR];

static void readable_chunk_is_one_request(void)
{
    struct fake_drive d = {.refuse_first = 1000, .refuse_end = 1000, .bad_sector = UINT32_MAX};
    struct chunk_result r = chunk_read(fake_read, &d, (struct sector_index){32}, (struct sector_count){16}, buf);
    CHECK(r.status == SECTOR_READ_OK);
    CHECK_EQ_U64(r.zero_filled.value, 0);
    CHECK_EQ_U64(d.calls, 1);
    CHECK_EQ_U64(buf[15 * SECTOR], 47);
}

static void refused_sectors_become_zero(void)
{
    struct fake_drive d = {.refuse_first = 36, .refuse_end = 40, .bad_sector = UINT32_MAX};
    memset(buf, 0xEE, sizeof(buf));
    struct chunk_result r = chunk_read(fake_read, &d, (struct sector_index){32}, (struct sector_count){16}, buf);
    CHECK(r.status == SECTOR_READ_OK);
    CHECK_EQ_U64(r.zero_filled.value, 4);
    CHECK_EQ_U64(buf[3 * SECTOR], 35);
    CHECK_EQ_U64(buf[4 * SECTOR], 0);
    CHECK_EQ_U64(buf[7 * SECTOR + SECTOR - 1], 0);
    CHECK_EQ_U64(buf[8 * SECTOR], 40);
}

static void media_error_fails_with_sector(void)
{
    struct fake_drive d = {.refuse_first = 32, .refuse_end = 34, .bad_sector = 41};
    struct chunk_result r = chunk_read(fake_read, &d, (struct sector_index){32}, (struct sector_count){16}, buf);
    CHECK(r.status == SECTOR_READ_ERROR);
    CHECK_EQ_U64(r.failed_sector.value, 41);

    /* A chunk-level media error is narrowed to the failing sector. */
    d = (struct fake_drive){.refuse_first = 0, .refuse_end = 0, .bad_sector = 40};
    r = chunk_read(fake_read, &d, (struct sector_index){32}, (struct sector_count){16}, buf);
    CHECK(r.status == SECTOR_READ_ERROR);
    CHECK_EQ_U64(r.failed_sector.value, 40);
    CHECK_EQ_U64(d.calls, 1 + 9);
}

/* Some drives report a security range inside a large request as a media
 * error; single-sector reads still separate refused from readable sectors. */
static void chunk_error_falls_back_per_sector(void)
{
    struct fake_drive d = {.refuse_first = 34, .refuse_end = 36, .bad_sector = UINT32_MAX, .fail_multi = true};
    struct chunk_result r = chunk_read(fake_read, &d, (struct sector_index){32}, (struct sector_count){16}, buf);
    CHECK(r.status == SECTOR_READ_OK);
    CHECK_EQ_U64(r.zero_filled.value, 2);
    CHECK_EQ_U64(buf[1 * SECTOR], 33);
    CHECK_EQ_U64(buf[2 * SECTOR], 0);
}

void test_chunk(void)
{
    readable_chunk_is_one_request();
    refused_sectors_become_zero();
    media_error_fails_with_sector();
    chunk_error_falls_back_per_sector();
}
