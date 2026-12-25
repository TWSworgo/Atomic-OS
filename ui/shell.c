#include "shell.h"
#include "fb.h"
#include "icons.h"
#include "../kernel/drivers.h"
#include "../kernel/io.h"
#include "../kernel/memory.h"
#include "../kernel/vfs.h"
#include "../kernel/sched.h"
#include "../kernel/gdt_idt.h"
#include "../kernel/string.h"
#include "../kernel/serial.h"

/* ---------------- Window IDs ---------------- */
typedef enum {
    WIN_EXPLORER = 0,
    WIN_TERMINAL,
    WIN_SETTINGS,
    WIN_CALC,
    WIN_NOTES,
    WIN_SECURITY,
    WIN_BROWSER,
    WIN_COUNT
} win_id_t;

typedef struct {
    bool open;
    int  x, y, w, h;
    const char* title;
} window_t;

static window_t g_win[WIN_COUNT];
static int g_zorder[WIN_COUNT];
static int g_focused = -1;
static int g_drag_win = -1;
static int g_drag_ox = 0, g_drag_oy = 0;

/* Shell state */
static bool g_start_open = false;
static bool g_locked = false;
static int  g_start_cat = 0;
static char g_search_buf[32] = "";
static bool g_search_focus = false;

static int  g_accent_idx = 0;
static uint32_t g_accents[3] = { 0xFF38BDF8, 0xFFF97316, 0xFFA78BFA };
static const char* g_accent_names[3] = { "Cosmic Cyan", "Solar Amber", "Aurora Violet" };

/* Explorer state */
static int g_exp_dir = 0;
static int g_exp_nav_sel = 7; /* Atomic Drive */

/* Notes state */
static int g_note_node = -1;
static char g_note_title[64] = "Welcome.txt";
static char g_note_buf[VFS_CONTENT_MAX] = "";

/* Terminal state */
#define TERM_LINES 22
#define TERM_COLS  72
static char g_term_lines[TERM_LINES][TERM_COLS];
static int  g_term_count = 0;
static char g_term_input[TERM_COLS] = "";
static int  g_term_cwd = 0;

/* Calculator state */
static char    g_calc_disp[24] = "0";
static int64_t g_calc_acc = 0;
static char    g_calc_op  = 0;
static bool    g_calc_new = true;

/* Dock geometry */
static int g_dock_x = 0, g_dock_y = 0, g_dock_w = 0, g_dock_h = 54;

