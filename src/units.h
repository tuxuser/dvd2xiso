#ifndef UNITS_H
#define UNITS_H

#include <stdint.h>

struct byte_count {
    uint64_t value;
};

struct duration_ms {
    uint32_t value;
};

struct sector_index {
    uint32_t value;
};

struct sector_count {
    uint32_t value;
};

static inline struct byte_count bytes_of(uint64_t value)
{
    return (struct byte_count){value};
}

#endif
