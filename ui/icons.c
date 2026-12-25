#include "icons.h"

void icon_draw_start(int cx, int cy, int s, uint32_t accent) {
    int h = s / 2 - 1;
    int g = 2;
    fb_fill_round_rect(cx - h - 1, cy - h - 1, h, h, 2, accent, 255);
    fb_fill_round_rect(cx + g,     cy - h - 1, h, h, 2, rgb(125, 225, 255), 255);
    fb_fill_round_rect(cx - h - 1, cy + g,     h, h, 2, rgb(32, 145, 220), 255);
    fb_fill_round_rect(cx + g,     cy + g,     h, h, 2, rgb(56, 189, 248), 255);
}

void icon_draw_search(int cx, int cy, int s, uint32_t col) {
    int r = s / 3;
    fb_stroke_circle(cx - 2, cy - 2, r, col, 235);
    fb_stroke_circle(cx - 2, cy - 2, r - 1, col, 180);
    for (int i = 0; i < 6; i++) {
        fb_blend_pixel(cx + r - 3 + i, cy + r - 3 + i, col, 240);
        fb_blend_pixel(cx + r - 2 + i, cy + r - 3 + i, col, 180);
    }
}

void icon_draw_folder(int x, int y, int w, int h, uint32_t col) {
    // Tab
    fb_fill_round_rect(x, y, w * 42 / 100, h * 26 / 100, 3, col, 235);
    // Body back darker tint
    fb_fill_round_rect(x, y + h * 14 / 100, w, h * 86 / 100, 5, col, 210);
    // Inner paper peek
    fb_fill_rect_alpha(x + 4, y + h * 24 / 100, w - 8, 3, rgb(245, 250, 255), 140);
    // Front sheen
    fb_fill_round_rect(x, y + h * 30 / 100, w, h * 70 / 100, 5, col, 255);
    fb_fill_round_rect(x + 1, y + h * 31 / 100, w - 2, 4, 2, rgb(255, 255, 255), 55);
}

void icon_draw_browser(int cx, int cy, int s) {
    int r = s / 2;
    fb_fill_circle(cx, cy, r, rgb(14, 165, 233), 255);
    fb_fill_circle(cx + 2, cy + 2, r * 3 / 4, rgb(37, 99, 235), 220);
    fb_fill_circle(cx - 2, cy - 3, r * 2 / 3, rgb(45, 212, 191), 170);
    fb_fill_circle(cx, cy, r / 3, rgb(10, 22, 48), 230);
    fb_stroke_circle(cx, cy, r, rgb(186, 230, 253), 120);
}

void icon_draw_mail(int cx, int cy, int s) {
    int w = s, h = s * 74 / 100;
    int x = cx - w / 2, y = cy - h / 2;
    fb_fill_round_rect(x, y, w, h, 4, rgb(37, 99, 235), 255);
    fb_fill_round_rect(x, y, w, h / 2, 4, rgb(56, 189, 248), 160);
    fb_draw_line(x + 2, y + 3, cx, cy + 1, rgb(240, 249, 255), 230);
    fb_draw_line(x + w - 3, y + 3, cx, cy + 1, rgb(240, 249, 255), 230);
}

void icon_draw_terminal(int cx, int cy, int s) {
    int w = s, h = s * 84 / 100;
    int x = cx - w / 2, y = cy - h / 2;
    fb_fill_round_rect(x, y, w, h, 5, rgb(18, 24, 34), 255);
    fb_stroke_round_rect(x, y, w, h, 5, rgb(100, 116, 139), 180);
    // >_
    fb_draw_line(x + 6, y + 6, x + 11, y + 10, rgb(56, 189, 248), 255);
    fb_draw_line(x + 6, y + 14, x + 11, y + 10, rgb(56, 189, 248), 255);
    fb_fill_rect(x + 13, y + 14, 6, 2, rgb(226, 232, 240));
}

void icon_draw_settings(int cx, int cy, int s) {
    int r = s * 42 / 100;
    fb_fill_circle(cx, cy, r, rgb(148, 163, 184), 255);
    // Gear teeth
    for (int i = 0; i < 8; i++) {
        static const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        static const int dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
        int tx = cx + dx[i] * (r - 1);
        int ty = cy + dy[i] * (r - 1);
        fb_fill_circle(tx, ty, 3, rgb(148, 163, 184), 255);
    }
    fb_fill_circle(cx, cy, r * 52 / 100, rgb(30, 41, 59), 255);
    fb_stroke_circle(cx, cy, r * 52 / 100, rgb(226, 232, 240), 150);
}

