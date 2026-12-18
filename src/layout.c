#include "layout.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "xdvdfs.h"

#define SECTOR XDVDFS_SECTOR_SIZE
#define OFF_ROOT_SECTOR 0x14
#define OFF_ROOT_SIZE 0x18

#define ENTRY_LEFT 0x00
#define ENTRY_RIGHT 0x02
#define ENTRY_START 0x04
#define ENTRY_SIZE 0x08
#define ENTRY_ATTRIBUTES 0x0C
#define ENTRY_NAME_LENGTH 0x0D
#define ENTRY_NAME 0x0E
#define ATTRIBUTE_DIRECTORY 0x10

/* extract-xiso pads images to 64 KiB. */
#define PAD_SECTORS 32u
#define FIRST_DATA_SECTOR (XDVDFS_DESCRIPTOR_SECTOR + 1)
/* Child offsets are 16-bit dword counts, so no entry starts past 256 KiB. */
#define TABLE_SIZE_MAX (0x10000u * 4 + SECTOR)
/* A table starting with this offset value holds no entries. */
#define EMPTY_TABLE_MARK 0xFFFF

struct table {
    uint32_t old_sector;
    uint32_t size;
    uint8_t *data;
    uint32_t new_sector;
};

/* One directory entry, to be patched with its new start sector. */
struct entry_ref {
    uint32_t table;
    uint32_t offset;
    uint32_t old_sector;
    uint32_t size;
    bool is_dir;
    /* Table index for a directory; new start sector for a file. */
    uint32_t target;
};

struct builder {
    sector_reader read;
    void *ctx;
    struct sector_count disc;
    struct table *tables;
    uint32_t table_count;
    struct entry_ref *refs;
    uint32_t ref_count;
    struct layout *out;
};

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t sectors_for(uint32_t bytes)
{
    return (uint32_t)(((uint64_t)bytes + SECTOR - 1) / SECTOR);
}

static struct layout_result result(enum layout_error kind, uint32_t sector)
{
    return (struct layout_result){.kind = kind, .sector = {sector}};
}

static bool grow(void **array, uint32_t count, size_t item)
{
    /* Doubles at powers of two. */
    if (count & (count - 1))
        return true;
    void *p = realloc(*array, (count ? count * 2 : 1) * item);
    if (!p)
        return false;
    *array = p;
    return true;
}

static bool own(struct layout *l, uint8_t *block)
{
    if (!grow((void **)&l->owned, l->owned_count, sizeof(*l->owned)))
        return false;
    l->owned[l->owned_count++] = block;
    return true;
}

static bool add_segment(struct layout *l, struct segment s)
{
    if (s.count.value == 0)
        return true;
    if (!grow((void **)&l->segments, l->segment_count, sizeof(*l->segments)))
        return false;
    l->segments[l->segment_count++] = s;
    return true;
}

static bool in_disc(const struct builder *b, uint32_t first, uint32_t count)
{
    return (uint64_t)first + count <= b->disc.value;
}

static struct layout_result push_table(struct builder *b, uint32_t sector, uint32_t size, uint32_t *index)
{
    for (uint32_t i = 0; i < b->table_count; i++) {
        if (b->tables[i].old_sector == sector)
            return result(LAYOUT_ERR_CORRUPT, sector);
    }
    if (size > TABLE_SIZE_MAX || !in_disc(b, sector, sectors_for(size)))
        return result(LAYOUT_ERR_CORRUPT, sector);
    if (!grow((void **)&b->tables, b->table_count, sizeof(*b->tables)))
        return result(LAYOUT_ERR_NO_MEMORY, sector);
    *index = b->table_count;
    b->tables[b->table_count++] = (struct table){.old_sector = sector, .size = size};
    return result(LAYOUT_OK, 0);
}

static struct layout_result load_table(struct builder *b, uint32_t index)
{
    struct table *t = &b->tables[index];
    uint32_t sectors = sectors_for(t->size);
    t->data = malloc((size_t)sectors * SECTOR);
    if (!t->data || !own(b->out, t->data)) {
        free(t->data);
        t->data = NULL;
        return result(LAYOUT_ERR_NO_MEMORY, t->old_sector);
    }
    if (b->read(b->ctx, (struct sector_index){t->old_sector}, (struct sector_count){sectors}, t->data) !=
        SECTOR_READ_OK)
        return result(LAYOUT_ERR_READ, t->old_sector);
    return result(LAYOUT_OK, 0);
}

