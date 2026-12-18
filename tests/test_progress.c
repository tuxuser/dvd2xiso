#include "check.h"
#include "progress.h"

static void stats(void)
{
    struct progress_stats s = progress_compute(bytes_of(50ull * 1000000), bytes_of(200ull * 1000000),
                                               (struct duration_ms){10000});
    CHECK_EQ_U64(s.fraction.value, 250);
    CHECK_EQ_U64(s.rate.bytes_per_second, 5000000);
    CHECK(s.eta.present);
    CHECK_EQ_U64(s.eta.value.value, 30000);

    s = progress_compute(bytes_of(0), bytes_of(100), (struct duration_ms){0});
    CHECK_EQ_U64(s.fraction.value, 0);
    CHECK_EQ_U64(s.rate.bytes_per_second, 0);
    CHECK(!s.eta.present);

    s = progress_compute(bytes_of(100), bytes_of(100), (struct duration_ms){2000});
    CHECK_EQ_U64(s.fraction.value, 1000);
    CHECK(s.eta.present);
    CHECK_EQ_U64(s.eta.value.value, 0);

    /* 7 GB at 20 MB/s must not overflow. */
    s = progress_compute(bytes_of(7000000000ull), bytes_of(7825162240ull), (struct duration_ms){350000});
    CHECK_EQ_U64(s.rate.bytes_per_second, 20000000);
    CHECK_EQ_U64(s.eta.value.value, 41258);

    /* A stalled start must not wrap the ETA. */
    s = progress_compute(bytes_of(1000), bytes_of(7825162240ull), (struct duration_ms){60000});
    CHECK(!s.eta.present);
}

static void formatting(void)
{
    char buf[32];
    format_duration(buf, sizeof(buf), (struct duration_ms){0});
    CHECK_EQ_STR(buf, "00:00:00");
    format_duration(buf, sizeof(buf), (struct duration_ms){3723999});
    CHECK_EQ_STR(buf, "01:02:03");
    format_duration(buf, sizeof(buf), (struct duration_ms){PROGRESS_ETA_MAX_MS});
    CHECK_EQ_STR(buf, "99:59:59");

    format_rate(buf, sizeof(buf), (struct byte_rate){0});
    CHECK_EQ_STR(buf, "0.0 MB/s");
    format_rate(buf, sizeof(buf), (struct byte_rate){12345678});
    CHECK_EQ_STR(buf, "12.3 MB/s");

    format_size(buf, sizeof(buf), bytes_of(7825162240ull));
    CHECK_EQ_STR(buf, "7462.7 MiB");
}

void test_progress(void)
{
    stats();
    formatting();
}
