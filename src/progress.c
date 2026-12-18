#include "progress.h"

#include <stdio.h>

struct progress_stats progress_compute(struct byte_count done, struct byte_count total, struct duration_ms elapsed)
{
    struct progress_stats s = {0};
    if (total.value > 0)
        s.fraction.value = (uint32_t)(done.value * 1000 / total.value);
    if (elapsed.value > 0)
        s.rate.bytes_per_second = done.value * 1000 / elapsed.value;
    if (s.rate.bytes_per_second > 0) {
        uint64_t eta = (total.value - done.value) * 1000 / s.rate.bytes_per_second;
        if (eta <= PROGRESS_ETA_MAX_MS) {
            s.eta.present = true;
            s.eta.value.value = (uint32_t)eta;
        }
    }
    return s;
}

void format_duration(char *out, size_t cap, struct duration_ms d)
{
    uint32_t s = d.value / 1000;
    snprintf(out, cap, "%02u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
}

void format_rate(char *out, size_t cap, struct byte_rate rate)
{
    uint64_t tenths = rate.bytes_per_second / 100000;
    snprintf(out, cap, "%u.%u MB/s", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
}

void format_size(char *out, size_t cap, struct byte_count size)
{
    uint64_t tenths = (size.value * 10 + (1u << 19)) >> 20;
    snprintf(out, cap, "%u.%u MiB", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
}