void icon_draw_photos(int cx, int cy, int s) {
    int r = s / 4 + 1;
    fb_fill_circle(cx,     cy - r, r, rgb(249, 115, 22), 230);
    fb_fill_circle(cx + r, cy,     r, rgb(250, 204, 21), 230);
    fb_fill_circle(cx,     cy + r, r, rgb(34, 197, 94),  230);
    fb_fill_circle(cx - r, cy,     r, rgb(59, 130, 246), 230);
    fb_fill_circle(cx - r/2, cy - r/2, r - 1, rgb(236, 72, 153), 210);
    fb_fill_circle(cx, cy, 3, rgb(255, 255, 255), 210);
}

void icon_draw_media(int cx, int cy, int s) {
    int w = s, h = s;
    fb_fill_round_rect(cx - w/2, cy - h/2, w, h, 6, rgb(124, 58, 237), 255);
    fb_fill_round_rect(cx - w/2 + 2, cy - h/2 + 2, w - 4, h/3, 4, rgb(167, 139, 250), 90);
    // Play triangle
    for (int i = 0; i < 9; i++) {
        int dy = i / 2 + 1;
        fb_draw_line(cx - 4 + i, cy - 5 + dy, cx - 4 + i, cy + 5 - dy, rgb(255, 255, 255), 245);
    }
}

void icon_draw_calendar(int cx, int cy, int s) {
    int w = s, h = s;
    int x = cx - w/2, y = cy - h/2;
    fb_fill_round_rect(x, y, w, h, 5, rgb(241, 245, 249), 255);
    fb_fill_round_rect(x, y, w, h * 34 / 100, 5, rgb(239, 68, 68), 255);
    fb_draw_text_center(cx, y + h * 38 / 100, "25", rgb(15, 23, 42), FONT_UI);
}

void icon_draw_store(int cx, int cy, int s) {
    int w = s, h = s * 84 / 100;
    int x = cx - w/2, y = cy - h/2 + 2;
    fb_fill_round_rect(x, y, w, h, 5, rgb(249, 115, 22), 255);
    fb_stroke_circle(cx, y, 5, rgb(254, 215, 170), 230);
    fb_fill_circle(cx, cy + 3, 4, rgb(255, 237, 213), 220);
}

void icon_draw_music(int cx, int cy, int s) {
    int r = s / 2;
    fb_fill_round_rect(cx - r, cy - r, s, s, 6, rgb(236, 72, 153), 255);
    fb_fill_circle(cx - 3, cy + 5, 3, rgb(255, 255, 255), 245);
    fb_fill_circle(cx + 5, cy + 3, 3, rgb(255, 255, 255), 245);
    fb_fill_rect(cx - 1, cy - 6, 2, 11, rgb(255, 255, 255));
    fb_fill_rect(cx + 7, cy - 8, 2, 11, rgb(255, 255, 255));
    fb_draw_line(cx - 1, cy - 6, cx + 8, cy - 8, rgb(255, 255, 255), 250);
    fb_draw_line(cx - 1, cy - 5, cx + 8, cy - 7, rgb(255, 255, 255), 250);
}

void icon_draw_notes(int cx, int cy, int s) {
    int w = s * 86 / 100, h = s;
    int x = cx - w/2, y = cy - h/2;
    fb_fill_round_rect(x, y, w, h, 4, rgb(253, 224, 71), 255);
    fb_fill_round_rect(x, y, w, 6, 3, rgb(234, 179, 8), 255);
    fb_fill_rect_alpha(x + 4, y + 10, w - 8, 2, rgb(120, 90, 20), 170);
    fb_fill_rect_alpha(x + 4, y + 15, w - 10, 2, rgb(120, 90, 20), 150);
    fb_fill_rect_alpha(x + 4, y + 20, w - 8, 2, rgb(120, 90, 20), 130);
}

void icon_draw_security(int cx, int cy, int s) {
    int r = s / 2;
    fb_fill_round_rect(cx - r + 2, cy - r + 1, s - 4, s - 4, 6, rgb(16, 185, 129), 255);
    fb_fill_round_rect(cx - r + 5, cy - r + 4, s - 10, s - 10, 4, rgb(52, 211, 153), 180);
    fb_fill_circle(cx, cy, 4, rgb(240, 253, 244), 240);
}