/* Walks the entry tree of one table, recording each entry and queueing
 * sub-directory tables. */
static struct layout_result walk_table(struct builder *b, uint32_t index)
{
    uint32_t size = b->tables[index].size;
    uint32_t sector = b->tables[index].old_sector;
    if (rd16(b->tables[index].data + ENTRY_LEFT) == EMPTY_TABLE_MARK)
        return result(LAYOUT_OK, 0);
    uint32_t slots = size / 4;
    uint8_t *visited = calloc(slots ? slots : 1, 1);
    uint32_t *stack = malloc((slots + 1) * sizeof(*stack));
    struct layout_result r = result(LAYOUT_OK, 0);
    if (!visited || !stack) {
        r = result(LAYOUT_ERR_NO_MEMORY, sector);
        goto done;
    }

    uint32_t depth = 0;
    stack[depth++] = 0;
    while (depth > 0 && r.kind == LAYOUT_OK) {
        uint32_t off = stack[--depth];
        const uint8_t *e = b->tables[index].data + off;
        if ((uint64_t)off + ENTRY_NAME > size || off + ENTRY_NAME + e[ENTRY_NAME_LENGTH] > size ||
            e[ENTRY_NAME_LENGTH] == 0 || visited[off / 4]) {
            r = result(LAYOUT_ERR_CORRUPT, sector);
            break;
        }
        visited[off / 4] = 1;

        struct entry_ref ref = {
            .table = index,
            .offset = off,
            .old_sector = rd32(e + ENTRY_START),
            .size = rd32(e + ENTRY_SIZE),
            .is_dir = (e[ENTRY_ATTRIBUTES] & ATTRIBUTE_DIRECTORY) != 0,
        };
        if (ref.is_dir && ref.size > 0) {
            r = push_table(b, ref.old_sector, ref.size, &ref.target);
            if (r.kind != LAYOUT_OK)
                break;
        }
        if (!grow((void **)&b->refs, b->ref_count, sizeof(*b->refs))) {
            r = result(LAYOUT_ERR_NO_MEMORY, sector);
            break;
        }
        b->refs[b->ref_count++] = ref;

        uint16_t children[2] = {rd16(e + ENTRY_LEFT), rd16(e + ENTRY_RIGHT)};
        for (int i = 0; i < 2; i++) {
            if (children[i] == 0)
                continue;
            if (depth > slots) {
                r = result(LAYOUT_ERR_CORRUPT, sector);
                break;
            }
            stack[depth++] = (uint32_t)children[i] * 4;
        }
    }
done:
    free(visited);
    free(stack);
    return r;
}

static int compare_files(const void *a, const void *b)
{
    const struct entry_ref *x = *(const struct entry_ref *const *)a, *y = *(const struct entry_ref *const *)b;
    if (x->old_sector != y->old_sector)
        return x->old_sector < y->old_sector ? -1 : 1;
    return x->size < y->size ? -1 : x->size > y->size;
}

static struct layout_result place(struct builder *b, uint8_t *descriptor)
{
    struct layout *l = b->out;
    uint32_t cursor = FIRST_DATA_SECTOR;

    if (!add_segment(l, (struct segment){.count = {XDVDFS_DESCRIPTOR_SECTOR}, .source = SEGMENT_ZERO}) ||
        !add_segment(l, (struct segment){.out_first = {XDVDFS_DESCRIPTOR_SECTOR},
                                         .count = {1},
                                         .source = SEGMENT_MEMORY,
                                         .memory = descriptor}))
        return result(LAYOUT_ERR_NO_MEMORY, 0);

    for (uint32_t i = 0; i < b->table_count; i++) {
        struct table *t = &b->tables[i];
        t->new_sector = cursor;
        struct segment s = {.out_first = {cursor}, .count = {sectors_for(t->size)}, .source = SEGMENT_MEMORY,
                            .memory = t->data};
        if (!add_segment(l, s))
            return result(LAYOUT_ERR_NO_MEMORY, t->old_sector);
        cursor += s.count.value;
    }

