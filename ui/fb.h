#ifndef ATOM_FB_H
#define ATOM_FB_H

#include "../kernel/types.h"

typedef enum {
    FONT_UI = 0,
    FONT_BOLD = 1,
    FONT_MONO = 2
} font_id_t;

void fb_init(uint64_t fb_addr, uint32_t w, uint32_t h, uint32_t pitch,
             uint64_t wp_rgb_addr, uint64_t wp_rgb_size);
int  fb_width(void);
int  fb_height(void);

void fb_clear(uint32_t color);
void fb_draw_wallpaper(void);
void fb_present(void);

void fb_put_pixel(int x, int y, uint32_t color);
void fb_blend_pixel(int x, int y, uint32_t color, uint8_t alpha);
void fb_fill_rect(int x, int y, int w, int h, uint32_t color);
void fb_fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha);
void fb_fill_round_rect(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha);
void fb_stroke_round_rect(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha);
void fb_stroke_round_rect_grad(int x, int y, int w, int h, int r, uint32_t c_top, uint32_t c_bot, uint8_t alpha);
void fb_draw_shadow(int x, int y, int w, int h, int r, int spread, uint8_t max_alpha);
void fb_fill_glass(int x, int y, int w, int h, int r, uint32_t tint, uint8_t alpha, bool grad_border);

void fb_fill_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha);
void fb_stroke_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha);
void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color, uint8_t alpha);

int  fb_text_width(const char* text, font_id_t fid);
int  fb_font_height(font_id_t fid);
void fb_draw_text(int x, int y, const char* text, uint32_t color, font_id_t fid);
void fb_draw_text_center(int cx, int y, const char* text, uint32_t color, font_id_t fid);

/* Helper color constructor */
static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

#endif
