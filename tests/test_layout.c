#include "check.h"
#include "layout.h"

#define SECTOR 2048u
/* A gap in the fixture the fake drive refuses, like a security range. */
#define REFUSED_FIRST 2000u
#define REFUSED_END 2101u

struct image_drive {
    uint8_t *data;
    size_t len;
    /* Extra refused range, for refusals inside file data. */
    uint32_t refuse_first;
    uint32_t refuse_end;
};

static enum sector_read_status image_read(void *ctx, struct sector_index first, struct sector_count count,
                                          uint8_t *buf)
{
    struct image_drive *d = ctx;
    if (first.value < REFUSED_END && first.value + count.value > REFUSED_FIRST)
        return SECTOR_READ_REFUSED;
    if (first.value < d->refuse_end && first.value + count.value > d->refuse_first)
        return SECTOR_READ_REFUSED;
    if ((uint64_t)(first.value + count.value) * SECTOR > d->len)
        return SECTOR_READ_ERROR;
    memcpy(buf, d->data + (size_t)first.value * SECTOR, (size_t)count.value * SECTOR);
    return SECTOR_READ_OK;
}

static const char *source_name(enum segment_source s)
{
    switch (s) {
    case SEGMENT_ZERO:
        return "zero";
    case SEGMENT_MEMORY:
        return "memory";
    case SEGMENT_DISC:
        return "disc";
    }
    return "?";
}

/* Renders the whole layout in rip-sized steps; returns sectors zero-filled. */
static uint32_t render(const struct layout *l, struct image_drive *d, const char *path)
{
    static uint8_t buf[256 * SECTOR];
    FILE *f = path ? fopen(path, "wb") : NULL;
    uint32_t zero_filled = 0;
    for (uint32_t s = 0; s < l->total.value; s += 256) {
        uint32_t n = l->total.value - s < 256 ? l->total.value - s : 256;
        struct chunk_result r = layout_fill(l, image_read, d, (struct sector_index){s}, (struct sector_count){n}, buf);
        CHECK(r.status == SECTOR_READ_OK);
        zero_filled += r.zero_filled.value;
        if (f)
            fwrite(buf, SECTOR, n, f);
    }
    if (f)
        fclose(f);
    return zero_filled;
}

static void full_layout_copies_the_partition(struct image_drive *d)
{
    struct layout l;
    CHECK(layout_full((struct sector_count){(uint32_t)(d->len / SECTOR)}, &l).kind == LAYOUT_OK);
    CHECK_EQ_U64(l.total.value, 4096);
    CHECK_EQ_U64(render(&l, d, NULL), REFUSED_END - REFUSED_FIRST);
    layout_free(&l);
}

static void rebuilt_layout(struct image_drive *d)
{
    struct layout l;
    struct layout_result r = layout_rebuilt(image_read, d, (struct sector_count){(uint32_t)(d->len / SECTOR)}, &l);
    CHECK(r.kind == LAYOUT_OK);
    if (r.kind != LAYOUT_OK)
        return;

    char text[4096];
    int n = snprintf(text, sizeof(text), "total=%u data=%u segments=%u\n", (unsigned)l.total.value,
                     (unsigned)l.data.value, (unsigned)l.segment_count);
    for (uint32_t i = 0; i < l.segment_count; i++) {
        const struct segment *s = &l.segments[i];
        n += snprintf(text + n, sizeof(text) - n, "%-6s out=%u count=%u", source_name(s->source),
                      (unsigned)s->out_first.value, (unsigned)s->count.value);
        if (s->source == SEGMENT_DISC)
            n += snprintf(text + n, sizeof(text) - n, " disc=%u", (unsigned)s->disc_first.value);
        n += snprintf(text + n, sizeof(text) - n, "\n");
    }
    check_snapshot("rebuilt_layout", text);

    CHECK_EQ_U64(render(&l, d, "out/rebuilt.iso"), 0);
    layout_free(&l);
}

/* File data is never a security range; a refusal there means a damaged file. */
static void refused_file_data_fails_rebuild(struct image_drive *d)
{
    struct layout l;
    CHECK(layout_rebuilt(image_read, d, (struct sector_count){(uint32_t)(d->len / SECTOR)}, &l).kind == LAYOUT_OK);
    d->refuse_first = 2501;
    d->refuse_end = 2502;
    static uint8_t buf[256 * SECTOR];
    struct chunk_result r = layout_fill(&l, image_read, d, (struct sector_index){0}, l.total, buf);
    CHECK(r.status == SECTOR_READ_ERROR);
    CHECK_EQ_U64(r.failed_sector.value, 2501);
    d->refuse_first = d->refuse_end = 0;
    layout_free(&l);
}

static void rejects_bad_input(struct image_drive *d)
{
    struct layout l;
    struct sector_count disc = {(uint32_t)(d->len / SECTOR)};
    uint8_t *descriptor = d->data + 32 * SECTOR;

    descriptor[0] = 'm';
    CHECK(layout_rebuilt(image_read, d, disc, &l).kind == LAYOUT_ERR_NOT_XDVDFS);
    descriptor[0] = 'M';

    /* Root table beyond the partition. */
    uint8_t saved = descriptor[0x17];
    descriptor[0x17] = 0x01;
    CHECK(layout_rebuilt(image_read, d, disc, &l).kind == LAYOUT_ERR_CORRUPT);
    descriptor[0x17] = saved;

    /* Root entry whose right child points past the table. */
    uint8_t *root = d->data + 1000 * SECTOR;
    uint8_t right_lo = root[2], right_hi = root[3];
    root[2] = 0xF0;
    root[3] = 0x01;
    CHECK(layout_rebuilt(image_read, d, disc, &l).kind == LAYOUT_ERR_CORRUPT);
    root[2] = right_lo;
    root[3] = right_hi;

    CHECK(layout_rebuilt(image_read, d, disc, &l).kind == LAYOUT_OK);
    layout_free(&l);
}

void test_layout(void)
{
    struct image_drive d = {0};
    d.data = read_fixture("../out/disc.img", &d.len);
    full_layout_copies_the_partition(&d);
    rebuilt_layout(&d);
    refused_file_data_fails_rebuild(&d);
    rejects_bad_input(&d);
    free(d.data);
}
