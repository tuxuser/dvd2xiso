#ifndef PROGRESS_H
#define PROGRESS_H

#include <stdbool.h>
#include <stddef.h>

#include "units.h"

struct optional_duration {
    bool present;
    struct duration_ms value;
};

/* Longest ETA format_duration can show. */
#define PROGRESS_ETA_MAX_MS (100u * 3600 * 1000 - 1)

struct byte_rate {
    uint64_t bytes_per_second;
};

struct permille {
    uint32_t value;
};

struct progress_stats {
    struct permille fraction;
    struct byte_rate rate;
    /* Absent until a transfer rate is known. */
    struct optional_duration eta;
};

struct progress_stats progress_compute(struct byte_count done, struct byte_count total, struct duration_ms elapsed);

void format_duration(char *out, size_t cap, struct duration_ms d);
/* Decimal megabytes per second, one fractional digit. */
void format_rate(char *out, size_t cap, struct byte_rate rate);
/* Binary mebibytes, one fractional digit. */
void format_size(char *out, size_t cap, struct byte_count size);

#endif
