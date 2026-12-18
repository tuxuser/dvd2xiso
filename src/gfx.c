#include "gfx.h"

#include <hal/video.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const unsigned char font[] = {
#include <hal/font_unscii_16.h>
};

static uint32_t back[GFX_WIDTH * GFX_HEIGHT];

void gfx_init(void)
{
    XVideoSetMode(GFX_WIDTH, GFX_HEIGHT, 32, REFRESH_DEFAULT);
}

void gfx_clear(uint32_t color)
{
    for (int i = 0; i < GFX_WIDTH * GFX_HEIGHT; i++)
        back[i] = color;
}

void gfx_rect(int x, int y, int w, int h, uint32_t color)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > GFX_WIDTH ? GFX_WIDTH : x + w;
    int y1 = y + h > GFX_HEIGHT ? GFX_HEIGHT : y + h;
    for (int py = y0; py < y1; py++)
        for (int px = x0; px < x1; px++)
            back[py * GFX_WIDTH + px] = color;
}

static void glyph(int x, int y, uint32_t color, unsigned char c)
{
    const unsigned char *rows = font + c * FONT_HEIGHT;
    for (int row = 0; row < FONT_HEIGHT; row++) {
        int py = y + row;
        if (py < 0 || py >= GFX_HEIGHT)
            continue;
        for (int col = 0; col < FONT_WIDTH; col++) {
            int px = x + col;
            if (px >= 0 && px < GFX_WIDTH && (rows[row] & (0x80 >> col)))
                back[py * GFX_WIDTH + px] = color;
        }
    }
}

void gfx_text(int x, int y, uint32_t color, const char *text)
{
    for (; *text; text++, x += GFX_CHAR_WIDTH)
        glyph(x, y, color, (unsigned char)*text);
}

void gfx_textf(int x, int y, uint32_t color, const char *fmt, ...)
{
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    gfx_text(x, y, color, buf);
}

static uint32_t blend(uint32_t dst, uint32_t src)
{
    uint32_t a = src >> 24;
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        uint32_t s = (src >> shift) & 0xFF, d = (dst >> shift) & 0xFF;
        out |= ((s * a + d * (255 - a)) / 255) << shift;
    }
    return out;
}

void gfx_image(int x, int y, int dst_w, int dst_h, const uint32_t *pixels, uint32_t w, uint32_t h)
{
    for (int dy = 0; dy < dst_h; dy++) {
        int py = y + dy;
        if (py < 0 || py >= GFX_HEIGHT)
            continue;
        const uint32_t *src_row = pixels + (uint32_t)dy * h / (uint32_t)dst_h * w;
        for (int dx = 0; dx < dst_w; dx++) {
            int px = x + dx;
            if (px >= 0 && px < GFX_WIDTH)
                back[py * GFX_WIDTH + px] = blend(back[py * GFX_WIDTH + px], src_row[(uint32_t)dx * w / (uint32_t)dst_w]);
        }
    }
}

void gfx_present(void)
{
    memcpy(XVideoGetFB(), back, sizeof(back));
}