void icon_draw_calc(int cx, int cy, int s) {
    int w = s * 86 / 100, h = s;
    int x = cx - w/2, y = cy - h/2;
    fb_fill_round_rect(x, y, w, h, 5, rgb(30, 41, 59), 255);
    fb_stroke_round_rect(x, y, w, h, 5, rgb(148, 163, 184), 170);
    fb_fill_round_rect(x + 3, y + 3, w - 6, 7, 2, rgb(56, 189, 248), 210);
    for (int ry = 0; ry < 2; ry++) {
        for (int rx = 0; rx < 3; rx++) {
            uint32_t c = (rx == 2) ? rgb(249, 115, 22) : rgb(148, 163, 184);
            fb_fill_rect(x + 4 + rx * 6, y + 13 + ry * 5, 4, 3, c);
        }
    }
}

void icon_draw_wifi(int cx, int cy, uint32_t col) {
    fb_fill_circle(cx, cy + 4, 1, col, 245);
    fb_stroke_circle(cx, cy + 4, 4, col, 180);
    fb_stroke_circle(cx, cy + 4, 7, col, 120);
}

void icon_draw_volume(int cx, int cy, uint32_t col) {
    fb_fill_rect(cx - 5, cy - 2, 3, 5, col);
    fb_draw_line(cx - 2, cy - 2, cx + 1, cy - 5, col, 240);
    fb_draw_line(cx - 2, cy + 2, cx + 1, cy + 5, col, 240);
    fb_fill_rect(cx + 1, cy - 5, 1, 11, col);
    fb_draw_line(cx + 4, cy - 2, cx + 4, cy + 2, col, 190);
}

void icon_draw_battery(int cx, int cy, uint32_t col) {
    fb_stroke_round_rect(cx - 8, cy - 4, 15, 9, 2, col, 220);
    fb_fill_rect(cx + 7, cy - 2, 2, 5, col);
    fb_fill_rect(cx - 6, cy - 2, 10, 5, rgb(52, 211, 153));
}

void icon_draw_atom_mark(int cx, int cy, int r) {
    // Glowing orbital rings emblem for boot splash & lock screen
    for (int d = -1; d <= 1; d++) {
        fb_stroke_circle(cx + d, cy, r, rgb(56, 189, 248), (uint8_t)(d == 0 ? 220 : 80));
        fb_stroke_circle(cx, cy + d, r / 2 + 4, rgb(249, 115, 22), (uint8_t)(d == 0 ? 190 : 70));
    }
    fb_fill_circle(cx, cy, r / 5, rgb(14, 165, 233), 255);
    fb_fill_circle(cx, cy, r / 8, rgb(224, 242, 254), 255);
    // Electron nodes
    fb_fill_circle(cx - r + 2, cy + 2, 6, rgb(15, 23, 42), 255);
    fb_stroke_circle(cx - r + 2, cy + 2, 6, rgb(56, 189, 248), 240);
    fb_fill_circle(cx - r + 2, cy + 2, 2, rgb(186, 230, 253), 255);

    fb_fill_circle(cx + r - 4, cy - 6, 5, rgb(15, 23, 42), 255);
    fb_stroke_circle(cx + r - 4, cy - 6, 5, rgb(249, 115, 22), 240);
    fb_fill_circle(cx + r - 4, cy - 6, 2, rgb(254, 215, 170), 255);
}

void icon_draw_cursor(int x, int y) {
    static const uint8_t cur[16][11] = {
        {2,0,0,0,0,0,0,0,0,0,0},
        {2,2,0,0,0,0,0,0,0,0,0},
        {2,1,2,0,0,0,0,0,0,0,0},
        {2,1,1,2,0,0,0,0,0,0,0},
        {2,1,1,1,2,0,0,0,0,0,0},
        {2,1,1,1,1,2,0,0,0,0,0},
        {2,1,1,1,1,1,2,0,0,0,0},
        {2,1,1,1,1,1,1,2,0,0,0},
        {2,1,1,1,1,1,1,1,2,0,0},
        {2,1,1,1,1,1,2,2,2,2,0},
        {2,1,1,2,1,1,2,0,0,0,0},
        {2,1,2,0,2,1,1,2,0,0,0},
        {2,2,0,0,2,1,1,2,0,0,0},
        {0,0,0,0,0,2,1,1,2,0,0},
        {0,0,0,0,0,2,2,2,0,0,0},
        {0,0,0,0,0,0,0,0,0,0,0}
    };
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 11; c++) {
            uint8_t v = cur[r][c];
            if (v == 2) fb_blend_pixel(x + c, y + r, rgb(12, 18, 28), 240);
            else if (v == 1) fb_blend_pixel(x + c, y + r, rgb(248, 250, 252), 255);
        }
    }
}