    /* Files in disc order, so the drive reads forward. */
    struct entry_ref **files = malloc((b->ref_count ? b->ref_count : 1) * sizeof(*files));
    if (!files)
        return result(LAYOUT_ERR_NO_MEMORY, 0);
    uint32_t file_count = 0;
    for (uint32_t i = 0; i < b->ref_count; i++) {
        if (!b->refs[i].is_dir && b->refs[i].size > 0)
            files[file_count++] = &b->refs[i];
    }
    qsort(files, file_count, sizeof(*files), compare_files);

    struct layout_result r = result(LAYOUT_OK, 0);
    const struct entry_ref *previous = NULL;
    for (uint32_t i = 0; i < file_count; i++) {
        struct entry_ref *f = files[i];
        /* Entries sharing the same data keep sharing it. */
        if (previous && previous->old_sector == f->old_sector && previous->size == f->size) {
            f->target = previous->target;
            continue;
        }
        uint32_t sectors = sectors_for(f->size);
        if (!in_disc(b, f->old_sector, sectors)) {
            r = result(LAYOUT_ERR_CORRUPT, f->old_sector);
            break;
        }
        f->target = cursor;
        if (!add_segment(l, (struct segment){.out_first = {cursor},
                                             .count = {sectors},
                                             .source = SEGMENT_DISC,
                                             .disc_first = {f->old_sector}})) {
            r = result(LAYOUT_ERR_NO_MEMORY, f->old_sector);
            break;
        }
        cursor += sectors;
        previous = f;
    }
    free(files);
    if (r.kind != LAYOUT_OK)
        return r;

    l->data.value = cursor - FIRST_DATA_SECTOR;
    l->total.value = (cursor + PAD_SECTORS - 1) / PAD_SECTORS * PAD_SECTORS;
    if (!add_segment(l, (struct segment){.out_first = {cursor}, .count = {l->total.value - cursor},
                                         .source = SEGMENT_ZERO}))
        return result(LAYOUT_ERR_NO_MEMORY, 0);
    return r;
}

static void patch(struct builder *b, uint8_t *descriptor)
{
    for (uint32_t i = 0; i < b->ref_count; i++) {
        const struct entry_ref *ref = &b->refs[i];
        uint32_t sector = 0;
        if (ref->size > 0)
            sector = ref->is_dir ? b->tables[ref->target].new_sector : ref->target;
        wr32(b->tables[ref->table].data + ref->offset + ENTRY_START, sector);
    }
    wr32(descriptor + OFF_ROOT_SECTOR, b->tables[0].new_sector);
}

struct layout_result layout_rebuilt(sector_reader read, void *ctx, struct sector_count disc, struct layout *out)
{
    memset(out, 0, sizeof(*out));
    struct builder b = {.read = read, .ctx = ctx, .disc = disc, .out = out};
    struct layout_result r;

    uint8_t *descriptor = malloc(SECTOR);
    if (!descriptor || !own(out, descriptor)) {
        free(descriptor);
        r = result(LAYOUT_ERR_NO_MEMORY, XDVDFS_DESCRIPTOR_SECTOR);
        goto done;
    }
    if (!in_disc(&b, XDVDFS_DESCRIPTOR_SECTOR, 1) ||
        read(ctx, (struct sector_index){XDVDFS_DESCRIPTOR_SECTOR}, (struct sector_count){1}, descriptor) !=
            SECTOR_READ_OK) {
        r = result(LAYOUT_ERR_READ, XDVDFS_DESCRIPTOR_SECTOR);
        goto done;
    }
    if (!xdvdfs_is_volume_descriptor(descriptor)) {
        r = result(LAYOUT_ERR_NOT_XDVDFS, XDVDFS_DESCRIPTOR_SECTOR);
        goto done;
    }

