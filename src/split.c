#include "split.h"

#include <stdio.h>

struct split_part_count split_part_count(struct byte_count total)
{
    if (total.value <= SPLIT_PART_BYTES)
        return (struct split_part_count){1};
    return (struct split_part_count){(uint32_t)((total.value + SPLIT_PART_BYTES - 1) / SPLIT_PART_BYTES)};
}

struct split_location split_locate(struct byte_count offset)
{
    uint64_t in_part = offset.value % SPLIT_PART_BYTES;
    return (struct split_location){
        .part = {(uint32_t)(offset.value / SPLIT_PART_BYTES)},
        .offset_in_part = in_part,
        .remaining_in_part = SPLIT_PART_BYTES - in_part,
    };
}

bool split_part_name(char *out, size_t cap, const char *stem, struct split_part_index index,
                     struct split_part_count count)
{
    int n;
    if (count.value == 1)
        n = snprintf(out, cap, "%s.iso", stem);
    else
        n = snprintf(out, cap, "%s.%u.iso", stem, (unsigned)index.value + 1);
    return n >= 0 && (size_t)n < cap;
}
