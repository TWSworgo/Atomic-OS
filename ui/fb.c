#include "fb.h"
#include "font_data.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"
#include "../kernel/serial.h"

static uint32_t* g_hw_fb = NULL;
static uint32_t* g_back  = NULL;
static uint32_t* g_wp    = NULL;
static int g_w = 1280, g_h = 720, g_pitch_px = 1280;

static inline uint32_t lerp_color(uint32_t c1, uint32_t c2, int t, int max_t) {
    if (max_t <= 0) return c1;
    if (t <= 0) return c1;
    if (t >= max_t) return c2;
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r2 = (c2 >> 16) & 0xFF, g2 = (c2 >> 8) & 0xFF, b2 = c2 & 0xFF;
    int r = r1 + ((r2 - r1) * t) / max_t;
    int g = g1 + ((g2 - g1) * t) / max_t;
    int b = b1 + ((b2 - b1) * t) / max_t;
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t blend_argb(uint32_t dst, uint32_t src, uint8_t alpha) {
    if (alpha == 0) return dst;
    if (alpha == 255) return src | 0xFF000000U;
    uint32_t a = alpha;
    uint32_t inv = 255 - a;
    uint32_t r = (((src >> 16) & 0xFF) * a + ((dst >> 16) & 0xFF) * inv) >> 8;
    uint32_t g = (((src >> 8)  & 0xFF) * a + ((dst >> 8)  & 0xFF) * inv) >> 8;
    uint32_t b = ((src & 0xFF) * a + (dst & 0xFF) * inv) >> 8;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void build_procedural_wallpaper(void) {
    for (int y = 0; y < g_h; y++) {
        uint32_t c;
        if (y < g_h * 6 / 10) {
            c = lerp_color(rgb(3, 6, 18), rgb(14, 24, 52), y, g_h * 6 / 10);
        } else {
            c = lerp_color(rgb(40, 22, 16), rgb(4, 8, 16), y - g_h * 6 / 10, g_h * 4 / 10);
        }
        for (int x = 0; x < g_w; x++) {
            g_wp[y * g_w + x] = c;
        }
    }
    // Subtle stars
    uint32_t seed = 0xA70C1234U;
    for (int i = 0; i < 220; i++) {
        seed = seed * 1664525U + 1013904223U;
        int sx = (int)(seed % (uint32_t)g_w);
        seed = seed * 1664525U + 1013904223U;
        int sy = (int)(seed % (uint32_t)(g_h / 2));
        uint8_t br = (uint8_t)(120 + (seed & 127));
        g_wp[sy * g_w + sx] = rgb(br, br, (uint8_t)((br + 20) > 255 ? 255 : br + 20));
    }
}

void fb_init(uint64_t fb_addr, uint32_t w, uint32_t h, uint32_t pitch,
             uint64_t wp_rgb_addr, uint64_t wp_rgb_size) {
    g_hw_fb = (uint32_t*)fb_addr;
    g_w = (int)w;
    g_h = (int)h;
    g_pitch_px = (int)(pitch / 4);

    size_t pixels = (size_t)g_w * (size_t)g_h;
    g_back = (uint32_t*)akmalloc(pixels * sizeof(uint32_t));
    g_wp   = (uint32_t*)akmalloc(pixels * sizeof(uint32_t));

    if (wp_rgb_addr != 0 && wp_rgb_size >= (uint64_t)g_w * (uint64_t)g_h * 3ULL) {
        const uint8_t* src = (const uint8_t*)wp_rgb_addr;
        for (size_t i = 0; i < pixels; i++) {
            uint8_t r = src[i * 3 + 0];
            uint8_t g = src[i * 3 + 1];
            uint8_t b = src[i * 3 + 2];
            g_wp[i] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
        serial_log("GFX", "Loaded cosmic wallpaper module (1280x720 RGB24)");
    } else {
        build_procedural_wallpaper();
        serial_log("GFX", "Using procedural cosmic fallback wallpaper");
    }
    ak_memcpy(g_back, g_wp, pixels * sizeof(uint32_t));
}

int fb_width(void)  { return g_w; }
int fb_height(void) { return g_h; }

void fb_clear(uint32_t color) {
    size_t n = (size_t)g_w * (size_t)g_h;
    uint32_t c = color | 0xFF000000U;
    for (size_t i = 0; i < n; i++) g_back[i] = c;
}

void fb_draw_wallpaper(void) {
    ak_memcpy(g_back, g_wp, (size_t)g_w * (size_t)g_h * sizeof(uint32_t));
}

void fb_present(void) {
    if (!g_hw_fb || !g_back) return;
    if (g_pitch_px == g_w) {
        ak_memcpy(g_hw_fb, g_back, (size_t)g_w * (size_t)g_h * sizeof(uint32_t));
    } else {
        for (int y = 0; y < g_h; y++) {
            ak_memcpy(g_hw_fb + y * g_pitch_px, g_back + y * g_w, (size_t)g_w * sizeof(uint32_t));
        }
    }
}

void fb_put_pixel(int x, int y, uint32_t color) {
    if ((unsigned)x >= (unsigned)g_w || (unsigned)y >= (unsigned)g_h) return;
    g_back[y * g_w + x] = color | 0xFF000000U;
}

void fb_blend_pixel(int x, int y, uint32_t color, uint8_t alpha) {
    if ((unsigned)x >= (unsigned)g_w || (unsigned)y >= (unsigned)g_h) return;
    uint32_t* p = &g_back[y * g_w + x];
    *p = blend_argb(*p, color, alpha);
}

void fb_fill_rect(int x, int y, int w, int h, uint32_t color) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g_w ? g_w : x + w;
    int y1 = y + h > g_h ? g_h : y + h;
    uint32_t c = color | 0xFF000000U;
    for (int py = y0; py < y1; py++) {
        uint32_t* row = g_back + py * g_w;
        for (int px = x0; px < x1; px++) row[px] = c;
    }
}

void fb_fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g_w ? g_w : x + w;
    int y1 = y + h > g_h ? g_h : y + h;
    for (int py = y0; py < y1; py++) {
        uint32_t* row = g_back + py * g_w;
        for (int px = x0; px < x1; px++) row[px] = blend_argb(row[px], color, alpha);
    }
}

/* Fast integer signed-distance coverage helper for rounded rectangles */
static inline int corner_dist_sq(int px, int py, int cx, int cy) {
    int dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy;
}

void fb_fill_round_rect(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    int r2 = r * r;
    int rm1 = (r > 1) ? (r - 1) * (r - 1) : 0;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g_w ? g_w : x + w;
    int y1 = y + h > g_h ? g_h : y + h;

    for (int py = y0; py < y1; py++) {
        int ry = py - y;
        bool in_mid_y = (ry >= r && ry < h - r);
        uint32_t* row = g_back + py * g_w;
        if (in_mid_y) {
            if (alpha == 255) {
                uint32_t c = color | 0xFF000000U;
                for (int px = x0; px < x1; px++) row[px] = c;
            } else {
                for (int px = x0; px < x1; px++) row[px] = blend_argb(row[px], color, alpha);
            }
            continue;
        }
        int cy = (ry < r) ? (y + r) : (y + h - r - 1);
        for (int px = x0; px < x1; px++) {
            int rx = px - x;
            if (rx >= r && rx < w - r) {
                row[px] = (alpha == 255) ? (color | 0xFF000000U) : blend_argb(row[px], color, alpha);
            } else {
                int cx = (rx < r) ? (x + r) : (x + w - r - 1);
                int d2 = corner_dist_sq(px, py, cx, cy);
                if (d2 <= rm1) {
                    row[px] = (alpha == 255) ? (color | 0xFF000000U) : blend_argb(row[px], color, alpha);
                } else if (d2 <= r2) {
                    uint8_t a = (uint8_t)((alpha * (r2 - d2)) / (r2 - rm1 + 1));
                    row[px] = blend_argb(row[px], color, a);
                }
            }
        }
    }
}

void fb_stroke_round_rect_grad(int x, int y, int w, int h, int r, uint32_t c_top, uint32_t c_bot, uint8_t alpha) {
    if (w <= 2 || h <= 2) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    int ro2 = r * r;
    int ri = (r > 1) ? (r - 1) : 0;
    int ri2 = ri * ri;

    for (int ry = 0; ry < h; ry++) {
        int py = y + ry;
        if ((unsigned)py >= (unsigned)g_h) continue;
        uint32_t col = lerp_color(c_top, c_bot, ry, h);
        for (int rx = 0; rx < w; rx++) {
            int px = x + rx;
            if ((unsigned)px >= (unsigned)g_w) continue;
            bool in_cx = (rx < r || rx >= w - r);
            bool in_cy = (ry < r || ry >= h - r);
            if (!in_cx && !in_cy) {
                continue;
            } else if (!in_cx) {
                if (ry == 0 || ry == h - 1) fb_blend_pixel(px, py, col, alpha);
            } else if (!in_cy) {
                if (rx == 0 || rx == w - 1) fb_blend_pixel(px, py, col, alpha);
            } else {
                int cx = (rx < r) ? r : (w - r - 1);
                int cy = (ry < r) ? r : (h - r - 1);
                int d2 = corner_dist_sq(rx, ry, cx, cy);
                if (d2 >= ri2 && d2 <= ro2) {
                    fb_blend_pixel(px, py, col, alpha);
                }
            }
        }
    }
}

void fb_stroke_round_rect(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha) {
    fb_stroke_round_rect_grad(x, y, w, h, r, color, color, alpha);
}

void fb_draw_shadow(int x, int y, int w, int h, int r, int spread, uint8_t max_alpha) {
    for (int s = spread; s >= 1; s -= 2) {
        uint8_t a = (uint8_t)((max_alpha * (spread - s + 1)) / (spread * 2));
        fb_fill_round_rect(x - s, y - s + 3, w + s * 2, h + s * 2, r + s, 0xFF000000U, a);
    }
}

void fb_fill_glass(int x, int y, int w, int h, int r, uint32_t tint, uint8_t alpha, bool grad_border) {
    fb_draw_shadow(x, y, w, h, r, 10, 90);
    fb_fill_round_rect(x, y, w, h, r, tint, alpha);
    // Subtle top sheen
    fb_fill_round_rect(x + 1, y + 1, w - 2, 26, r, rgb(180, 220, 255), 14);
    if (grad_border) {
        fb_stroke_round_rect_grad(x, y, w, h, r, rgb(65, 195, 255), rgb(245, 130, 55), 175);
    } else {
        fb_stroke_round_rect(x, y, w, h, r, rgb(110, 175, 220), 95);
    }
}

void fb_fill_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= (unsigned)g_h) continue;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= (unsigned)g_w) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 <= r2) {
                uint8_t a = alpha;
                if (r > 2 && d2 > (r - 1) * (r - 1)) {
                    a = (uint8_t)((alpha * (r2 - d2)) / (2 * r));
                }
                fb_blend_pixel(px, py, color, a);
            }
        }
    }
}