    uint32_t root;
    uint32_t root_size = rd32(descriptor + OFF_ROOT_SIZE);
    r = root_size == 0 ? result(LAYOUT_ERR_CORRUPT, XDVDFS_DESCRIPTOR_SECTOR)
                       : push_table(&b, rd32(descriptor + OFF_ROOT_SECTOR), root_size, &root);
    for (uint32_t i = 0; r.kind == LAYOUT_OK && i < b.table_count; i++) {
        r = load_table(&b, i);
        if (r.kind == LAYOUT_OK)
            r = walk_table(&b, i);
    }
    if (r.kind == LAYOUT_OK)
        r = place(&b, descriptor);
    if (r.kind == LAYOUT_OK)
        patch(&b, descriptor);

done:
    free(b.tables);
    free(b.refs);
    if (r.kind != LAYOUT_OK)
        layout_free(out);
    return r;
}

struct layout_result layout_full(struct sector_count disc, struct layout *out)
{
    memset(out, 0, sizeof(*out));
    if (disc.value == 0)
        return result(LAYOUT_ERR_CORRUPT, 0);
    if (!add_segment(out, (struct segment){.count = disc, .source = SEGMENT_DISC}))
        return result(LAYOUT_ERR_NO_MEMORY, 0);
    out->total = disc;
    out->data = disc;
    out->zero_fill_refused = true;
    return result(LAYOUT_OK, 0);
}

void layout_free(struct layout *l)
{
    for (uint32_t i = 0; i < l->owned_count; i++)
        free(l->owned[i]);
    free(l->owned);
    free(l->segments);
    memset(l, 0, sizeof(*l));
}

const char *layout_error_name(enum layout_error err)
{
    switch (err) {
    case LAYOUT_OK:
        return "no error";
    case LAYOUT_ERR_READ:
        return "read failed";
    case LAYOUT_ERR_NOT_XDVDFS:
        return "no XDVDFS volume";
    case LAYOUT_ERR_CORRUPT:
        return "corrupt directory";
    case LAYOUT_ERR_NO_MEMORY:
        return "out of memory";
    }
    return "unknown";
}

struct strict_reader {
    sector_reader read;
    void *ctx;
};

static enum sector_read_status read_strict(void *ctx, struct sector_index first, struct sector_count count,
                                           uint8_t *buf)
{
    struct strict_reader *s = ctx;
    enum sector_read_status st = s->read(s->ctx, first, count, buf);
    return st == SECTOR_READ_REFUSED ? SECTOR_READ_ERROR : st;
}

static const struct segment *find_segment(const struct layout *l, uint32_t sector)
{
    uint32_t lo = 0, hi = l->segment_count;
    while (hi - lo > 1) {
        uint32_t mid = (lo + hi) / 2;
        if (l->segments[mid].out_first.value <= sector)
            lo = mid;
        else
            hi = mid;
    }
    return &l->segments[lo];
}

struct chunk_result layout_fill(const struct layout *l, sector_reader read, void *ctx, struct sector_index first,
                                struct sector_count count, uint8_t *buf)
{
    struct chunk_result total = {.status = SECTOR_READ_OK};
    struct strict_reader strict = {.read = read, .ctx = ctx};
    if (!l->zero_fill_refused) {
        read = read_strict;
        ctx = &strict;
    }
    uint32_t sector = first.value, end = first.value + count.value;
    while (sector < end) {
        const struct segment *s = find_segment(l, sector);
        uint32_t skip = sector - s->out_first.value;
        uint32_t n = s->count.value - skip;
        if (n > end - sector)
            n = end - sector;
        uint8_t *dst = buf + (size_t)(sector - first.value) * SECTOR;

        switch (s->source) {
        case SEGMENT_ZERO:
            memset(dst, 0, (size_t)n * SECTOR);
            break;
        case SEGMENT_MEMORY:
            memcpy(dst, s->memory + (size_t)skip * SECTOR, (size_t)n * SECTOR);
            break;
        case SEGMENT_DISC: {
            struct chunk_result r =
                chunk_read(read, ctx, (struct sector_index){s->disc_first.value + skip}, (struct sector_count){n}, dst);
            total.zero_filled.value += r.zero_filled.value;
            if (r.status != SECTOR_READ_OK) {
                total.status = r.status;
                total.failed_sector = r.failed_sector;
                return total;
            }
            break;
        }
        }
        sector += n;
    }
    return total;
}
