#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#define GFX_WIDTH 640
#define GFX_HEIGHT 480
#define GFX_CHAR_WIDTH 8
#define GFX_LINE_HEIGHT 18

/* Draws into a back buffer; gfx_present copies it to the screen. */
void gfx_init(void);
void gfx_clear(uint32_t color);
void gfx_rect(int x, int y, int w, int h, uint32_t color);
void gfx_text(int x, int y, uint32_t color, const char *text);
void gfx_textf(int x, int y, uint32_t color, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
/* Blends an ARGB image, scaled to dst_w x dst_h by nearest neighbor. */
void gfx_image(int x, int y, int dst_w, int dst_h, const uint32_t *pixels, uint32_t w, uint32_t h);
void gfx_present(void);

#endif
