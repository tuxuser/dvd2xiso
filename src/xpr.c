#include "xpr.h"

#include <stdbool.h>
#include <string.h>

#define OFF_HEADER_SIZE 0x08
#define OFF_FORMAT 0x18
#define RESOURCE_END 0x20

enum dxt_kind {
    DXT1 = 0x0C,
    DXT3 = 0x0E,
    DXT5 = 0x0F,
};

struct texture {
    enum dxt_kind kind;
    struct xpr_size size;
    size_t data_offset;
    size_t data_size;
};

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static enum xpr_error read_texture(const uint8_t *buf, size_t len, struct texture *out)
{
    if (len < RESOURCE_END)
        return XPR_ERR_TRUNCATED;
    if (memcmp(buf, "XPR0", 4) != 0)
        return XPR_ERR_MAGIC;

    uint32_t format = rd32(buf + OFF_FORMAT);
    uint32_t code = (format >> 8) & 0xFF;
    if (code != DXT1 && code != DXT3 && code != DXT5)
        return XPR_ERR_FORMAT;

    out->kind = (enum dxt_kind)code;
    out->size.width = 1u << ((format >> 20) & 0xF);
    out->size.height = 1u << ((format >> 24) & 0xF);
    out->data_offset = rd32(buf + OFF_HEADER_SIZE);

    size_t blocks = (size_t)((out->size.width + 3) / 4) * ((out->size.height + 3) / 4);
    out->data_size = blocks * (code == DXT1 ? 8 : 16);
    if (out->data_offset > len || len - out->data_offset < out->data_size)
        return XPR_ERR_TRUNCATED;
    return XPR_OK;
}

enum xpr_error xpr_size(const uint8_t *buf, size_t len, struct xpr_size *out)
{
    struct texture tex;
    enum xpr_error err = read_texture(buf, len, &tex);
    if (err == XPR_OK)
        *out = tex.size;
    return err;
}

static uint32_t expand565(uint16_t c)
{
    uint32_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return 0xFF000000u | r << 16 | g << 8 | b;
}

static uint32_t mix(uint32_t a, uint32_t b, uint32_t wa, uint32_t wb)
{
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        uint32_t ca = (a >> shift) & 0xFF, cb = (b >> shift) & 0xFF;
        out |= ((ca * wa + cb * wb) / (wa + wb)) << shift;
    }
    return out;
}

/* Decodes a DXT color block into 16 ARGB texels. */
static void color_block(const uint8_t *p, bool allow_transparent, uint32_t texels[16])
{
    uint16_t c0 = rd16(p), c1 = rd16(p + 2);
    uint32_t palette[4] = {expand565(c0), expand565(c1)};
    if (c0 > c1 || !allow_transparent) {
        palette[2] = mix(palette[0], palette[1], 2, 1);
        palette[3] = mix(palette[0], palette[1], 1, 2);
    } else {
        palette[2] = mix(palette[0], palette[1], 1, 1);
        palette[3] = 0;
    }
    uint32_t idx = rd32(p + 4);
    for (int i = 0; i < 16; i++)
        texels[i] = palette[(idx >> (2 * i)) & 3];
}

static void dxt3_alpha(const uint8_t *p, uint32_t texels[16])
{
    for (int i = 0; i < 16; i++) {
        uint32_t a = (p[i / 2] >> (4 * (i & 1))) & 0xF;
        texels[i] = (texels[i] & 0x00FFFFFFu) | (a * 17) << 24;
    }
}

static void dxt5_alpha(const uint8_t *p, uint32_t texels[16])
{
    uint32_t a[8] = {p[0], p[1]};
    if (a[0] > a[1]) {
        for (int i = 1; i < 7; i++)
            a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
    } else {
        for (int i = 1; i < 5; i++)
            a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
        a[6] = 0;
        a[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++)
        bits |= (uint64_t)p[2 + i] << (8 * i);
    for (int i = 0; i < 16; i++)
        texels[i] = (texels[i] & 0x00FFFFFFu) | a[(bits >> (3 * i)) & 7] << 24;
}

enum xpr_error xpr_decode(const uint8_t *buf, size_t len, uint32_t *argb, size_t capacity)
{
    struct texture tex;
    enum xpr_error err = read_texture(buf, len, &tex);
    if (err != XPR_OK)
        return err;
    uint32_t w = tex.size.width, h = tex.size.height;
    if (capacity < (size_t)w * h)
        return XPR_ERR_CAPACITY;

    const uint8_t *block = buf + tex.data_offset;
    for (uint32_t by = 0; by < h; by += 4) {
        for (uint32_t bx = 0; bx < w; bx += 4) {
            uint32_t texels[16];
            if (tex.kind == DXT1) {
                color_block(block, true, texels);
                block += 8;
            } else {
                color_block(block + 8, false, texels);
                if (tex.kind == DXT3)
                    dxt3_alpha(block, texels);
                else
                    dxt5_alpha(block, texels);
                block += 16;
            }
            for (uint32_t y = 0; y < 4 && by + y < h; y++)
                for (uint32_t x = 0; x < 4 && bx + x < w; x++)
                    argb[(by + y) * w + bx + x] = texels[y * 4 + x];
        }
    }
    return XPR_OK;
}
