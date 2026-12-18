#ifndef XPR_H
#define XPR_H

#include <stddef.h>
#include <stdint.h>

/* Decodes the first mip level of a DXT1/DXT3/DXT5 XPR0 texture, the format
 * used by XBE title images. */

enum xpr_error {
    XPR_OK,
    XPR_ERR_TRUNCATED,
    XPR_ERR_MAGIC,
    XPR_ERR_FORMAT,
    XPR_ERR_CAPACITY,
};

struct xpr_size {
    uint32_t width;
    uint32_t height;
};

enum xpr_error xpr_size(const uint8_t *buf, size_t len, struct xpr_size *out);

/* Writes width * height pixels as 0xAARRGGBB, row-major. */
enum xpr_error xpr_decode(const uint8_t *buf, size_t len, uint32_t *argb, size_t capacity);

#endif
