#ifndef SPLIT_H
#define SPLIT_H

#include <stdbool.h>
#include <stddef.h>

#include "units.h"

/* Largest sector multiple below the FATX file size limit of 4 GiB - 1. */
#define SPLIT_PART_BYTES 0xFFFFF800ull
_Static_assert(SPLIT_PART_BYTES % 2048 == 0, "parts must end on a sector boundary");

struct split_part_index {
    uint32_t value;
};

struct split_part_count {
    uint32_t value;
};

struct split_location {
    struct split_part_index part;
    uint64_t offset_in_part;
    uint64_t remaining_in_part;
};

struct split_part_count split_part_count(struct byte_count total);
struct split_location split_locate(struct byte_count offset);

/* Writes "<stem>.iso" for a single part, else "<stem>.<index + 1>.iso".
 * Returns false when the name does not fit. */
bool split_part_name(char *out, size_t cap, const char *stem, struct split_part_index index,
                     struct split_part_count count);

#endif
