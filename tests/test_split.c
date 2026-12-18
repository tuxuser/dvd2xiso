#include "check.h"
#include "split.h"

/* Whole clusters up to 2 MiB still leave the allocation below 4 GiB. */
static void part_fits_fatx(void)
{
    CHECK_EQ_U64(SPLIT_PART_BYTES % (2ull << 20), 0);
    CHECK(SPLIT_PART_BYTES < (1ull << 32));
}

static void part_count(void)
{
    CHECK_EQ_U64(split_part_count(bytes_of(0)).value, 1);
    CHECK_EQ_U64(split_part_count(bytes_of(SPLIT_PART_BYTES)).value, 1);
    CHECK_EQ_U64(split_part_count(bytes_of(SPLIT_PART_BYTES + 2048)).value, 2);
    /* Full XGD1 game partition. */
    CHECK_EQ_U64(split_part_count(bytes_of(3820880ull * 2048)).value, 2);
}

static void locate(void)
{
    struct split_location loc = split_locate(bytes_of(SPLIT_PART_BYTES + 4096));
    CHECK_EQ_U64(loc.part.value, 1);
    CHECK_EQ_U64(loc.offset_in_part, 4096);

    loc = split_locate(bytes_of(SPLIT_PART_BYTES - 2048));
    CHECK_EQ_U64(loc.part.value, 0);
    CHECK_EQ_U64(loc.remaining_in_part, 2048);
}

static void part_name(void)
{
    char name[64];
    struct split_part_count one = {1}, two = {2};

    CHECK(split_part_name(name, sizeof(name), "Halo", (struct split_part_index){0}, one));
    CHECK_EQ_STR(name, "Halo.iso");

    CHECK(split_part_name(name, sizeof(name), "Halo", (struct split_part_index){0}, two));
    CHECK_EQ_STR(name, "Halo.1.iso");
    CHECK(split_part_name(name, sizeof(name), "Halo", (struct split_part_index){1}, two));
    CHECK_EQ_STR(name, "Halo.2.iso");

    CHECK(!split_part_name(name, 8, "Halo", (struct split_part_index){1}, two));
}

void test_split(void)
{
    part_fits_fatx();
    part_count();
    locate();
    part_name();
}