/* ---------------- Helpers ---------------- */
static inline bool pt_in(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void win_bring_front(int id) {
    int pos = -1;
    for (int i = 0; i < WIN_COUNT; i++) if (g_zorder[i] == id) pos = i;
    if (pos >= 0) {
        for (int i = pos; i < WIN_COUNT - 1; i++) g_zorder[i] = g_zorder[i + 1];
        g_zorder[WIN_COUNT - 1] = id;
    }
    g_focused = id;
}

static void win_open(int id) {
    g_win[id].open = true;
    win_bring_front(id);
    g_start_open = false;
    g_search_focus = false;
}

/* ---------------- Terminal ---------------- */
static void term_print(const char* s) {
    if (g_term_count < TERM_LINES) {
        ak_strncpy(g_term_lines[g_term_count++], s, TERM_COLS - 1);
    } else {
        for (int i = 0; i < TERM_LINES - 1; i++) {
            ak_memcpy(g_term_lines[i], g_term_lines[i + 1], TERM_COLS);
        }
        ak_strncpy(g_term_lines[TERM_LINES - 1], s, TERM_COLS - 1);
    }
}

static void term_exec(const char* cmdline) {
    char echo[TERM_COLS];
    char cwd_path[64];
    vfs_get_path(g_term_cwd, cwd_path, sizeof(cwd_path));
    ak_snprintf(echo, sizeof(echo), "atom:%s$ %s", cwd_path, cmdline);
    term_print(echo);

    while (*cmdline == ' ') cmdline++;
    if (!*cmdline) return;

    char cmd[24], arg[48];
    int i = 0;
    while (cmdline[i] && cmdline[i] != ' ' && i < 23) { cmd[i] = cmdline[i]; i++; }
    cmd[i] = '\0';
    while (cmdline[i] == ' ') i++;
    ak_strncpy(arg, cmdline + i, sizeof(arg) - 1);

    char out[TERM_COLS];
    if (ak_strcmp(cmd, "help") == 0) {
        term_print("Commands: help uname neofetch ls cd pwd cat mkdir touch rm");
        term_print("          echo clear ps mem uptime date syscall reboot shutdown");
    } else if (ak_strcmp(cmd, "uname") == 0) {
        term_print("Atomic OS 1.0 Aurora | Atom Kernel 0.9.4-x86_64 (freestanding)");
    } else if (ak_strcmp(cmd, "neofetch") == 0) {
        char cpu[49]; cpu_get_brand(cpu);
        term_print("    .--.      Atomic User@atomic-pc");
        term_print("   / () \\     OS: Atomic OS 1.0 Aurora");
        term_print("  |  <>  |    Kernel: Atom Kernel 0.9.4-x86_64");
        ak_snprintf(out, sizeof(out), "   \\____/     RAM: %lu MB / %lu MB",
                    mem_used_kb() / 1024, mem_total_kb() / 1024);
        term_print(out);
        term_print("              Display: 1280x720x32 Cosmic Glass");
    } else if (ak_strcmp(cmd, "pwd") == 0) {
        term_print(cwd_path);
    } else if (ak_strcmp(cmd, "clear") == 0) {
        g_term_count = 0;
    } else if (ak_strcmp(cmd, "echo") == 0) {
        term_print(arg);
    } else if (ak_strcmp(cmd, "ls") == 0) {
        int list[32];
        int n = vfs_list_children(g_term_cwd, list, 32);
        if (n == 0) term_print("(empty directory)");
        for (int k = 0; k < n; k++) {
            vfs_node_t* vn = vfs_node(list[k]);
            if (vn->is_dir) ak_snprintf(out, sizeof(out), "[DIR]  %s/", vn->name);
            else            ak_snprintf(out, sizeof(out), "[FILE] %s (%u B)", vn->name, vn->size);
            term_print(out);
        }
    } else if (ak_strcmp(cmd, "cd") == 0) {
        if (!*arg || ak_strcmp(arg, "/") == 0) { g_term_cwd = 0; return; }
        int target = (arg[0] == '/') ? vfs_resolve(arg) :
                     (ak_strcmp(arg, "..") == 0 ? vfs_node(g_term_cwd)->parent : vfs_find(g_term_cwd, arg));
        if (target >= 0 && vfs_node(target)->is_dir) g_term_cwd = target;
        else term_print("cd: directory not found");
    } else if (ak_strcmp(cmd, "mkdir") == 0) {
        if (!*arg) term_print("usage: mkdir <name>");
        else { vfs_mkdir(g_term_cwd, arg, g_accents[g_accent_idx]); term_print("directory created."); }
    } else if (ak_strcmp(cmd, "touch") == 0) {
        if (!*arg) term_print("usage: touch <file>");
        else { vfs_create_file(g_term_cwd, arg, ""); term_print("file created."); }
    } else if (ak_strcmp(cmd, "rm") == 0) {
        int target = vfs_find(g_term_cwd, arg);
        if (target > 0) { vfs_remove(target); term_print("removed."); }
        else term_print("rm: not found");
    } else if (ak_strcmp(cmd, "cat") == 0) {
        int target = vfs_find(g_term_cwd, arg);
        if (target > 0 && !vfs_node(target)->is_dir) {
            const char* p = vfs_node(target)->content;
            while (*p) {
                int j = 0;
                while (*p && *p != '\n' && j < TERM_COLS - 1) out[j++] = *p++;
                out[j] = '\0';
                term_print(out);
                if (*p == '\n') p++;
            }
        } else term_print("cat: file not found");
    } else if (ak_strcmp(cmd, "ps") == 0) {
        term_print("PID  NAME               STATE    MEM(KB) CPU");
        for (int k = 0; k < sched_count(); k++) {
            const atom_task_t* t = sched_get(k);
            ak_snprintf(out, sizeof(out), "%u    %s   %s  %u    %u%%",
                        t->pid, t->name, t->state, t->mem_kb, t->cpu_pct);
            term_print(out);
        }
    } else if (ak_strcmp(cmd, "mem") == 0) {
        ak_snprintf(out, sizeof(out), "Total: %lu KB | Used: %lu KB | Free: %lu KB",
                    mem_total_kb(), mem_used_kb(), mem_free_kb());
        term_print(out);
    } else if (ak_strcmp(cmd, "uptime") == 0) {
        uint64_t sec = atom_syscall(1, 0, 0, 0) / 1000ULL;
        ak_snprintf(out, sizeof(out), "Uptime: %lu seconds (via int 0x80 syscall)", sec);
        term_print(out);
    } else if (ak_strcmp(cmd, "date") == 0) {
        rtc_time_t t; rtc_read(&t);
        ak_snprintf(out, sizeof(out), "%04d-%02d-%02d %02d:%02d:%02d UTC",
                    t.year, t.month, t.day, t.hour, t.min, t.sec);
        term_print(out);
    } else if (ak_strcmp(cmd, "syscall") == 0) {
        uint64_t up = atom_syscall(1, 0, 0, 0);
        uint64_t tot = atom_syscall(2, 0, 0, 0);
        ak_snprintf(out, sizeof(out), "int 0x80 -> uptime=%lums, mem_total=%luKB", up, tot);
        term_print(out);
    } else if (ak_strcmp(cmd, "reboot") == 0) {
        power_reboot();
    } else if (ak_strcmp(cmd, "shutdown") == 0) {
        power_shutdown();
    } else {
        ak_snprintf(out, sizeof(out), "Unknown command: %s (type 'help')", cmd);
        term_print(out);
    }
}

/* ---------------- Boot Splash ---------------- */
void shell_show_boot_splash(void) {
    int cx = fb_width() / 2;
    int cy = fb_height() / 2 - 20;
    const char* stages[4] = {
        "Initializing Atom Kernel 0.9.4-x86_64...",
        "Mounting AtomVFS & Atomic Drive...",
        "Starting PS/2 Input & CMOS RTC Drivers...",
        "Launching Cosmic Glass Compositor..."
    };

    for (int step = 0; step <= 40; step++) {
        fb_clear(rgb(3, 6, 15));
        // Subtle horizon glow behind emblem
        fb_fill_circle(cx, cy, 110, rgb(12, 42, 72), 45);
        fb_fill_circle(cx + 20, cy + 16, 70, rgb(95, 42, 16), 35);
        icon_draw_atom_mark(cx, cy, 52);

        fb_draw_text_center(cx, cy + 74, "ATOMIC OS", rgb(241, 245, 249), FONT_BOLD);
        fb_draw_text_center(cx, cy + 98, "Powered by Atom Kernel  |  No Linux  |  No Windows",
                            rgb(148, 163, 184), FONT_UI);

        // Progress bar
        int bw = 260, bh = 5;
        int bx = cx - bw / 2, by = cy + 132;
        fb_fill_round_rect(bx, by, bw, bh, 3, rgb(30, 41, 59), 220);
        int fill = (bw * step) / 40;
        if (fill > 0) fb_fill_round_rect(bx, by, fill, bh, 3, rgb(56, 189, 248), 255);

        int st = (step * 3) / 40;
        fb_draw_text_center(cx, by + 14, stages[st], rgb(100, 116, 139), FONT_UI);
        fb_present();
        timer_sleep_ms(30);
    }
}

/* ---------------- Dock Drawing ---------------- */
static void draw_dock(int mx, int my) {
    int W = fb_width(), H = fb_height();
    g_dock_w = 576;
    g_dock_h = 52;
    g_dock_x = (W - g_dock_w) / 2;
    g_dock_y = H - g_dock_h - 10;

    fb_fill_glass(g_dock_x, g_dock_y, g_dock_w, g_dock_h, 16, rgb(10, 16, 26), 210, false);

    uint32_t accent = g_accents[g_accent_idx];
    int ix = g_dock_x + 28;
    int iy = g_dock_y + g_dock_h / 2;
    int step = 42;

    // 9 dock icons matching reference screenshot
    for (int i = 0; i < 9; i++) {
        int bx = ix + i * step;
        if (pt_in(mx, my, bx - 18, g_dock_y + 4, 36, g_dock_h - 8) ||
            (i == 0 && g_start_open)) {
            fb_fill_round_rect(bx - 18, g_dock_y + 6, 36, g_dock_h - 12, 9, rgb(255, 255, 255), 26);
        }
        switch (i) {
            case 0: icon_draw_start(bx, iy, 22, accent); break;
            case 1: icon_draw_search(bx, iy, 20, rgb(203, 213, 225)); break;
            case 2: icon_draw_folder(bx - 12, iy - 10, 24, 20, rgb(251, 191, 36)); break;
            case 3: icon_draw_browser(bx, iy, 24); break;
            case 4: icon_draw_mail(bx, iy, 24); break;
            case 5: icon_draw_terminal(bx, iy, 24); break;
            case 6: icon_draw_settings(bx, iy, 24); break;
            case 7: icon_draw_photos(bx, iy, 24); break;
            case 8: icon_draw_media(bx, iy, 24); break;
        }
        // Active dot indicator
        bool act = (i == 2 && g_win[WIN_EXPLORER].open) ||
                   (i == 3 && g_win[WIN_BROWSER].open) ||
                   (i == 5 && g_win[WIN_TERMINAL].open) ||
                   (i == 6 && g_win[WIN_SETTINGS].open);
        if (act) fb_fill_round_rect(bx - 6, g_dock_y + g_dock_h - 7, 12, 3, 2, accent, 255);
    }

    // Divider
    int div_x = ix + 9 * step - 10;
    fb_fill_rect_alpha(div_x, g_dock_y + 12, 1, g_dock_h - 24, rgb(148, 163, 184), 85);

    // Tray icons
    int tx = div_x + 22;
    fb_draw_text(tx - 6, iy - 8, "^", rgb(203, 213, 225), FONT_UI);
    icon_draw_wifi(tx + 24, iy, rgb(226, 232, 240));
    icon_draw_volume(tx + 50, iy, rgb(226, 232, 240));
    icon_draw_battery(tx + 78, iy, rgb(226, 232, 240));

    // Live RTC Clock & Date
    rtc_time_t t; rtc_read(&t);
    int hr12 = t.hour % 12; if (hr12 == 0) hr12 = 12;
    const char* ampm = (t.hour >= 12) ? "PM" : "AM";
    static const char* mon_names[12] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    const char* mn = (t.month >= 1 && t.month <= 12) ? mon_names[t.month - 1] : "Dec";

    char line1[20], line2[24];
    ak_snprintf(line1, sizeof(line1), "%d:%02d %s", hr12, t.min, ampm);
    ak_snprintf(line2, sizeof(line2), "%d %s %d", t.day, mn, t.year);
    fb_draw_text_center(tx + 132, g_dock_y + 10, line1, rgb(241, 245, 249), FONT_UI);
    fb_draw_text_center(tx + 132, g_dock_y + 27, line2, rgb(148, 163, 184), FONT_UI);
}

/* ---------------- Start Menu ---------------- */
static const char* g_start_cats[] = {
    "Favorites", "All Apps", "File Explorer", "Settings", "Terminal",
    "Web Browser", "Media Player", "Astra Store", "Photos", "Calculator"
};

static const char* g_pinned_names[12] = {
    "Browser", "Mail", "Calendar", "Gallery",
    "Astra Store", "Music", "Videos", "Notes",
    "Terminal", "Settings", "Security", "Calculator"
};

static void draw_start_menu(int mx, int my) {
    int sx = 22, sy = fb_height() - 520, sw = 424, sh = 446;
    fb_fill_glass(sx, sy, sw, sh, 16, rgb(9, 14, 24), 228, true);

    uint32_t accent = g_accents[g_accent_idx];

    // Profile header
    fb_fill_circle(sx + 34, sy + 32, 16, rgb(51, 65, 85), 255);
    fb_fill_circle(sx + 34, sy + 27, 6, rgb(203, 213, 225), 240);
    fb_fill_round_rect(sx + 24, sy + 35, 20, 8, 4, rgb(203, 213, 225), 220);
    fb_draw_text(sx + 60, sy + 16, "Atomic User", rgb(248, 250, 252), FONT_BOLD);
    fb_draw_text(sx + 60, sy + 34, "Welcome back!", rgb(148, 163, 184), FONT_UI);

    // Subtle divider
    fb_fill_rect_alpha(sx + 12, sy + 60, sw - 24, 1, rgb(148, 163, 184), 50);

    // Left sidebar categories
    int lx = sx + 12, ly = sy + 72, lw = 124;
    for (int i = 0; i < 10; i++) {
        int cy = ly + i * 27;
        bool active = (i == g_start_cat);
        bool hover = pt_in(mx, my, lx, cy, lw, 24);
        if (active) fb_fill_round_rect(lx, cy, lw, 24, 6, accent, 55);
        else if (hover) fb_fill_round_rect(lx, cy, lw, 24, 6, rgb(255, 255, 255), 18);
        fb_draw_text(lx + 10, cy + 4, g_start_cats[i], active ? rgb(240, 249, 255) : rgb(203, 213, 225), FONT_UI);
    }

    // Main pane: Pinned Apps 4x3 grid
    int gx = sx + 148, gy = sy + 74;
    fb_draw_text(gx + 6, gy - 2, g_search_buf[0] ? "Search Results" : "Pinned Apps", rgb(226, 232, 240), FONT_UI);

    int shown = 0;
    for (int i = 0; i < 12; i++) {
        if (g_search_buf[0] && !ak_strcontains_ci(g_pinned_names[i], g_search_buf)) continue;
        int col = shown % 4;
        int row = shown / 4;
        int tx = gx + col * 66;
        int ty = gy + 24 + row * 72;
        if (pt_in(mx, my, tx, ty - 2, 62, 62)) {
            fb_fill_round_rect(tx, ty - 2, 62, 62, 9, rgb(255, 255, 255), 22);
        }
        int icx = tx + 31, icy = ty + 20;
        switch (i) {
            case 0:  icon_draw_browser(icx, icy, 30); break;
            case 1:  icon_draw_mail(icx, icy, 30); break;
            case 2:  icon_draw_calendar(icx, icy, 28); break;
            case 3:  icon_draw_photos(icx, icy, 28); break;
            case 4:  icon_draw_store(icx, icy, 28); break;
            case 5:  icon_draw_music(icx, icy, 28); break;
            case 6:  icon_draw_media(icx, icy, 28); break;
            case 7:  icon_draw_notes(icx, icy, 28); break;
            case 8:  icon_draw_terminal(icx, icy, 28); break;
            case 9:  icon_draw_settings(icx, icy, 28); break;
            case 10: icon_draw_security(icx, icy, 28); break;
            case 11: icon_draw_calc(icx, icy, 28); break;
        }
        fb_draw_text_center(icx, ty + 42, g_pinned_names[i], rgb(226, 232, 240), FONT_UI);
        shown++;
    }

    // Search bar
    int bx = sx + 14, by = sy + sh - 86, bw = sw - 28, bh = 32;
    fb_fill_round_rect(bx, by, bw, bh, 8, rgb(18, 28, 42), 235);
    fb_stroke_round_rect(bx, by, bw, bh, 8, g_search_focus ? accent : rgb(100, 116, 139), 140);
    icon_draw_search(bx + 16, by + 16, 14, rgb(148, 163, 184));
    fb_draw_text(bx + 32, by + 8, g_search_buf[0] ? g_search_buf : "Search anything...",
                 g_search_buf[0] ? rgb(241, 245, 249) : rgb(100, 116, 139), FONT_UI);

    // Power footer
    int fy = sy + sh - 42;
    fb_fill_rect_alpha(sx + 12, fy - 6, sw - 24, 1, rgb(148, 163, 184), 45);
    const char* pbtns[3] = { "Lock", "Restart", "Shut Down" };
    for (int i = 0; i < 3; i++) {
        int px = sx + 22 + i * 134;
        if (pt_in(mx, my, px - 6, fy, 118, 28)) {
            fb_fill_round_rect(px - 6, fy, 118, 28, 7, rgb(255, 255, 255), 22);
        }
        fb_draw_text_center(px + 52, fy + 6, pbtns[i], i == 2 ? rgb(252, 165, 165) : rgb(226, 232, 240), FONT_UI);
    }
}

/* ---------------- Window Chrome ---------------- */
static void draw_window_frame(int id, int mx, int my) {
    window_t* w = &g_win[id];
    fb_fill_glass(w->x, w->y, w->w, w->h, 14, rgb(10, 16, 26), 232, (id == g_focused));
    // Title bar text
    fb_draw_text(w->x + 16, w->y + 11, w->title, rgb(241, 245, 249), FONT_BOLD);
    // Close button
    int cx = w->x + w->w - 30, cy = w->y + 10;
    bool chov = pt_in(mx, my, cx - 2, cy - 2, 24, 24);
    fb_fill_round_rect(cx, cy, 20, 20, 10, chov ? rgb(239, 68, 68) : rgb(51, 65, 85), 220);
    fb_draw_text_center(cx + 10, cy + 2, "x", rgb(248, 250, 252), FONT_UI);
    // Divider
    fb_fill_rect_alpha(w->x + 10, w->y + 38, w->w - 20, 1, rgb(148, 163, 184), 55);
}

/* ---------------- Atomic Drive (Explorer) ---------------- */
static const char* g_exp_nav[9] = {
    "Home", "Desktop", "Documents", "Downloads", "Music",
    "Pictures", "Videos", "Atomic Drive", "Network"
};

static void draw_explorer(int mx, int my) {
    window_t* w = &g_win[WIN_EXPLORER];
    draw_window_frame(WIN_EXPLORER, mx, my);
    uint32_t accent = g_accents[g_accent_idx];

    // Breadcrumb / Back button
    int bx = w->x + 14, by = w->y + 46;
    if (pt_in(mx, my, bx, by, 28, 24)) fb_fill_round_rect(bx, by, 28, 24, 6, rgb(255, 255, 255), 25);
    fb_draw_text_center(bx + 14, by + 4, "<", rgb(226, 232, 240), FONT_UI);

    char path[64]; vfs_get_path(g_exp_dir, path, sizeof(path));
    char hdr[80];
    if (g_exp_dir == 0) ak_strcpy(hdr, "Atomic Drive");
    else ak_snprintf(hdr, sizeof(hdr), "Atomic Drive%s", path);
    fb_draw_text(bx + 36, by + 4, hdr, accent, FONT_UI);

    // Search bar pill
    fb_fill_round_rect(w->x + w->w - 196, by, 180, 24, 12, rgb(20, 30, 44), 220);
    icon_draw_search(w->x + w->w - 182, by + 12, 12, rgb(148, 163, 184));
    fb_draw_text(w->x + w->w - 166, by + 4, "Search in Atomic Drive", rgb(100, 116, 139), FONT_UI);

    // Sidebar
    int sx = w->x + 12, sy = w->y + 78, sw = 126;
    fb_fill_rect_alpha(sx + sw + 4, sy, 1, w->h - 114, rgb(148, 163, 184), 45);
    for (int i = 0; i < 9; i++) {
        int cy = sy + i * 22;
        bool act = (i == g_exp_nav_sel);
        if (act) fb_fill_round_rect(sx, cy, sw, 20, 6, accent, 55);
        else if (pt_in(mx, my, sx, cy, sw, 20)) fb_fill_round_rect(sx, cy, sw, 20, 6, rgb(255, 255, 255), 18);
        fb_draw_text(sx + 10, cy + 3, g_exp_nav[i], act ? rgb(240, 249, 255) : rgb(203, 213, 225), FONT_UI);
    }

    // Main folder/file grid
    int gx = sx + sw + 22, gy = sy + 2;
    fb_draw_text(gx, gy, g_exp_dir == 0 ? "Folders" : "Items", rgb(203, 213, 225), FONT_UI);

    int list[24];
    int n = vfs_list_children(g_exp_dir, list, 24);
    int limit = (g_exp_dir == 0 && n > 6) ? 6 : (n > 9 ? 9 : n);
    for (int i = 0; i < limit; i++) {
        vfs_node_t* vn = vfs_node(list[i]);
        int col = i % 3, row = i / 3;
        int cx = gx + col * 140;
        int cy = gy + 26 + row * 72;
        bool hov = pt_in(mx, my, cx, cy, 130, 62);
        fb_fill_round_rect(cx, cy, 130, 62, 10, hov ? rgb(30, 44, 66) : rgb(18, 28, 42), 215);
        fb_stroke_round_rect(cx, cy, 130, 62, 10, hov ? accent : rgb(71, 85, 105), 100);
        if (vn->is_dir) {
            icon_draw_folder(cx + 12, cy + 16, 32, 26, vn->color);
            int cnt = vfs_count_children(list[i]);
            char sub[20]; ak_snprintf(sub, sizeof(sub), "%d items", cnt);
            fb_draw_text(cx + 52, cy + 16, vn->name, rgb(241, 245, 249), FONT_UI);
            fb_draw_text(cx + 52, cy + 34, sub, rgb(148, 163, 184), FONT_UI);
        } else {
            icon_draw_notes(cx + 26, cy + 30, 26);
            char sub[20]; ak_snprintf(sub, sizeof(sub), "%u B", vn->size);
            fb_draw_text(cx + 50, cy + 16, vn->name, rgb(241, 245, 249), FONT_UI);
            fb_draw_text(cx + 50, cy + 34, sub, rgb(148, 163, 184), FONT_UI);
        }
    }

    // Status bar
    fb_fill_rect_alpha(w->x + 10, w->y + w->h - 32, w->w - 20, 1, rgb(148, 163, 184), 45);
    char st[32]; ak_snprintf(st, sizeof(st), "%d items", limit);
    fb_draw_text(w->x + 16, w->y + w->h - 24, st, rgb(148, 163, 184), FONT_UI);
}

/* ---------------- Terminal ---------------- */
static void draw_terminal(int mx, int my) {
    window_t* w = &g_win[WIN_TERMINAL];
    draw_window_frame(WIN_TERMINAL, mx, my);
    fb_fill_round_rect(w->x + 10, w->y + 44, w->w - 20, w->h - 56, 8, rgb(5, 10, 18), 240);

    int ty = w->y + 52;
    for (int i = 0; i < g_term_count && i < 16; i++) {
        fb_draw_text(w->x + 20, ty + i * 18, g_term_lines[i], rgb(203, 213, 225), FONT_MONO);
    }
    char cwd[48]; vfs_get_path(g_term_cwd, cwd, sizeof(cwd));
    char prompt[120];
    bool blink = ((timer_ticks() / 30) & 1) == 0;
    ak_snprintf(prompt, sizeof(prompt), "atom:%s$ %s%s", cwd, g_term_input, blink ? "_" : "");
    fb_draw_text(w->x + 20, w->y + w->h - 32, prompt, g_accents[g_accent_idx], FONT_MONO);
}

/* ---------------- Settings ---------------- */
static void draw_settings(int mx, int my) {
    window_t* w = &g_win[WIN_SETTINGS];
    draw_window_frame(WIN_SETTINGS, mx, my);

    char cpu[49]; cpu_get_brand(cpu);
    int x = w->x + 24, y = w->y + 56;
    fb_draw_text(x, y, "System Overview", g_accents[g_accent_idx], FONT_BOLD);
    y += 28;
    char buf[96];
    fb_draw_text(x, y, "Operating System:   Atomic OS 1.0 Aurora", rgb(226, 232, 240), FONT_UI); y += 22;
    fb_draw_text(x, y, "Kernel:             Atom Kernel 0.9.4-x86_64 (Custom)", rgb(226, 232, 240), FONT_UI); y += 22;
    ak_snprintf(buf, sizeof(buf), "Processor:          %s", cpu);
    fb_draw_text(x, y, buf, rgb(203, 213, 225), FONT_UI); y += 22;
    ak_snprintf(buf, sizeof(buf), "Memory:             %lu MB used / %lu MB total",
                mem_used_kb() / 1024, mem_total_kb() / 1024);
    fb_draw_text(x, y, buf, rgb(203, 213, 225), FONT_UI); y += 22;
    fb_draw_text(x, y, "Display Mode:       1280 x 720  32-bit Linear Framebuffer", rgb(203, 213, 225), FONT_UI); y += 34;

    fb_draw_text(x, y, "Accent Theme", g_accents[g_accent_idx], FONT_BOLD); y += 28;
    for (int i = 0; i < 3; i++) {
        int bx = x + i * 145;
        bool sel = (i == g_accent_idx);
        fb_fill_round_rect(bx, y, 134, 34, 8, sel ? g_accents[i] : rgb(24, 34, 50), sel ? 85 : 220);
        fb_stroke_round_rect(bx, y, 134, 34, 8, g_accents[i], sel ? 240 : 120);
        fb_fill_circle(bx + 18, y + 17, 7, g_accents[i], 255);
        fb_draw_text(bx + 32, y + 9, g_accent_names[i], rgb(241, 245, 249), FONT_UI);
    }
}

/* ---------------- Calculator ---------------- */
static const char* g_calc_keys[16] = {
    "7","8","9","/",
    "4","5","6","*",
    "1","2","3","-",
    "C","0","=","+"
};

static void draw_calc(int mx, int my) {
    window_t* w = &g_win[WIN_CALC];
    draw_window_frame(WIN_CALC, mx, my);
    fb_fill_round_rect(w->x + 16, w->y + 48, w->w - 32, 46, 10, rgb(12, 20, 32), 240);
    int tw = fb_text_width(g_calc_disp, FONT_BOLD);
    fb_draw_text(w->x + w->w - 28 - tw, w->y + 62, g_calc_disp, rgb(248, 250, 252), FONT_BOLD);

    for (int i = 0; i < 16; i++) {
        int col = i % 4, row = i / 4;
        int bx = w->x + 16 + col * 58;
        int by = w->y + 108 + row * 48;
        bool is_op = (col == 3 || i == 14);
        bool hov = pt_in(mx, my, bx, by, 52, 42);
        uint32_t bg = (i == 12) ? rgb(153, 27, 27) : (is_op ? rgb(14, 116, 144) : rgb(30, 41, 59));
        fb_fill_round_rect(bx, by, 52, 42, 8, bg, hov ? 255 : 210);
        fb_draw_text_center(bx + 26, by + 13, g_calc_keys[i], rgb(248, 250, 252), FONT_BOLD);
    }
}

/* ---------------- Notes ---------------- */
static void draw_notes(int mx, int my) {
    window_t* w = &g_win[WIN_NOTES];
    draw_window_frame(WIN_NOTES, mx, my);
    fb_draw_text(w->x + 16, w->y + 46, g_note_title, g_accents[g_accent_idx], FONT_UI);
    fb_fill_round_rect(w->x + 12, w->y + 68, w->w - 24, w->h - 82, 8, rgb(8, 14, 24), 235);
    // Word/line wrap render
    int lx = w->x + 22, ly = w->y + 78;
    const char* p = g_note_buf;
    char line[64];
    int row = 0;
    while (*p && row < 12) {
        int j = 0;
        while (*p && *p != '\n' && j < 56) line[j++] = *p++;
        line[j] = '\0';
        if (*p == '\n') p++;
        fb_draw_text(lx, ly + row * 19, line, rgb(226, 232, 240), FONT_MONO);
        row++;
    }
}

/* ---------------- Security / System Monitor ---------------- */
static void draw_security(int mx, int my) {
    window_t* w = &g_win[WIN_SECURITY];
    draw_window_frame(WIN_SECURITY, mx, my);
    int x = w->x + 20, y = w->y + 52;
    fb_draw_text(x, y, "Atom Kernel Monitor — Shield Active", rgb(52, 211, 153), FONT_BOLD); y += 28;

    uint64_t tot = mem_total_kb(), used = mem_used_kb();
    int pct = (tot > 0) ? (int)((used * 100ULL) / tot) : 10;
    char mbuf[64]; ak_snprintf(mbuf, sizeof(mbuf), "Physical Memory Usage: %d%% (%lu / %lu MB)",
                               pct, used / 1024, tot / 1024);
    fb_draw_text(x, y, mbuf, rgb(226, 232, 240), FONT_UI); y += 20;
    fb_fill_round_rect(x, y, w->w - 40, 10, 5, rgb(30, 41, 59), 230);
    fb_fill_round_rect(x, y, ((w->w - 40) * (pct < 8 ? 8 : pct)) / 100, 10, 5, g_accents[g_accent_idx], 255);
    y += 28;

    fb_draw_text(x, y, "PID   SERVICE             STATE      MEM", rgb(148, 163, 184), FONT_MONO); y += 20;
    for (int i = 0; i < sched_count(); i++) {
        const atom_task_t* t = sched_get(i);
        char line[72];
        ak_snprintf(line, sizeof(line), "%u     %s   %s    %u KB",
                    t->pid, t->name, t->state, t->mem_kb);
        fb_draw_text(x, y + i * 19, line, rgb(226, 232, 240), FONT_MONO);
    }
}

/* ---------------- Browser ---------------- */
static void draw_browser(int mx, int my) {
    window_t* w = &g_win[WIN_BROWSER];
    draw_window_frame(WIN_BROWSER, mx, my);
    fb_fill_round_rect(w->x + 14, w->y + 46, w->w - 28, 28, 14, rgb(20, 30, 46), 230);
    fb_draw_text(w->x + 28, w->y + 52, "atom://welcome — Atomic Web Engine (Offline Mode)", rgb(148, 163, 184), FONT_UI);
    int cx = w->x + w->w / 2, cy = w->y + 150;
    icon_draw_atom_mark(cx, cy, 34);
    fb_draw_text_center(cx, cy + 52, "Welcome to Atomic Browser", rgb(241, 245, 249), FONT_BOLD);
    fb_draw_text_center(cx, cy + 78, "VirtIO-Net TCP/IP stack queued for Atom Kernel 1.0.", rgb(148, 163, 184), FONT_UI);
}

/* ---------------- Lock Screen ---------------- */
static void draw_lock_screen(void) {
    fb_draw_wallpaper();
    fb_fill_rect_alpha(0, 0, fb_width(), fb_height(), rgb(4, 8, 18), 150);
    int cx = fb_width() / 2, cy = fb_height() / 2 - 20;
    rtc_time_t t; rtc_read(&t);
    int hr12 = t.hour % 12; if (hr12 == 0) hr12 = 12;
    char clk[16]; ak_snprintf(clk, sizeof(clk), "%d:%02d", hr12, t.min);
    icon_draw_atom_mark(cx, cy - 80, 40);
    fb_draw_text_center(cx, cy, clk, rgb(248, 250, 252), FONT_BOLD);
    fb_draw_text_center(cx, cy + 36, "Atomic OS Locked — Click or press Enter to unlock", rgb(203, 213, 225), FONT_UI);
}

/* ---------------- Click Handlers ---------------- */
static void handle_calc_click(int mx, int my) {
    window_t* w = &g_win[WIN_CALC];
    for (int i = 0; i < 16; i++) {
        int col = i % 4, row = i / 4;
        int bx = w->x + 16 + col * 58;
        int by = w->y + 108 + row * 48;
        if (!pt_in(mx, my, bx, by, 52, 42)) continue;
        char k = g_calc_keys[i][0];
        if (k == 'C') {
            ak_strcpy(g_calc_disp, "0"); g_calc_acc = 0; g_calc_op = 0; g_calc_new = true;
        } else if (k >= '0' && k <= '9') {
            if (g_calc_new || ak_strcmp(g_calc_disp, "0") == 0) {
                g_calc_disp[0] = k; g_calc_disp[1] = '\0'; g_calc_new = false;
            } else {
                size_t len = ak_strlen(g_calc_disp);
                if (len < 14) { g_calc_disp[len] = k; g_calc_disp[len + 1] = '\0'; }
            }
        } else if (k == '=') {
            int64_t b = ak_atoi(g_calc_disp);
            int64_t res = b;
            if (g_calc_op == '+') res = g_calc_acc + b;
            else if (g_calc_op == '-') res = g_calc_acc - b;
            else if (g_calc_op == '*') res = g_calc_acc * b;
            else if (g_calc_op == '/') res = (b != 0) ? (g_calc_acc / b) : 0;
            ak_itoa(res, g_calc_disp, 10);
            g_calc_op = 0; g_calc_new = true;
        } else {
            g_calc_acc = ak_atoi(g_calc_disp);
            g_calc_op = k;
            g_calc_new = true;
        }
        break;
    }
}

static void handle_mouse_click(int mx, int my) {
    if (g_locked) { g_locked = false; return; }

    // 1. Check dock
    if (pt_in(mx, my, g_dock_x, g_dock_y, g_dock_w, g_dock_h)) {
        int ix = g_dock_x + 28, step = 42;
        for (int i = 0; i < 9; i++) {
            int bx = ix + i * step;
            if (pt_in(mx, my, bx - 18, g_dock_y + 4, 36, g_dock_h - 8)) {
                if (i == 0 || i == 1) { g_start_open = !g_start_open; g_search_focus = (i == 1 && g_start_open); }
                else if (i == 2) win_open(WIN_EXPLORER);
                else if (i == 3) win_open(WIN_BROWSER);
                else if (i == 5) win_open(WIN_TERMINAL);
                else if (i == 6) win_open(WIN_SETTINGS);
                return;
            }
        }
        return;
    }

    // 2. Check Start Menu
    if (g_start_open) {
        int sx = 24, sy = fb_height() - 520, sw = 390, sh = 446;
        if (pt_in(mx, my, sx, sy, sw, sh)) {
            // Search bar focus
            if (pt_in(mx, my, sx + 14, sy + sh - 86, sw - 28, 32)) { g_search_focus = true; return; }
            g_search_focus = false;

            // Power buttons
            int fy = sy + sh - 42;
            if (pt_in(mx, my, sx + 14, fy, 110, 28))  { g_locked = true; g_start_open = false; return; }
            if (pt_in(mx, my, sx + 138, fy, 110, 28)) { power_reboot(); }
            if (pt_in(mx, my, sx + 262, fy, 110, 28)) { power_shutdown(); }

            // Left categories
            int lx = sx + 12, ly = sy + 72;
            for (int i = 0; i < 10; i++) {
                if (pt_in(mx, my, lx, ly + i * 27, 124, 24)) {
                    g_start_cat = i;
                    if (i == 2) win_open(WIN_EXPLORER);
                    else if (i == 3) win_open(WIN_SETTINGS);
                    else if (i == 4) win_open(WIN_TERMINAL);
                    else if (i == 5) win_open(WIN_BROWSER);
                    else if (i == 9) win_open(WIN_CALC);
                    return;
                }
            }

            // Pinned app grid
            int gx = sx + 150, gy = sy + 74;
            int shown = 0;
            for (int i = 0; i < 12; i++) {
                if (g_search_buf[0] && !ak_strcontains_ci(g_pinned_names[i], g_search_buf)) continue;
                int tx = gx + (shown % 4) * 58;
                int ty = gy + 24 + (shown / 4) * 72;
                if (pt_in(mx, my, tx - 2, ty - 2, 54, 62)) {
                    if (i == 0) win_open(WIN_BROWSER);
                    else if (i == 7) win_open(WIN_NOTES);
                    else if (i == 8) win_open(WIN_TERMINAL);
                    else if (i == 9) win_open(WIN_SETTINGS);
                    else if (i == 10) win_open(WIN_SECURITY);
                    else if (i == 11) win_open(WIN_CALC);
                    return;
                }
                shown++;
            }
            return;
        }
        g_start_open = false;
        g_search_focus = false;
    }

    // 3. Check windows top-to-bottom
    for (int zi = WIN_COUNT - 1; zi >= 0; zi--) {
        int id = g_zorder[zi];
        window_t* w = &g_win[id];
        if (!w->open) continue;
        if (!pt_in(mx, my, w->x, w->y, w->w, w->h)) continue;

        win_bring_front(id);
        // Close button
        if (pt_in(mx, my, w->x + w->w - 32, w->y + 8, 24, 24)) {
            w->open = false;
            return;
        }
        // Titlebar drag
        if (pt_in(mx, my, w->x, w->y, w->w - 36, 38)) {
            g_drag_win = id;
            g_drag_ox = mx - w->x;
            g_drag_oy = my - w->y;
            return;
        }
        // App-specific clicks
        if (id == WIN_EXPLORER) {
            if (pt_in(mx, my, w->x + 14, w->y + 46, 28, 24) && g_exp_dir > 0) {
                g_exp_dir = vfs_node(g_exp_dir)->parent;
                return;
            }
            int sx = w->x + 12, sy = w->y + 82;
            for (int i = 0; i < 9; i++) {
                if (pt_in(mx, my, sx, sy + i * 26, 126, 23)) {
                    g_exp_nav_sel = i;
                    if (i == 0 || i == 7) g_exp_dir = 0;
                    else { int f = vfs_find(0, g_exp_nav[i]); if (f >= 0) g_exp_dir = f; }
                    return;
                }
            }
            int gx = sx + 148, gy = sy + 4;
            int list[24]; int n = vfs_list_children(g_exp_dir, list, 24);
            for (int i = 0; i < n && i < 9; i++) {
                int cx = gx + (i % 3) * 140, cy = gy + 26 + (i / 3) * 72;
                if (pt_in(mx, my, cx, cy, 130, 62)) {
                    vfs_node_t* vn = vfs_node(list[i]);
                    if (vn->is_dir) g_exp_dir = list[i];
                    else {
                        g_note_node = list[i];
                        ak_strncpy(g_note_title, vn->name, sizeof(g_note_title) - 1);
                        ak_strncpy(g_note_buf, vn->content, sizeof(g_note_buf) - 1);
                        win_open(WIN_NOTES);
                    }
                    return;
                }
            }
        } else if (id == WIN_SETTINGS) {
            int x = w->x + 24, y = w->y + 226;
            for (int i = 0; i < 3; i++) {
                if (pt_in(mx, my, x + i * 145, y, 134, 34)) {
                    g_accent_idx = i;
                    return;
                }
            }
        } else if (id == WIN_CALC) {
            handle_calc_click(mx, my);
        }
        return;
    }
}

/* ---------------- Main Shell Loop ---------------- */
void shell_run(void) {
    // Initialize windows with layout matching reference screenshot 3
    g_win[WIN_EXPLORER] = (window_t){ true,  474, 334, 608, 312, "Atomic Drive" };
    g_win[WIN_TERMINAL] = (window_t){ false, 300, 120, 640, 390, "Atom Terminal" };
    g_win[WIN_SETTINGS] = (window_t){ false, 340, 140, 520, 310, "Settings" };
    g_win[WIN_CALC]     = (window_t){ false, 520, 160, 260, 316, "Calculator" };
    g_win[WIN_NOTES]    = (window_t){ false, 410, 130, 500, 330, "Atom Notes" };
    g_win[WIN_SECURITY] = (window_t){ false, 350, 135, 520, 310, "System Security" };
    g_win[WIN_BROWSER]  = (window_t){ false, 320, 110, 580, 340, "Atomic Browser" };

    for (int i = 0; i < WIN_COUNT; i++) g_zorder[i] = i;
    win_bring_front(WIN_EXPLORER);
    g_start_open = true; // Opens showcasing the iconic Atomic OS layout from screenshot 3!

    // Preload Welcome note
    int welcome = vfs_resolve("/Documents/Welcome.txt");
    if (welcome > 0) {
        g_note_node = welcome;
        ak_strcpy(g_note_title, "Welcome.txt");
        ak_strncpy(g_note_buf, vfs_node(welcome)->content, sizeof(g_note_buf) - 1);
    }

    // Seed terminal greeting
    term_print("Atomic OS 1.0 Aurora  |  Atom Kernel 0.9.4-x86_64");
    term_print("Type 'help' or 'neofetch' to explore the Atom Kernel.");
    term_print("");

    serial_log("SHELL", "Atomic OS desktop ready (1280x720x32)");

    mouse_state_t ms;
    int last_sec = -1;
    uint64_t last_frame = 0;

    for (;;) {
        mouse_get_state(&ms);

        if (ms.left_pressed) handle_mouse_click(ms.x, ms.y);
        if (ms.left_released) g_drag_win = -1;
        if (g_drag_win >= 0 && ms.left) {
            int nx = ms.x - g_drag_ox;
            int ny = ms.y - g_drag_oy;
            if (nx < 0) nx = 0;
            if (ny < 0) ny = 0;
            if (nx > fb_width() - 100) nx = fb_width() - 100;
            if (ny > fb_height() - 100) ny = fb_height() - 100;
            g_win[g_drag_win].x = nx;
            g_win[g_drag_win].y = ny;
        }

        while (kbd_has_key()) {
            uint8_t k = kbd_pop_key();
            if (g_locked) { if (k == KEY_ENTER) g_locked = false; continue; }
            if (k == KEY_SUPER) { g_start_open = !g_start_open; continue; }
            if (k == KEY_ESC) { g_start_open = false; g_search_focus = false; continue; }

            if (g_start_open && g_search_focus) {
                size_t len = ak_strlen(g_search_buf);
                if (k == KEY_BACK && len > 0) g_search_buf[len - 1] = '\0';
                else if (k >= 32 && k <= 126 && len < sizeof(g_search_buf) - 1) {
                    g_search_buf[len] = (char)k; g_search_buf[len + 1] = '\0';
                }
            } else if (g_focused == WIN_TERMINAL && g_win[WIN_TERMINAL].open) {
                size_t len = ak_strlen(g_term_input);
                if (k == KEY_ENTER) {
                    term_exec(g_term_input);
                    g_term_input[0] = '\0';
                } else if (k == KEY_BACK && len > 0) {
                    g_term_input[len - 1] = '\0';
                } else if (k >= 32 && k <= 126 && len < sizeof(g_term_input) - 1) {
                    g_term_input[len] = (char)k; g_term_input[len + 1] = '\0';
                }
            }
        }

        // Throttle repaint ~25 FPS for silky smooth VM responsiveness
        uint64_t now = timer_ticks();
        rtc_time_t rt; rtc_read(&rt);
        if (now - last_frame < 4 && rt.sec == last_sec && !ms.moved && !ms.left_pressed) {
            hlt();
            continue;
        }
        last_frame = now;
        last_sec = rt.sec;

        if (g_locked) {
            draw_lock_screen();
        } else {
            fb_draw_wallpaper();

            for (int zi = 0; zi < WIN_COUNT; zi++) {
                int id = g_zorder[zi];
                if (!g_win[id].open) continue;
                switch (id) {
                    case WIN_EXPLORER: draw_explorer(ms.x, ms.y); break;
                    case WIN_TERMINAL: draw_terminal(ms.x, ms.y); break;
                    case WIN_SETTINGS: draw_settings(ms.x, ms.y); break;
                    case WIN_CALC:     draw_calc(ms.x, ms.y);     break;
                    case WIN_NOTES:    draw_notes(ms.x, ms.y);    break;
                    case WIN_SECURITY: draw_security(ms.x, ms.y); break;
                    case WIN_BROWSER:  draw_browser(ms.x, ms.y);  break;
                }
            }

            if (g_start_open) draw_start_menu(ms.x, ms.y);
            draw_dock(ms.x, ms.y);
        }

        icon_draw_cursor(ms.x, ms.y);
        fb_present();
    }
}
