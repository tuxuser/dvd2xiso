#ifndef XBE_H
#define XBE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bytes needed by xbe_headers_size. */
#define XBE_PREFIX_SIZE 0x178u
#define XBE_TITLE_CHARS 40

enum xbe_error {
    XBE_OK,
    XBE_ERR_TRUNCATED,
    XBE_ERR_MAGIC,
    XBE_ERR_RANGE,
};

struct xbe_title_id {
    uint32_t value;
};

/* A byte range in the XBE file. */
struct xbe_file_span {
    uint32_t offset;
    uint32_t size;
};

struct xbe_optional_span {
    bool present;
    struct xbe_file_span span;
};

struct xbe_info {
    struct xbe_title_id title_id;
    /* ASCII; other code points are replaced with '?'. */
    char title[XBE_TITLE_CHARS + 1];
    struct xbe_optional_span title_image;
};

const char *xbe_error_name(enum xbe_error err);

enum xbe_error xbe_headers_size(const uint8_t *buf, size_t len, size_t *out);

/* headers must hold the full XBE header region (xbe_headers_size bytes). */
enum xbe_error xbe_parse(const uint8_t *headers, size_t len, struct xbe_info *out);

#endif