void fb_stroke_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha) {
    int r_out = r * r;
    int r_in  = (r > 1) ? (r - 1) * (r - 1) : 0;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= (unsigned)g_h) continue;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= (unsigned)g_w) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 >= r_in && d2 <= r_out) fb_blend_pixel(px, py, color, alpha);
        }
    }
}

void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color, uint8_t alpha) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        fb_blend_pixel(x0, y0, color, alpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

/* ---------------- Anti-aliased Font Rendering ---------------- */
typedef struct {
    int height;
    const uint8_t*  adv;
    const uint32_t* off;
    const uint8_t*  w;
    const uint8_t*  h;
    const int8_t*   yoff;
    const uint8_t*  pixels;
} font_atlas_t;

static font_atlas_t get_atlas(font_id_t fid) {
    if (fid == FONT_BOLD) {
        return (font_atlas_t){ FONT_BOLD_HEIGHT, FONT_BOLD_ADV, FONT_BOLD_OFF,
                               FONT_BOLD_W, FONT_BOLD_H, FONT_BOLD_YOFF, FONT_BOLD_PIXELS };
    }
    if (fid == FONT_MONO) {
        return (font_atlas_t){ FONT_MONO_HEIGHT, FONT_MONO_ADV, FONT_MONO_OFF,
                               FONT_MONO_W, FONT_MONO_H, FONT_MONO_YOFF, FONT_MONO_PIXELS };
    }
    return (font_atlas_t){ FONT_UI_HEIGHT, FONT_UI_ADV, FONT_UI_OFF,
                           FONT_UI_W, FONT_UI_H, FONT_UI_YOFF, FONT_UI_PIXELS };
}

int fb_font_height(font_id_t fid) {
    return get_atlas(fid).height;
}

int fb_text_width(const char* text, font_id_t fid) {
    if (!text) return 0;
    font_atlas_t f = get_atlas(fid);
    int w = 0;
    while (*text) {
        unsigned char c = (unsigned char)*text++;
        if (c >= 32 && c <= 126) w += f.adv[c - 32];
        else w += f.adv[0];
    }
    return w;
}

void fb_draw_text(int x, int y, const char* text, uint32_t color, font_id_t fid) {
    if (!text) return;
    font_atlas_t f = get_atlas(fid);
    int cx = x;
    while (*text) {
        unsigned char c = (unsigned char)*text++;
        if (c < 32 || c > 126) { cx += f.adv[0]; continue; }
        int idx = c - 32;
        int gw = f.w[idx];
        int gh = f.h[idx];
        int gy0 = y + f.yoff[idx];
        const uint8_t* gp = f.pixels + f.off[idx];
        for (int gy = 0; gy < gh; gy++) {
            int py = gy0 + gy;
            if ((unsigned)py >= (unsigned)g_h) continue;
            for (int gx = 0; gx < gw; gx++) {
                uint8_t a = gp[gy * gw + gx];
                if (a > 12) fb_blend_pixel(cx + gx, py, color, a);
            }
        }
        cx += f.adv[idx];
    }
}

void fb_draw_text_center(int cx, int y, const char* text, uint32_t color, font_id_t fid) {
    int tw = fb_text_width(text, fid);
    fb_draw_text(cx - tw / 2, y, text, color, fid);
}
