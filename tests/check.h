#ifndef CHECK_H
#define CHECK_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int check_failures;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__,       \
                    __LINE__, #cond);                                     \
            check_failures++;                                             \
        }                                                                 \
    } while (0)

#define CHECK_EQ_U64(actual, expected)                                    \
    do {                                                                  \
        unsigned long long a_ = (actual), e_ = (expected);                \
        if (a_ != e_) {                                                   \
            fprintf(stderr, "%s:%d: %s == %llu, expected %llu\n",         \
                    __FILE__, __LINE__, #actual, a_, e_);                 \
            check_failures++;                                             \
        }                                                                 \
    } while (0)

#define CHECK_EQ_STR(actual, expected)                                    \
    do {                                                                  \
        const char *a_ = (actual), *e_ = (expected);                      \
        if (strcmp(a_, e_) != 0) {                                        \
            fprintf(stderr, "%s:%d: %s == \"%s\", expected \"%s\"\n",     \
                    __FILE__, __LINE__, #actual, a_, e_);                 \
            check_failures++;                                             \
        }                                                                 \
    } while (0)

/* Reads a whole file into a malloc buffer; aborts the test run on failure. */
uint8_t *read_fixture(const char *name, size_t *len);

/* Compares text to tests/snapshots/<name>.txt. With UPDATE_SNAPSHOTS=1 the
 * snapshot is written instead. */
void check_snapshot(const char *name, const char *text);

#endif
