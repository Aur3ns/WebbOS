/*
 * wavk_main.c — Nokia S60 home screen for WebbOS
 * Implements: idle screen, app grid, terminal, settings, file browser
 * Target: Nokia N8 RM-596 — 360x640 nHD AMOLED
 */

#define _GNU_SOURCE
#include "../include/webb_avkon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <dirent.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <math.h>
#include <linux/input.h>
#include <math.h>

#ifdef __linux__
#include <pty.h>
#include <termios.h>
#endif

/* ========================================================================
 * View IDs
 * ======================================================================== */

enum {
    VIEW_IDLE = 0,
    VIEW_APPS,
    VIEW_PHONE,
    VIEW_CONTACTS,
    VIEW_MESSAGING,
    VIEW_MAIL,
    VIEW_WEB,
    VIEW_CAMERA,
    VIEW_GALLERY,
    VIEW_MUSIC,
    VIEW_VIDEOS,
    VIEW_MAPS,
    VIEW_CALENDAR,
    VIEW_CLOCK,
    VIEW_CALCULATOR,
    VIEW_NOTES,
    VIEW_FILEMANAGER,
    VIEW_SETTINGS,
    VIEW_BLUETOOTH,
    VIEW_PROFILES,
    VIEW_LOG,
    VIEW_CONVERTER,
    VIEW_RECORDER,
    VIEW_RADIO,
    VIEW_TERMINAL,
    VIEW_ABOUT,
    VIEW_WEBBTOOLS,
    VIEW_SCRCPY,
    VIEW_CLAUDE,
    VIEW_COUNT
};

/* Command IDs */
enum {
    CMD_NONE = 0,
    CMD_BACK = 100,
    CMD_OPTIONS,
    CMD_SELECT,
    CMD_EXIT,
    /* Nokia N8 standard apps */
    CMD_APP_PHONE = 200,
    CMD_APP_CONTACTS,
    CMD_APP_MESSAGING,
    CMD_APP_MAIL,
    CMD_APP_WEB,
    CMD_APP_CAMERA,
    CMD_APP_GALLERY,
    CMD_APP_MUSIC,
    CMD_APP_VIDEOS,
    CMD_APP_MAPS,
    CMD_APP_CALENDAR,
    CMD_APP_CLOCK,
    CMD_APP_CALCULATOR,
    CMD_APP_NOTES,
    CMD_APP_FILEMANAGER,
    CMD_APP_SETTINGS,
    CMD_APP_BLUETOOTH,
    CMD_APP_PROFILES,
    CMD_APP_LOG,
    CMD_APP_CONVERTER,
    CMD_APP_RECORDER,
    CMD_APP_RADIO,
    CMD_APP_ABOUT,
    CMD_APP_WEBBTOOLS,
    CMD_APP_SCRCPY,
    CMD_APP_CLAUDE,
    /* Webb Tools sub-grid apps */
    CMD_APP_TERMINAL = 250,
    CMD_APP_SSH,
    CMD_APP_VOIP,
    CMD_APP_SCAN,
    CMD_APP_SNIFF,
    CMD_APP_NC,
    CMD_APP_ARP,
    CMD_APP_CRACK,
    CMD_APP_MITM,
    CMD_APP_WIFI,
    CMD_APP_EXPLOIT,
    /* Settings sub-items */
    CMD_SET_WIFI = 300,
    CMD_SET_BT,
    CMD_SET_DISPLAY,
    CMD_SET_SOUND,
    CMD_SET_SECURITY,
    CMD_SET_DATE,
    CMD_SET_LANGUAGE,
    CMD_SET_ABOUT,
    /* Calculator keys */
    CMD_CALC_0 = 400, CMD_CALC_1, CMD_CALC_2, CMD_CALC_3, CMD_CALC_4,
    CMD_CALC_5, CMD_CALC_6, CMD_CALC_7, CMD_CALC_8, CMD_CALC_9,
    CMD_CALC_ADD, CMD_CALC_SUB, CMD_CALC_MUL, CMD_CALC_DIV,
    CMD_CALC_EQ, CMD_CALC_CLR, CMD_CALC_DOT, CMD_CALC_PCT,
    /* Phone dialer keys */
    CMD_DIAL_0 = 450, CMD_DIAL_1, CMD_DIAL_2, CMD_DIAL_3, CMD_DIAL_4,
    CMD_DIAL_5, CMD_DIAL_6, CMD_DIAL_7, CMD_DIAL_8, CMD_DIAL_9,
    CMD_DIAL_STAR, CMD_DIAL_HASH, CMD_DIAL_CALL, CMD_DIAL_END,
    CMD_DIAL_DEL,
    /* Converter */
    CMD_CONV_LENGTH = 500, CMD_CONV_WEIGHT, CMD_CONV_TEMP,
    /* Profiles */
    CMD_PROF_GENERAL = 520, CMD_PROF_SILENT, CMD_PROF_MEETING,
    CMD_PROF_OUTDOOR, CMD_PROF_OFFLINE,
};

/* Global app pointer for callbacks */
static WavkApp *g_app = NULL;
static WavkServer *g_srv = NULL;

/* View navigation stack */
#define NAV_STACK_MAX 8
static int g_nav_stack[NAV_STACK_MAX];
static int g_nav_depth = 0;

static void nav_push(int view_id)
{
    if (g_nav_depth < NAV_STACK_MAX)
        g_nav_stack[g_nav_depth++] = view_id;
    wavk_app_activate_view(g_app, view_id);
}

static void nav_back(void)
{
    if (g_nav_depth > 1) {
        g_nav_depth--;
        wavk_app_activate_view(g_app, g_nav_stack[g_nav_depth - 1]);
    }
}

/* ========================================================================
 * Idle Screen — big clock, date, operator, indicators
 * ======================================================================== */

static WavkIdleScreen g_idle;

/* Nokia N8 app view globals */
static WavkGrid g_app_grid;
static WavkGrid g_webb_tools_grid;

/* Forward-declare globals that are init'd in main() */
static WavkListBox g_settings_list;
static WavkListBox g_files_list;

/* Clock */
typedef struct {
    WavkControl base;
    WavkFont *font_big;
    WavkFont *font_date;
} ClockView;
static ClockView g_clock_view;

/* About */
typedef struct {
    WavkControl base;
    WavkFont *font_title;
    WavkFont *font_body;
} AboutView;
static AboutView g_about_view;

/* Phone dialer */
typedef struct {
    WavkControl base;
    char number[32];
    int num_len;
    bool calling;
    WavkFont *font_num;
    WavkFont *font_key;
} PhoneView;
static PhoneView g_phone;

/* Contacts */
#define MAX_CONTACTS 128
typedef struct {
    char name[64];
    char number[32];
} Contact;
static Contact g_contacts[MAX_CONTACTS];
static int g_contact_count = 0;
static WavkListBox g_contacts_list;

/* Messaging */
#define MAX_MSG_THREADS 32
typedef struct {
    char contact[64];
    char last_msg[128];
    char filepath[256];
} MsgThread;
static MsgThread g_msg_threads[MAX_MSG_THREADS];
static int g_msg_thread_count = 0;
static WavkListBox g_messaging_list;

/* Calculator */
typedef struct {
    WavkControl base;
    char display[64];
    double accumulator;
    double operand;
    char op;
    bool new_input;
    WavkFont *font_display;
    WavkFont *font_key;
} CalcView;
static CalcView g_calc;

/* Calendar */
typedef struct {
    WavkControl base;
    int year, month, day;
    WavkFont *font_title;
    WavkFont *font_day;
    WavkFont *font_small;
} CalendarView;
static CalendarView g_calendar;

/* Notes */
static WavkListBox g_notes_list;
static char g_note_path[256];

/* Gallery / Music / Videos — file browsers */
static WavkListBox g_gallery_list;
static WavkListBox g_music_list;
/* Profiles */
typedef struct {
    WavkControl base;
    int active_profile;
    WavkFont *font_title;
    WavkFont *font_item;
} ProfilesView;
static ProfilesView g_profiles;
static const char *g_profile_names[] = {
    "General", "Silent", "Meeting", "Outdoor", "Offline"
};

/* Log */
static WavkListBox g_log_list;

/* Converter */
typedef struct {
    WavkControl base;
    int category;
    double input_val;
    char input_str[32];
    WavkFont *font_title;
    WavkFont *font_val;
} ConverterView;
static ConverterView g_converter;

/* Bluetooth settings */
static WavkListBox g_bt_list;

/* Hardware stubs (Camera, Maps, Radio, Web, Mail, Recorder) */
typedef struct {
    WavkControl base;
    const char *app_name;
    const char *detail_line1;
    const char *detail_line2;
    WavkFont *font_title;
    WavkFont *font_body;
} StubView;
static StubView g_camera_stub, g_maps_stub, g_radio_stub;
static StubView g_web_stub, g_mail_stub, g_recorder_stub;
static StubView g_scrcpy_stub, g_claude_stub;

/* Claude chat state */
typedef struct {
    char messages[16][128];
    int msg_count;
    char input[128];
    int input_len;
    int is_server_running;
} ClaudeChat;
static ClaudeChat g_claude_chat;

static void draw_analog_clock(WavkFB *fb, int cx, int cy, int radius,
                               int hour, int min, int sec)
{
    WavkColor face_bg = {15, 18, 25, 200};
    WavkColor rim = {80, 100, 140, 255};
    WavkColor hour_c = {255, 255, 255, 255};
    WavkColor min_c = {200, 220, 255, 255};
    WavkColor sec_c = {0, 162, 232, 255};
    WavkColor tick_c = {140, 160, 200, 255};
    WavkColor dot_c = {60, 70, 90, 255};

    /* Clock face background */
    for (int y = -radius; y <= radius; y++)
        for (int x = -radius; x <= radius; x++) {
            int d2 = x*x + y*y;
            if (d2 <= radius*radius)
                wavk_draw_pixel(fb, cx+x, cy+y, face_bg);
            if (d2 <= radius*radius && d2 >= (radius-2)*(radius-2))
                wavk_draw_pixel(fb, cx+x, cy+y, rim);
        }

    /* Hour ticks — 12 marks around rim */
    for (int h = 0; h < 12; h++) {
        float angle = (float)h * 30.0f * 3.14159f / 180.0f - 3.14159f/2.0f;
        int len = (h % 3 == 0) ? 8 : 4;
        int thick = (h % 3 == 0) ? 2 : 1;
        for (int t = 0; t < thick; t++) {
            for (int d = radius - 4 - len; d < radius - 4; d++) {
                int px = cx + (int)(d * cosf(angle)) + t;
                int py = cy + (int)(d * sinf(angle));
                wavk_draw_pixel(fb, px, py, tick_c);
            }
        }
    }

    /* Minute dots at each 5-min */
    for (int m = 0; m < 60; m += 5) {
        float angle = (float)m * 6.0f * 3.14159f / 180.0f - 3.14159f/2.0f;
        int px = cx + (int)((radius - 12) * cosf(angle));
        int py = cy + (int)((radius - 12) * sinf(angle));
        wavk_draw_pixel(fb, px, py, dot_c);
    }

    /* Hour hand */
    float ha = ((float)hour + (float)min / 60.0f) * 30.0f * 3.14159f / 180.0f - 3.14159f/2.0f;
    int hlen = radius * 55 / 100;
    for (int d = 0; d < hlen; d++) {
        int px = cx + (int)(d * cosf(ha));
        int py = cy + (int)(d * sinf(ha));
        wavk_draw_pixel(fb, px, py, hour_c);
        wavk_draw_pixel(fb, px+1, py, hour_c);
        wavk_draw_pixel(fb, px, py+1, hour_c);
    }

    /* Minute hand */
    float ma = (float)min * 6.0f * 3.14159f / 180.0f - 3.14159f/2.0f;
    int mlen = radius * 80 / 100;
    for (int d = 0; d < mlen; d++) {
        int px = cx + (int)(d * cosf(ma));
        int py = cy + (int)(d * sinf(ma));
        wavk_draw_pixel(fb, px, py, min_c);
        wavk_draw_pixel(fb, px+1, py, min_c);
    }

    /* Second hand */
    float sa = (float)sec * 6.0f * 3.14159f / 180.0f - 3.14159f/2.0f;
    int slen = radius * 85 / 100;
    for (int d = -radius/6; d < slen; d++) {
        int px = cx + (int)(d * cosf(sa));
        int py = cy + (int)(d * sinf(sa));
        wavk_draw_pixel(fb, px, py, sec_c);
    }

    /* Center cap */
    for (int y = -3; y <= 3; y++)
        for (int x = -3; x <= 3; x++)
            if (x*x + y*y <= 9)
                wavk_draw_pixel(fb, cx+x, cy+y, sec_c);
}

static void idle_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkIdleScreen *idle = (WavkIdleScreen *)self;
    WavkRect r = self->rect;

    /* S60 skin wallpaper or dark gradient background */
    if (idle->wallpaper) {
        wavk_bitmap_draw_scaled(fb, r, idle->wallpaper);
    } else {
        WavkColor grad_top = {5, 8, 18, 255};
        WavkColor grad_bot = {15, 20, 35, 255};
        wavk_draw_gradient_v(fb, r, grad_top, grad_bot);
    }

    wavk_idle_update(idle);

    /* Analog clock — upper area, Nokia S60 style widget */
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    int clock_radius = 70;
    int clock_cx = r.x + r.w / 2;
    int clock_cy = r.y + 20 + clock_radius;
    draw_analog_clock(fb, clock_cx, clock_cy, clock_radius,
                      tm->tm_hour % 12, tm->tm_min, tm->tm_sec);

    /* Digital time below analog clock */
    WavkRect digi_r = {r.x, clock_cy + clock_radius + 10, r.w, 32};
    if (idle->font_clock)
        wavk_font_draw_centered(fb, idle->font_clock, digi_r,
                                 idle->time_str, WAVK_COL_TEXT);

    /* Date — below digital clock */
    WavkRect date_r = {r.x, digi_r.y + 38, r.w, 20};
    if (idle->font_date)
        wavk_font_draw_centered(fb, idle->font_date, date_r,
                                 idle->date_str, WAVK_COL_TEXT_DIM);

    /* Operator name */
    WavkRect op_r = {r.x, date_r.y + 28, r.w, 18};
    if (idle->font_info)
        wavk_font_draw_centered(fb, idle->font_info, op_r,
                                 idle->operator_name, WAVK_COL_TEXT_DIM);

    /* ---- Bottom shortcut bar (S60 widget row) ---- */
    int bar_y = r.y + r.h - 80;
    WavkColor bar_bg = {0, 0, 0, 140};
    wavk_draw_rect(fb, (WavkRect){r.x, bar_y, r.w, 80}, bar_bg);
    /* Top separator line */
    wavk_draw_hline(fb, r.x, bar_y, r.w, (WavkColor){60, 70, 100, 180});

    /* 4 shortcut icons */
    static const char *sc_labels[] = {"Terminal", "SSH", "Messages", "Settings"};
    static const WavkColor sc_colors[] = {
        {0, 42, 92, 255}, {40, 120, 60, 255},
        {60, 110, 180, 255}, {80, 80, 90, 255}
    };
    int sc_count = 4;
    int sc_w = r.w / sc_count;
    for (int i = 0; i < sc_count; i++) {
        int sx = r.x + i * sc_w + sc_w / 2;
        int sy = bar_y + 10;
        /* mini icon circle */
        wavk_draw_circle_fill(fb, sx, sy + 12, 14, sc_colors[i]);
        /* label */
        if (idle->font_info) {
            WavkRect lr = {r.x + i * sc_w, sy + 30, sc_w, 16};
            wavk_font_draw_centered(fb, idle->font_info, lr,
                                     sc_labels[i], WAVK_COL_TEXT_DIM);
        }
    }

    /* "Tap to unlock" hint above shortcut bar */
    WavkRect hint_r = {r.x, bar_y - 24, r.w, 18};
    WavkColor hint_col = {100, 110, 130, 140};
    if (idle->font_info)
        wavk_font_draw_centered(fb, idle->font_info, hint_r,
                                 "Tap to unlock", hint_col);
}

static bool idle_touch(WavkControl *self, WavkEvent ev)
{
    (void)self;
    if (ev.type == WAVK_TOUCH_DOWN) {
        nav_push(VIEW_APPS);
        return true;
    }
    return false;
}

static void idle_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "WebbOS");
    wavk_softkeys_set(&srv->softkeys, "Menu", CMD_OPTIONS,
                       "Exit", CMD_EXIT, "", CMD_NONE);
    srv->navi_pane.base.visible = false;
}

static void idle_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * App Menu — 3x4 grid (scrollable for Nokia N8)
 * ======================================================================== */

static void grid_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkGrid *g = (WavkGrid *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    int cw = r.w / g->cols;
    int ch = g->cell_h > 0 ? g->cell_h : (r.h / 4);

    for (int i = 0; i < g->count; i++) {
        int col = i % g->cols;
        int row = i / g->cols;
        int cx = r.x + col * cw;
        int cy = r.y + row * ch - g->scroll_offset;

        if (cy + ch < r.y || cy > r.y + r.h) continue;

        WavkRect cell = {cx, cy, cw, ch};

        /* Highlight selected */
        if (i == g->selected_idx) {
            WavkRect sel = wavk_rect_inset(cell, 4, 4);
            wavk_draw_rect_round(fb, sel, 8, WAVK_COL_HIGHLIGHT_BG);
        }

        /* Icon placeholder — colored circle with first letter */
        int icon_x = cx + cw / 2 - WAVK_ICON_SIZE / 2;
        int icon_y = cy + 12;

        if (g->items[i].icon) {
            WavkRect dst = {icon_x, icon_y, WAVK_ICON_SIZE, WAVK_ICON_SIZE};
            wavk_bitmap_draw_scaled(fb, dst, g->items[i].icon);
        } else {
            /* Procedural icon — circle with letter */
            static const WavkColor icon_colors[] = {
                {0, 162, 232, 255},  /* blue - Terminal */
                {80, 200, 120, 255}, /* green - SSH */
                {255, 120, 80, 255}, /* orange - VoIP */
                {120, 180, 255, 255},/* light blue - Messages */
                {200, 100, 255, 255},/* purple - Network */
                {60, 160, 240, 255}, /* blue - Bluetooth */
                {240, 200, 80, 255}, /* yellow - Files */
                {160, 160, 170, 255},/* gray - Settings */
                {100, 220, 180, 255},/* teal - Contacts */
                {255, 100, 100, 255},/* red - Camera */
                {255, 220, 120, 255},/* gold - Clock */
                {140, 180, 220, 255},/* steel - About */
            };
            WavkColor ic = icon_colors[i % 12];
            wavk_draw_circle_fill(fb, icon_x + WAVK_ICON_SIZE / 2,
                                   icon_y + WAVK_ICON_SIZE / 2,
                                   WAVK_ICON_SIZE / 2, ic);
            /* First letter of label */
            if (g->font && g->items[i].label[0]) {
                char ltr[2] = {g->items[i].label[0], 0};
                WavkRect ltr_r = {icon_x, icon_y, WAVK_ICON_SIZE, WAVK_ICON_SIZE};
                wavk_font_draw_centered(fb, g->font, ltr_r, ltr, WAVK_COL_BG);
            }
        }

        /* Label below icon */
        WavkRect label_r = {cx + 2, icon_y + WAVK_ICON_SIZE + 4, cw - 4, 20};
        if (g->font)
            wavk_font_draw_centered(fb, g->font, label_r,
                                     g->items[i].label, WAVK_COL_TEXT);
    }
}

static bool grid_touch(WavkControl *self, WavkEvent ev)
{
    WavkGrid *g = (WavkGrid *)self;

    /* Scroll via mouse wheel / arrow keys */
    if (ev.type == WAVK_KEY_PRESS && (ev.key == KEY_UP || ev.key == KEY_DOWN)) {
        int ch = g->cell_h > 0 ? g->cell_h : (self->rect.h / 4);
        int total_rows = (g->count + g->cols - 1) / g->cols;
        int max_scroll = total_rows * ch - self->rect.h;
        if (max_scroll < 0) max_scroll = 0;
        g->scroll_offset += (ev.key == KEY_DOWN) ? ch : -ch;
        if (g->scroll_offset < 0) g->scroll_offset = 0;
        if (g->scroll_offset > max_scroll) g->scroll_offset = max_scroll;
        return true;
    }

    if (ev.type != WAVK_TOUCH_DOWN) return false;

    WavkRect r = self->rect;
    int cw = r.w / g->cols;
    int ch = g->cell_h > 0 ? g->cell_h : (r.h / 4);

    int col = (ev.x - r.x) / cw;
    int row = (ev.y - r.y + g->scroll_offset) / ch;
    int idx = row * g->cols + col;

    if (col >= 0 && col < g->cols && idx >= 0 && idx < g->count) {
        g->selected_idx = idx;
        int cmd = g->items[idx].cmd;

        /* Launch corresponding view — Nokia N8 app layout */
        switch (cmd) {
        /* Standard Nokia N8 apps */
        case CMD_APP_PHONE:       nav_push(VIEW_PHONE); break;
        case CMD_APP_CONTACTS:    nav_push(VIEW_CONTACTS); break;
        case CMD_APP_MESSAGING:   nav_push(VIEW_MESSAGING); break;
        case CMD_APP_MAIL:        nav_push(VIEW_MAIL); break;
        case CMD_APP_WEB:         nav_push(VIEW_WEB); break;
        case CMD_APP_CAMERA:      nav_push(VIEW_CAMERA); break;
        case CMD_APP_GALLERY:     nav_push(VIEW_GALLERY); break;
        case CMD_APP_MUSIC:       nav_push(VIEW_MUSIC); break;
        case CMD_APP_VIDEOS:      nav_push(VIEW_VIDEOS); break;
        case CMD_APP_MAPS:        nav_push(VIEW_MAPS); break;
        case CMD_APP_CALENDAR:    nav_push(VIEW_CALENDAR); break;
        case CMD_APP_CLOCK:       nav_push(VIEW_CLOCK); break;
        case CMD_APP_CALCULATOR:  nav_push(VIEW_CALCULATOR); break;
        case CMD_APP_NOTES:       nav_push(VIEW_NOTES); break;
        case CMD_APP_FILEMANAGER: nav_push(VIEW_FILEMANAGER); break;
        case CMD_APP_SETTINGS:    nav_push(VIEW_SETTINGS); break;
        case CMD_APP_BLUETOOTH:   nav_push(VIEW_BLUETOOTH); break;
        case CMD_APP_PROFILES:    nav_push(VIEW_PROFILES); break;
        case CMD_APP_LOG:         nav_push(VIEW_LOG); break;
        case CMD_APP_CONVERTER:   nav_push(VIEW_CONVERTER); break;
        case CMD_APP_RECORDER:    nav_push(VIEW_RECORDER); break;
        case CMD_APP_RADIO:       nav_push(VIEW_RADIO); break;
        case CMD_APP_ABOUT:       nav_push(VIEW_ABOUT); break;
        case CMD_APP_WEBBTOOLS:   nav_push(VIEW_WEBBTOOLS); break;
        case CMD_APP_SCRCPY:      nav_push(VIEW_SCRCPY); break;
        case CMD_APP_CLAUDE:      nav_push(VIEW_CLAUDE); break;
        /* Webb Tools sub-grid launches */
        case CMD_APP_TERMINAL:    nav_push(VIEW_TERMINAL); break;
        case CMD_APP_SSH:         nav_push(VIEW_TERMINAL); break;
        case CMD_APP_VOIP:
            wavk_notif_show(&g_srv->notification, "VoIP", "Starting webb_voip...", NULL, 2000);
            break;
        case CMD_APP_SCAN:
            wavk_notif_show(&g_srv->notification, "Scanner", "Starting webb_scan...", NULL, 2000);
            break;
        case CMD_APP_SNIFF:
            wavk_notif_show(&g_srv->notification, "Sniffer", "Starting webb_sniff...", NULL, 2000);
            break;
        case CMD_APP_NC:
            wavk_notif_show(&g_srv->notification, "Netcat", "Starting webb_nc...", NULL, 2000);
            break;
        case CMD_APP_ARP:
            wavk_notif_show(&g_srv->notification, "ARP Tools", "Starting webb_arp...", NULL, 2000);
            break;
        case CMD_APP_CRACK:
            wavk_notif_show(&g_srv->notification, "Cracker", "Starting webb_crack...", NULL, 2000);
            break;
        case CMD_APP_MITM:
            wavk_notif_show(&g_srv->notification, "MITM Proxy", "Starting webb_mitm...", NULL, 2000);
            break;
        case CMD_APP_WIFI:
            wavk_notif_show(&g_srv->notification, "WiFi Audit", "Starting webb_wifi...", NULL, 2000);
            break;
        case CMD_APP_EXPLOIT:
            wavk_notif_show(&g_srv->notification, "Exploit", "Starting webb_exploit...", NULL, 2000);
            break;
        }
        return true;
    }
    return false;
}

static void apps_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Applications");
    wavk_softkeys_set(&srv->softkeys, "Options", CMD_OPTIONS,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
    srv->navi_pane.base.visible = false;
}

static void apps_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * Terminal View — PTY + scrollback + VKB
 * ======================================================================== */

#define TERM_COLS     45
#define TERM_ROWS     20
#define TERM_SCROLLBACK 200

typedef struct {
    WavkControl base;
    int  pty_master;
    pid_t child_pid;
    char screen[TERM_SCROLLBACK][TERM_COLS + 1];
    int  screen_lines;
    int  cursor_row, cursor_col;
    int  scroll_top;      /* first visible line */
    WavkFont *font;
    bool pty_active;
} TermView;

static TermView g_term;

static void term_reset(TermView *t)
{
    memset(t->screen, 0, sizeof(t->screen));
    t->screen_lines = 0;
    t->cursor_row = 0;
    t->cursor_col = 0;
    t->scroll_top = 0;
}

static void term_newline(TermView *t)
{
    t->cursor_col = 0;
    t->cursor_row++;
    if (t->cursor_row >= TERM_SCROLLBACK)
        t->cursor_row = TERM_SCROLLBACK - 1;
    if (t->cursor_row >= t->screen_lines)
        t->screen_lines = t->cursor_row + 1;
    /* Auto-scroll to show cursor */
    if (t->cursor_row >= t->scroll_top + TERM_ROWS)
        t->scroll_top = t->cursor_row - TERM_ROWS + 1;
}

static void term_putchar(TermView *t, char c)
{
    if (c == '\n') {
        term_newline(t);
    } else if (c == '\r') {
        t->cursor_col = 0;
    } else if (c == '\b' || c == 127) {
        if (t->cursor_col > 0) t->cursor_col--;
    } else if (c == '\t') {
        t->cursor_col = (t->cursor_col + 8) & ~7;
        if (t->cursor_col >= TERM_COLS) term_newline(t);
    } else if (c >= 32) {
        if (t->cursor_col >= TERM_COLS) term_newline(t);
        t->screen[t->cursor_row][t->cursor_col] = c;
        t->cursor_col++;
    }
    /* ESC sequences: skip for now, just eat them */
}

static void term_process_output(TermView *t)
{
    if (!t->pty_active || t->pty_master < 0) return;

    char buf[1024];
    /* Non-blocking read from PTY */
    int flags = fcntl(t->pty_master, F_GETFL, 0);
    fcntl(t->pty_master, F_SETFL, flags | O_NONBLOCK);
    ssize_t n = read(t->pty_master, buf, sizeof(buf) - 1);
    fcntl(t->pty_master, F_SETFL, flags);

    if (n > 0) {
        /* Simple ESC sequence eater */
        int i = 0;
        while (i < n) {
            if (buf[i] == '\033') {
                i++;
                if (i < n && buf[i] == '[') {
                    i++;
                    while (i < n && buf[i] != 'm' && buf[i] != 'H' &&
                           buf[i] != 'J' && buf[i] != 'K' && buf[i] != 'A' &&
                           buf[i] != 'B' && buf[i] != 'C' && buf[i] != 'D' &&
                           buf[i] != 'h' && buf[i] != 'l' && buf[i] != 'r')
                        i++;
                    if (i < n) i++; /* skip final char */
                }
            } else {
                term_putchar(t, buf[i]);
                i++;
            }
        }
    } else if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        t->pty_active = false;
    }
}

static void term_send_input(TermView *t, const char *text)
{
    if (!t->pty_active || t->pty_master < 0) return;
    size_t len = strlen(text);
    if (len > 0) {
        (void)write(t->pty_master, text, len);
    }
}

static void term_start_shell(TermView *t)
{
#ifdef __linux__
    int master;
    pid_t pid = forkpty(&master, NULL, NULL, NULL);
    if (pid < 0) {
        fprintf(stderr, "[wavk] forkpty failed: %s\n", strerror(errno));
        return;
    }
    if (pid == 0) {
        /* Child */
        setenv("TERM", "dumb", 1);
        setenv("COLUMNS", "45", 1);
        setenv("LINES", "20", 1);
        setenv("PS1", "webb@n8:\\w# ", 1);
        char *shell = "/bin/bash";
        if (access(shell, X_OK) != 0) shell = "/bin/sh";
        execl(shell, shell, "--norc", "--noprofile", NULL);
        _exit(127);
    }
    t->pty_master = master;
    t->child_pid = pid;
    t->pty_active = true;
#endif
}

static void term_stop_shell(TermView *t)
{
    if (t->child_pid > 0) {
        kill(t->child_pid, SIGTERM);
        waitpid(t->child_pid, NULL, WNOHANG);
        t->child_pid = -1;
    }
    if (t->pty_master >= 0) {
        close(t->pty_master);
        t->pty_master = -1;
    }
    t->pty_active = false;
}

static void term_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    TermView *t = (TermView *)self;
    WavkRect r = self->rect;

    term_process_output(t);

    /* Terminal background */
    wavk_draw_rect(fb, r, WAVK_COL_BG);

    if (!t->font) return;

    int fh = wavk_font_height(t->font);
    if (fh <= 0) fh = 16;
    int fw = wavk_font_text_width(t->font, "M");
    if (fw <= 0) fw = 8;

    /* Draw visible lines */
    for (int i = 0; i < TERM_ROWS; i++) {
        int line_idx = t->scroll_top + i;
        if (line_idx < 0 || line_idx >= TERM_SCROLLBACK) continue;
        if (line_idx >= t->screen_lines && line_idx != t->cursor_row) continue;

        int y = r.y + 4 + i * fh;
        if (y + fh > r.y + r.h) break;

        char *line = t->screen[line_idx];
        if (line[0] || line_idx == t->cursor_row) {
            wavk_font_draw(fb, t->font, r.x + 4, y, line,
                            (WavkColor){0, 255, 100, 255}); /* green terminal text */
        }

        /* Cursor */
        if (line_idx == t->cursor_row) {
            int cx = r.x + 4 + t->cursor_col * fw;
            WavkRect cur = {cx, y, fw, fh};
            wavk_draw_rect(fb, cur, (WavkColor){0, 255, 100, 180});
        }
    }

    /* Scrollbar indicator */
    if (t->screen_lines > TERM_ROWS) {
        int bar_h = r.h * TERM_ROWS / t->screen_lines;
        if (bar_h < 10) bar_h = 10;
        int bar_y = r.y + (r.h - bar_h) * t->scroll_top /
                    (t->screen_lines - TERM_ROWS + 1);
        WavkRect sb = {r.x + r.w - 4, bar_y, 3, bar_h};
        wavk_draw_rect(fb, sb, WAVK_COL_SCROLL);
    }
}

static bool term_touch(WavkControl *self, WavkEvent ev)
{
    (void)self;
    if (ev.type == WAVK_TOUCH_DOWN) {
        /* Show VKB for text input */
        if (g_srv && !g_srv->vkb.visible) {
            wavk_vkb_show(&g_srv->vkb);
            g_srv->vkb.on_text = NULL; /* direct PTY input mode */
            g_srv->vkb.callback_ctx = &g_term;
        }
        return true;
    }
    return false;
}

/* VKB callback: send typed text to PTY */
static void term_vkb_callback(const char *buf, void *ctx)
{
    TermView *t = (TermView *)ctx;
    term_send_input(t, buf);
}

static void term_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Terminal");
    wavk_softkeys_set(&srv->softkeys, "VKB", CMD_OPTIONS,
                       "Back", CMD_BACK, "", CMD_NONE);

    if (!g_term.pty_active) {
        term_reset(&g_term);
        term_start_shell(&g_term);
    }

    /* Wire VKB to terminal */
    srv->vkb.on_text = term_vkb_callback;
    srv->vkb.callback_ctx = &g_term;
}

static void term_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_vkb_hide(&srv->vkb);
}

/* ========================================================================
 * Settings View — ListBox
 * ======================================================================== */

static void settings_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkListBox *lb = (WavkListBox *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    for (int i = 0; i < lb->count; i++) {
        int y = r.y + i * lb->item_height - lb->scroll_offset;
        if (y + lb->item_height < r.y || y > r.y + r.h) continue;

        WavkRect item_r = {r.x, y, r.w, lb->item_height};

        /* Selection highlight */
        if (i == lb->selected_idx) {
            WavkRect sel = wavk_rect_inset(item_r, 2, 2);
            wavk_draw_rect_round(fb, sel, 6, WAVK_COL_HIGHLIGHT_BG);
        }

        /* Icon circle */
        int icon_y = y + lb->item_height / 2;
        wavk_draw_circle_fill(fb, r.x + 32, icon_y, 16, WAVK_COL_HIGHLIGHT);

        /* Primary text */
        WavkRect txt_r = {r.x + 56, y + 8, r.w - 64, 24};
        if (lb->font_primary)
            wavk_font_draw(fb, lb->font_primary, txt_r.x, txt_r.y,
                            lb->items[i].primary, WAVK_COL_TEXT);

        /* Secondary text */
        if (lb->double_line && lb->font_secondary) {
            WavkRect sub_r = {r.x + 56, y + 32, r.w - 64, 20};
            wavk_font_draw(fb, lb->font_secondary, sub_r.x, sub_r.y,
                            lb->items[i].secondary, WAVK_COL_TEXT_DIM);
        }

        /* Separator */
        if (i < lb->count - 1)
            wavk_draw_hline(fb, r.x + 56, y + lb->item_height - 1,
                             r.w - 64, WAVK_COL_SEPARATOR);
    }
}

static bool settings_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) {
        lb->selected_idx = idx;
        int cmd = lb->items[idx].cmd;
        switch (cmd) {
        case CMD_SET_WIFI:
            wavk_notif_show(&g_srv->notification, "WiFi",
                             "wpa_supplicant on wlan0", NULL, 3000);
            break;
        case CMD_SET_BT:
            wavk_notif_show(&g_srv->notification, "Bluetooth",
                             g_srv->status_pane.bluetooth_on ?
                             "Bluetooth OFF" : "Bluetooth ON", NULL, 2000);
            g_srv->status_pane.bluetooth_on = !g_srv->status_pane.bluetooth_on;
            break;
        case CMD_SET_DISPLAY:
            wavk_notif_show(&g_srv->notification, "Display",
                             "360x640 nHD AMOLED", NULL, 2000);
            break;
        case CMD_SET_SOUND:
            nav_push(VIEW_PROFILES);
            break;
        case CMD_SET_SECURITY:
            wavk_notif_show(&g_srv->notification, "Security",
                             "LUKS AES-256-XTS + ASLR L2", NULL, 3000);
            break;
        case CMD_SET_DATE:
            nav_push(VIEW_CLOCK);
            break;
        case CMD_SET_LANGUAGE:
            wavk_notif_show(&g_srv->notification, "Language",
                             "English (UK)", NULL, 2000);
            break;
        case CMD_SET_ABOUT:
            nav_push(VIEW_ABOUT);
            break;
        }
        return true;
    }
    return false;
}

static void settings_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Settings");
    wavk_softkeys_set(&srv->softkeys, "Options", CMD_OPTIONS,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
    srv->navi_pane.base.visible = false;
}

static void settings_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * Files View — directory listing
 * ======================================================================== */

static char g_files_cwd[256] = "/";

static void files_populate(void)
{
    wavk_listbox_clear(&g_files_list);
    wavk_listbox_add(&g_files_list, "..", "Parent directory", NULL, 0);

    DIR *d = opendir(g_files_cwd);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", g_files_cwd, ent->d_name);
        struct stat st;
        char info[64] = "";
        if (stat(full, &st) == 0) {
            if (S_ISDIR(st.st_mode))
                snprintf(info, sizeof(info), "Directory");
            else
                snprintf(info, sizeof(info), "%ld bytes", (long)st.st_size);
        }
        wavk_listbox_add(&g_files_list, ent->d_name, info, NULL, 0);
    }
    closedir(d);
}

static void files_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    /* Reuse settings_draw — same ListBox rendering */
    settings_draw(self, fb, clip);
}

static bool files_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) {
        lb->selected_idx = idx;
        const char *name = lb->items[idx].primary;

        char newpath[512];
        if (strcmp(name, "..") == 0) {
            /* Go up */
            char *slash = strrchr(g_files_cwd, '/');
            if (slash && slash != g_files_cwd)
                *slash = '\0';
            else
                strcpy(g_files_cwd, "/");
        } else {
            if (strcmp(g_files_cwd, "/") == 0)
                snprintf(newpath, sizeof(newpath), "/%s", name);
            else
                snprintf(newpath, sizeof(newpath), "%s/%s", g_files_cwd, name);

            struct stat st;
            if (stat(newpath, &st) == 0 && S_ISDIR(st.st_mode))
                snprintf(g_files_cwd, sizeof(g_files_cwd), "%s", newpath);
        }
        files_populate();
        return true;
    }
    return false;
}

static void files_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Files");
    wavk_softkeys_set(&srv->softkeys, "Options", CMD_OPTIONS,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
    files_populate();
}

static void files_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * Clock View — full-screen digital clock
 * ======================================================================== */

static void clock_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    ClockView *cv = (ClockView *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char timebuf[6], datebuf[32];
    strftime(timebuf, sizeof(timebuf), "%H:%M", t);
    strftime(datebuf, sizeof(datebuf), "%A %d %B %Y", t);

    WavkRect time_r = {r.x, r.y + r.h / 3, r.w, 60};
    if (cv->font_big)
        wavk_font_draw_centered(fb, cv->font_big, time_r, timebuf, WAVK_COL_TEXT);

    WavkRect date_r = {r.x, time_r.y + 70, r.w, 30};
    if (cv->font_date)
        wavk_font_draw_centered(fb, cv->font_date, date_r, datebuf, WAVK_COL_TEXT_DIM);

    /* Seconds */
    char secbuf[4];
    snprintf(secbuf, sizeof(secbuf), ":%02d", t->tm_sec);
    WavkRect sec_r = {r.x, date_r.y + 40, r.w, 24};
    if (cv->font_date)
        wavk_font_draw_centered(fb, cv->font_date, sec_r, secbuf, WAVK_COL_HIGHLIGHT);
}

static bool clock_touch(WavkControl *self, WavkEvent ev)
{
    (void)self;
    if (ev.type == WAVK_TOUCH_DOWN) {
        nav_back();
        return true;
    }
    return false;
}

static void clock_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Clock");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
}

static void clock_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * About View — system info dialog
 * ======================================================================== */

static void about_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    AboutView *av = (AboutView *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Dialog-style popup in center */
    WavkRect box = wavk_rect_inset(r, 20, 40);
    wavk_draw_rect_round(fb, box, 12, WAVK_COL_POPUP_BG);
    wavk_draw_rect_round_outline(fb, box, 12, WAVK_COL_POPUP_BORDER, 1);

    /* Title */
    WavkRect title_r = {box.x, box.y + 12, box.w, 28};
    if (av->font_title)
        wavk_font_draw_centered(fb, av->font_title, title_r,
                                 "WebbOS v2.1", WAVK_COL_HIGHLIGHT);

    /* Info lines */
    static const char *info_lines[] = {
        "Nokia N8 RM-596",
        "ARM1176JZF-S @ 680MHz",
        "RAM: 256MB (93MB ARM)",
        "Display: 360x640 nHD AMOLED",
        "",
        "Kernel: Linux 6.12.123 LTS",
        "Shell: Bash 5.2.37",
        "SSH: OpenSSH 9.6p1",
        "BusyBox 1.36.1 (401 applets)",
        "",
        "Security: ASLR L2, Landlock",
        "Network: WiFi-only encrypted",
        "VoIP: SIP/SRTP E2E",
        "Messaging: X3DH + DR",
        "",
        "UI: Avkon/S60 adapted",
        "Build: 2026-12-19",
        NULL
    };

    int y = box.y + 48;
    for (int i = 0; info_lines[i]; i++) {
        if (av->font_body && info_lines[i][0]) {
            wavk_font_draw(fb, av->font_body, box.x + 16, y,
                            info_lines[i], WAVK_COL_TEXT);
        }
        y += 22;
        if (y > box.y + box.h - 10) break;
    }
}

static bool about_touch(WavkControl *self, WavkEvent ev)
{
    (void)self;
    if (ev.type == WAVK_TOUCH_DOWN) {
        nav_back();
        return true;
    }
    return false;
}

static void about_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "About");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
}

static void about_deactivate(WavkView *v, WavkServer *srv)
{
    (void)v; (void)srv;
}

/* ========================================================================
 * Phone — VoIP Dialer with Nokia T9 keypad
 * ======================================================================== */

static const char *dial_labels[] = {
    "1", "2\nABC", "3\nDEF",
    "4\nGHI", "5\nJKL", "6\nMNO",
    "7\nPQRS", "8\nTUV", "9\nWXYZ",
    "*", "0\n+", "#"
};

static void phone_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    PhoneView *pv = (PhoneView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Number display */
    WavkRect num_r = {r.x + 16, r.y + 10, r.w - 32, 50};
    wavk_draw_rect_round(fb, num_r, 8, (WavkColor){20, 25, 35, 255});
    if (pv->font_num) {
        const char *disp = pv->num_len > 0 ? pv->number : "Enter number";
        WavkColor c = pv->num_len > 0 ? WAVK_COL_TEXT : WAVK_COL_TEXT_DIM;
        WavkRect txt_r = {num_r.x + 8, num_r.y + 12, num_r.w - 16, 26};
        wavk_font_draw_centered(fb, pv->font_num, txt_r, disp, c);
    }
    if (pv->calling) {
        WavkRect call_r = {num_r.x, num_r.y + num_r.h + 4, num_r.w, 20};
        if (pv->font_key)
            wavk_font_draw_centered(fb, pv->font_key, call_r,
                "Calling via VoIP...", (WavkColor){60, 200, 60, 255});
    }

    /* 4x3 keypad */
    int pad_y = r.y + 80;
    int pad_h = r.h - 80 - 80;
    int cw = r.w / 3;
    int ch = pad_h / 4;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 3; col++) {
            int idx = row * 3 + col;
            WavkRect cell = {r.x + col * cw + 4, pad_y + row * ch + 4,
                             cw - 8, ch - 8};
            wavk_draw_rect_round(fb, cell, 6, (WavkColor){35, 40, 55, 255});
            if (pv->font_key) {
                WavkRect lbl_r = {cell.x, cell.y + cell.h/3, cell.w, cell.h/3};
                wavk_font_draw_centered(fb, pv->font_key, lbl_r,
                    dial_labels[idx], WAVK_COL_TEXT);
            }
        }
    }

    /* Call / End buttons */
    int btn_y = pad_y + pad_h + 4;
    int btn_h = 50;
    WavkRect call_btn = {r.x + 8, btn_y, r.w/2 - 12, btn_h};
    WavkRect end_btn = {r.x + r.w/2 + 4, btn_y, r.w/2 - 12, btn_h};
    wavk_draw_rect_round(fb, call_btn, 8, (WavkColor){30, 150, 30, 255});
    wavk_draw_rect_round(fb, end_btn, 8, (WavkColor){180, 30, 30, 255});
    if (pv->font_key) {
        WavkRect cl = {call_btn.x, call_btn.y + 14, call_btn.w, 22};
        WavkRect el = {end_btn.x, end_btn.y + 14, end_btn.w, 22};
        wavk_font_draw_centered(fb, pv->font_key, cl, "Call", WAVK_COL_TEXT);
        wavk_font_draw_centered(fb, pv->font_key, el, "End", WAVK_COL_TEXT);
    }
}

static bool phone_touch(WavkControl *self, WavkEvent ev)
{
    PhoneView *pv = (PhoneView *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    int pad_y = r.y + 80;
    int pad_h = r.h - 80 - 80;
    int cw = r.w / 3;
    int ch = pad_h / 4;

    /* Keypad area */
    if (ev.y >= pad_y && ev.y < pad_y + pad_h) {
        int col = (ev.x - r.x) / cw;
        int row = (ev.y - pad_y) / ch;
        if (col >= 0 && col < 3 && row >= 0 && row < 4) {
            int idx = row * 3 + col;
            const char *digits[] = {"1","2","3","4","5","6","7","8","9","*","0","#"};
            if (pv->num_len < 30) {
                strcat(pv->number, digits[idx]);
                pv->num_len++;
            }
            return true;
        }
    }

    /* Call button */
    int btn_y = pad_y + pad_h + 4;
    if (ev.y >= btn_y && ev.x < r.x + r.w/2) {
        if (pv->num_len > 0) {
            pv->calling = true;
            char cmd[128];
            snprintf(cmd, sizeof(cmd), "webb_voip %s &", pv->number);
            system(cmd);
            wavk_notif_show(&g_srv->notification, "Phone",
                "Calling via encrypted VoIP...", NULL, 3000);
        }
        return true;
    }
    /* End button */
    if (ev.y >= btn_y && ev.x >= r.x + r.w/2) {
        pv->calling = false;
        pv->number[0] = '\0';
        pv->num_len = 0;
        return true;
    }
    return false;
}

static void phone_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Phone");
    wavk_softkeys_set(&srv->softkeys, "Options", CMD_OPTIONS,
                       "Back", CMD_BACK, "", CMD_NONE);
}
static void phone_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Contacts — file-backed contact list
 * ======================================================================== */

static void contacts_load(void)
{
    g_contact_count = 0;
    FILE *f = fopen("/home/contacts.txt", "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f) && g_contact_count < MAX_CONTACTS) {
        line[strcspn(line, "\n")] = '\0';
        char *sep = strchr(line, ':');
        if (!sep) continue;
        *sep = '\0';
        snprintf(g_contacts[g_contact_count].name, 64, "%s", line);
        snprintf(g_contacts[g_contact_count].number, 32, "%s", sep + 1);
        g_contact_count++;
    }
    fclose(f);
}

static void contacts_populate(void)
{
    contacts_load();
    wavk_listbox_clear(&g_contacts_list);
    for (int i = 0; i < g_contact_count; i++)
        wavk_listbox_add(&g_contacts_list, g_contacts[i].name,
                          g_contacts[i].number, NULL, i);
    if (g_contact_count == 0)
        wavk_listbox_add(&g_contacts_list, "(No contacts)", "Add with Options", NULL, -1);
}

static void contacts_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    settings_draw(self, fb, clip);
}
static bool contacts_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count && idx < g_contact_count) {
        lb->selected_idx = idx;
        wavk_notif_show(&g_srv->notification, g_contacts[idx].name,
                         g_contacts[idx].number, NULL, 3000);
        return true;
    }
    return false;
}
static void contacts_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Contacts");
    wavk_softkeys_set(&srv->softkeys, "Options", CMD_OPTIONS,
                       "Back", CMD_BACK, "Call", CMD_SELECT);
    contacts_populate();
}
static void contacts_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Messaging — thread list with file-backed storage
 * ======================================================================== */

static void messaging_populate(void)
{
    g_msg_thread_count = 0;
    wavk_listbox_clear(&g_messaging_list);
    DIR *d = opendir("/home/messages");
    if (!d) {
        wavk_listbox_add(&g_messaging_list, "(No messages)", "Compose with Options", NULL, -1);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d)) && g_msg_thread_count < MAX_MSG_THREADS) {
        if (de->d_name[0] == '.') continue;
        char *dot = strrchr(de->d_name, '.');
        if (!dot || strcmp(dot, ".txt")) continue;
        MsgThread *mt = &g_msg_threads[g_msg_thread_count];
        *dot = '\0';
        snprintf(mt->contact, 64, "%s", de->d_name);
        *dot = '.';
        snprintf(mt->filepath, 256, "/home/messages/%s", de->d_name);
        FILE *f = fopen(mt->filepath, "r");
        if (f) {
            char line[128];
            mt->last_msg[0] = '\0';
            while (fgets(line, sizeof(line), f))
                snprintf(mt->last_msg, 128, "%s", line);
            mt->last_msg[strcspn(mt->last_msg, "\n")] = '\0';
            fclose(f);
        }
        wavk_listbox_add(&g_messaging_list, mt->contact, mt->last_msg, NULL,
                          g_msg_thread_count);
        g_msg_thread_count++;
    }
    closedir(d);
    if (g_msg_thread_count == 0)
        wavk_listbox_add(&g_messaging_list, "(No messages)", "Compose with Options", NULL, -1);
}

static void messaging_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool messaging_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count && idx < g_msg_thread_count) {
        lb->selected_idx = idx;
        wavk_notif_show(&g_srv->notification, g_msg_threads[idx].contact,
                         g_msg_threads[idx].last_msg, NULL, 3000);
        return true;
    }
    return false;
}
static void messaging_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Messaging");
    wavk_softkeys_set(&srv->softkeys, "New", CMD_OPTIONS,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
    messaging_populate();
}
static void messaging_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Calculator — full Nokia-style calculator
 * ======================================================================== */

static void calc_reset(void)
{
    g_calc.accumulator = 0;
    g_calc.operand = 0;
    g_calc.op = '\0';
    g_calc.new_input = true;
    snprintf(g_calc.display, sizeof(g_calc.display), "0");
}

static void calc_execute(void)
{
    double a = g_calc.accumulator, b = g_calc.operand;
    switch (g_calc.op) {
    case '+': g_calc.accumulator = a + b; break;
    case '-': g_calc.accumulator = a - b; break;
    case '*': g_calc.accumulator = a * b; break;
    case '/': g_calc.accumulator = (b != 0) ? a / b : 0; break;
    default:  g_calc.accumulator = b; break;
    }
    if (g_calc.accumulator == (double)(long long)g_calc.accumulator)
        snprintf(g_calc.display, sizeof(g_calc.display), "%lld",
                 (long long)g_calc.accumulator);
    else
        snprintf(g_calc.display, sizeof(g_calc.display), "%.8g",
                 g_calc.accumulator);
}

static const char *calc_btn_labels[] = {
    "C", "\xc2\xb1", "%", "\xc3\xb7",
    "7", "8", "9", "\xc3\x97",
    "4", "5", "6", "-",
    "1", "2", "3", "+",
    "0", "0", ".", "="
};

static void calc_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    CalcView *cv = (CalcView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Display */
    WavkRect disp_r = {r.x + 12, r.y + 8, r.w - 24, 60};
    wavk_draw_rect_round(fb, disp_r, 8, (WavkColor){15, 20, 30, 255});
    if (cv->font_display) {
        WavkRect txt_r = {disp_r.x + 8, disp_r.y + 16, disp_r.w - 16, 28};
        wavk_font_draw_right(fb, cv->font_display, txt_r, cv->display, WAVK_COL_TEXT);
    }

    /* 5x4 button grid */
    int grid_y = r.y + 78;
    int grid_h = r.h - 78 - 8;
    int cw = r.w / 4;
    int ch = grid_h / 5;
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 4; col++) {
            int idx = row * 4 + col;
            WavkRect cell = {r.x + col * cw + 3, grid_y + row * ch + 3,
                             cw - 6, ch - 6};
            WavkColor bg;
            if (row == 0)
                bg = (WavkColor){60, 40, 40, 255};
            else if (col == 3)
                bg = (WavkColor){30, 80, 160, 255};
            else
                bg = (WavkColor){35, 40, 55, 255};
            wavk_draw_rect_round(fb, cell, 6, bg);
            if (cv->font_key) {
                WavkRect lbl = {cell.x, cell.y + cell.h/3, cell.w, cell.h/3};
                wavk_font_draw_centered(fb, cv->font_key, lbl,
                    calc_btn_labels[idx], WAVK_COL_TEXT);
            }
        }
    }
}

static bool calc_touch(WavkControl *self, WavkEvent ev)
{
    CalcView *cv = (CalcView *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    int grid_y = r.y + 78;
    int grid_h = r.h - 78 - 8;
    int cw = r.w / 4;
    int ch = grid_h / 5;

    if (ev.y < grid_y) return false;
    int col = (ev.x - r.x) / cw;
    int row = (ev.y - grid_y) / ch;
    if (col < 0 || col > 3 || row < 0 || row > 4) return false;
    int idx = row * 4 + col;

    if (idx == 0) { calc_reset(); return true; }  /* C */
    if (idx == 3 || idx == 7 || idx == 11 || idx == 15) {
        /* Operator: ÷ × - + */
        cv->operand = atof(cv->display);
        if (cv->op) {
            cv->accumulator = cv->accumulator;
            calc_execute();
        } else {
            cv->accumulator = cv->operand;
        }
        const char ops[] = {'/','*','-','+'};
        int oi = (idx == 3) ? 0 : (idx == 7) ? 1 : (idx == 11) ? 2 : 3;
        cv->op = ops[oi];
        cv->new_input = true;
        snprintf(cv->display, sizeof(cv->display), "%.8g", cv->accumulator);
        return true;
    }
    if (idx == 19) { /* = */
        cv->operand = atof(cv->display);
        calc_execute();
        cv->op = '\0';
        cv->new_input = true;
        return true;
    }
    if (idx == 1) { /* ± */
        double v = atof(cv->display);
        v = -v;
        snprintf(cv->display, sizeof(cv->display), "%.8g", v);
        return true;
    }
    if (idx == 2) { /* % */
        double v = atof(cv->display);
        v = v / 100.0;
        snprintf(cv->display, sizeof(cv->display), "%.8g", v);
        return true;
    }
    if (idx == 18) { /* . */
        if (!strchr(cv->display, '.')) strcat(cv->display, ".");
        cv->new_input = false;
        return true;
    }
    /* Digit 0-9 */
    char d = '\0';
    if (idx >= 4 && idx <= 6)  d = "789"[col];
    else if (idx >= 8 && idx <= 10)  d = "456"[col];
    else if (idx >= 12 && idx <= 14) d = "123"[col];
    else if (idx == 16 || idx == 17) d = '0';
    if (d) {
        if (cv->new_input) {
            cv->display[0] = d;
            cv->display[1] = '\0';
            cv->new_input = false;
        } else {
            int len = strlen(cv->display);
            if (len < 15) { cv->display[len] = d; cv->display[len+1] = '\0'; }
        }
        return true;
    }
    return false;
}

static void calc_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Calculator");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
    calc_reset();
}
static void calc_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Calendar — month view
 * ======================================================================== */

static int days_in_month(int y, int m)
{
    static const int dm[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int d = dm[m - 1];
    if (m == 2 && ((y%4==0 && y%100!=0) || y%400==0)) d = 29;
    return d;
}

static int day_of_week(int y, int m, int d)
{
    struct tm t = {0};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d;
    mktime(&t);
    return t.tm_wday;
}

static void calendar_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    CalendarView *cv = (CalendarView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    static const char *months[] = {
        "January","February","March","April","May","June",
        "July","August","September","October","November","December"
    };

    /* Month/year header */
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "< %s %d >", months[cv->month - 1], cv->year);
    WavkRect hdr_r = {r.x, r.y + 4, r.w, 32};
    if (cv->font_title)
        wavk_font_draw_centered(fb, cv->font_title, hdr_r, hdr, WAVK_COL_HIGHLIGHT);

    /* Day-of-week headers */
    static const char *dow[] = {"Mo","Tu","We","Th","Fr","Sa","Su"};
    int cw = r.w / 7;
    int hdr_y = r.y + 40;
    for (int i = 0; i < 7; i++) {
        WavkRect dr = {r.x + i * cw, hdr_y, cw, 20};
        if (cv->font_small)
            wavk_font_draw_centered(fb, cv->font_small, dr, dow[i], WAVK_COL_TEXT_DIM);
    }

    /* Day grid */
    int first_dow = day_of_week(cv->year, cv->month, 1);
    int start = (first_dow + 6) % 7;
    int dm = days_in_month(cv->year, cv->month);
    int ch = 32;
    int gy = hdr_y + 24;

    time_t now = time(NULL);
    struct tm *today = localtime(&now);
    int today_d = today->tm_mday;
    int today_m = today->tm_mon + 1;
    int today_y = today->tm_year + 1900;

    for (int d = 1; d <= dm; d++) {
        int pos = start + d - 1;
        int col = pos % 7;
        int row = pos / 7;
        WavkRect cell = {r.x + col * cw + 2, gy + row * ch + 2, cw - 4, ch - 4};

        bool is_today = (d == today_d && cv->month == today_m && cv->year == today_y);
        if (is_today)
            wavk_draw_rect_round(fb, cell, 4, WAVK_COL_HIGHLIGHT);

        char ds[4];
        snprintf(ds, sizeof(ds), "%d", d);
        WavkRect txt_r = {cell.x, cell.y + 6, cell.w, 20};
        WavkColor tc = is_today ? WAVK_COL_TEXT : WAVK_COL_TEXT;
        if (col >= 5) tc = (WavkColor){180, 80, 80, 255};
        if (cv->font_day)
            wavk_font_draw_centered(fb, cv->font_day, txt_r, ds, tc);
    }
}

static bool calendar_touch(WavkControl *self, WavkEvent ev)
{
    CalendarView *cv = (CalendarView *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    /* Navigation arrows */
    if (ev.y < r.y + 36) {
        if (ev.x < r.x + r.w / 3) {
            cv->month--;
            if (cv->month < 1) { cv->month = 12; cv->year--; }
        } else if (ev.x > r.x + 2 * r.w / 3) {
            cv->month++;
            if (cv->month > 12) { cv->month = 1; cv->year++; }
        }
        return true;
    }
    return false;
}

static void calendar_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Calendar");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    g_calendar.year = t->tm_year + 1900;
    g_calendar.month = t->tm_mon + 1;
    g_calendar.day = t->tm_mday;
}
static void calendar_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Notes — text notepad with file storage
 * ======================================================================== */

static void notes_populate(void)
{
    wavk_listbox_clear(&g_notes_list);
    DIR *d = opendir("/home/notes");
    if (!d) {
        wavk_listbox_add(&g_notes_list, "(No notes)", "Create with Options", NULL, -1);
        return;
    }
    struct dirent *de;
    int count = 0;
    while ((de = readdir(d)) && count < 32) {
        if (de->d_name[0] == '.') continue;
        char *dot = strrchr(de->d_name, '.');
        if (!dot || strcmp(dot, ".txt")) continue;
        char path[256], preview[128];
        snprintf(path, sizeof(path), "/home/notes/%s", de->d_name);
        FILE *f = fopen(path, "r");
        preview[0] = '\0';
        if (f) { fgets(preview, sizeof(preview), f); fclose(f); }
        preview[strcspn(preview, "\n")] = '\0';
        *dot = '\0';
        wavk_listbox_add(&g_notes_list, de->d_name, preview, NULL, count);
        *dot = '.';
        count++;
    }
    closedir(d);
    if (count == 0)
        wavk_listbox_add(&g_notes_list, "(No notes)", "Create with Options", NULL, -1);
}

static void notes_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool notes_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) { lb->selected_idx = idx; return true; }
    return false;
}
static void notes_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Notes");
    wavk_softkeys_set(&srv->softkeys, "New", CMD_OPTIONS,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
    notes_populate();
}
static void notes_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Gallery — image file browser
 * ======================================================================== */

static void gallery_populate(void)
{
    wavk_listbox_clear(&g_gallery_list);
    DIR *d = opendir("/home/images");
    if (!d) {
        wavk_listbox_add(&g_gallery_list, "(No images)", "Copy images to /home/images/", NULL, -1);
        return;
    }
    struct dirent *de;
    int count = 0;
    while ((de = readdir(d)) && count < 64) {
        if (de->d_name[0] == '.') continue;
        char path[256], info[64];
        snprintf(path, sizeof(path), "/home/images/%s", de->d_name);
        struct stat st;
        if (stat(path, &st) == 0) {
            snprintf(info, sizeof(info), "%ld KB", (long)(st.st_size / 1024));
            wavk_listbox_add(&g_gallery_list, de->d_name, info, NULL, count++);
        }
    }
    closedir(d);
    if (count == 0)
        wavk_listbox_add(&g_gallery_list, "(No images)", "Copy images to /home/images/", NULL, -1);
}

static void gallery_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool gallery_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) { lb->selected_idx = idx; return true; }
    return false;
}
static void gallery_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Gallery");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "View", CMD_SELECT);
    gallery_populate();
}
static void gallery_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Music — audio file browser
 * ======================================================================== */

static void music_populate(void)
{
    wavk_listbox_clear(&g_music_list);
    const char *dirs[] = {"/home/music", "/media", NULL};
    int count = 0;
    for (int di = 0; dirs[di] && count < 64; di++) {
        DIR *d = opendir(dirs[di]);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d)) && count < 64) {
            if (de->d_name[0] == '.') continue;
            const char *ext = strrchr(de->d_name, '.');
            if (!ext) continue;
            if (strcasecmp(ext, ".mp3") && strcasecmp(ext, ".wav") &&
                strcasecmp(ext, ".ogg") && strcasecmp(ext, ".flac")) continue;
            char path[256], info[64];
            snprintf(path, sizeof(path), "%s/%s", dirs[di], de->d_name);
            struct stat st;
            if (stat(path, &st) == 0) {
                snprintf(info, sizeof(info), "%ld KB", (long)(st.st_size / 1024));
                wavk_listbox_add(&g_music_list, de->d_name, info, NULL, count++);
            }
        }
        closedir(d);
    }
    if (count == 0)
        wavk_listbox_add(&g_music_list, "(No music)", "Copy audio to /home/music/", NULL, -1);
}

static void music_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool music_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) { lb->selected_idx = idx; return true; }
    return false;
}
static void music_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Music");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "Play", CMD_SELECT);
    music_populate();
}
static void music_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Profiles — Nokia sound profiles
 * ======================================================================== */

static void profiles_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    ProfilesView *pv = (ProfilesView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    WavkRect title_r = {r.x, r.y + 8, r.w, 28};
    if (pv->font_title)
        wavk_font_draw_centered(fb, pv->font_title, title_r,
            "Sound Profiles", WAVK_COL_HIGHLIGHT);

    for (int i = 0; i < 5; i++) {
        int iy = r.y + 48 + i * 72;
        WavkRect item = {r.x + 16, iy, r.w - 32, 60};
        WavkColor bg = (i == pv->active_profile) ?
            (WavkColor){30, 80, 160, 220} : (WavkColor){25, 30, 42, 255};
        wavk_draw_rect_round(fb, item, 8, bg);

        if (pv->font_title)
            wavk_font_draw(fb, pv->font_title, item.x + 12, item.y + 8,
                           g_profile_names[i], WAVK_COL_TEXT);

        const char *desc[] = {
            "All sounds on", "Vibrate only", "Beep + vibrate",
            "Max volume", "WiFi disabled"
        };
        if (pv->font_item)
            wavk_font_draw(fb, pv->font_item, item.x + 12, item.y + 32,
                           desc[i], WAVK_COL_TEXT_DIM);

        if (i == pv->active_profile) {
            WavkRect chk_r = {item.x + item.w - 30, item.y + 20, 20, 20};
            wavk_draw_rect(fb, chk_r, (WavkColor){60, 200, 60, 255});
        }
    }
}

static bool profiles_touch(WavkControl *self, WavkEvent ev)
{
    ProfilesView *pv = (ProfilesView *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    for (int i = 0; i < 5; i++) {
        int iy = r.y + 48 + i * 72;
        if (ev.y >= iy && ev.y < iy + 60) {
            pv->active_profile = i;
            wavk_notif_show(&g_srv->notification, "Profiles",
                g_profile_names[i], NULL, 2000);
            return true;
        }
    }
    return false;
}

static void profiles_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Profiles");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
}
static void profiles_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Log — system activity viewer
 * ======================================================================== */

static void log_populate(void)
{
    wavk_listbox_clear(&g_log_list);
    FILE *f = popen("dmesg 2>/dev/null | tail -30", "r");
    if (!f) {
        wavk_listbox_add(&g_log_list, "(No logs)", "", NULL, -1);
        return;
    }
    char line[256];
    int count = 0;
    while (fgets(line, sizeof(line), f) && count < 30) {
        line[strcspn(line, "\n")] = '\0';
        if (strlen(line) < 2) continue;
        char *bracket = strchr(line, ']');
        if (bracket) {
            char ts[32];
            int tlen = (int)(bracket - line + 1);
            if (tlen > 30) tlen = 30;
            snprintf(ts, sizeof(ts), "%.*s", tlen, line);
            wavk_listbox_add(&g_log_list, bracket + 2, ts, NULL, count);
        } else {
            wavk_listbox_add(&g_log_list, line, "", NULL, count);
        }
        count++;
    }
    pclose(f);
    if (count == 0)
        wavk_listbox_add(&g_log_list, "(No logs)", "", NULL, -1);
}

static void log_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool log_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) { lb->selected_idx = idx; return true; }
    return false;
}
static void log_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Log");
    wavk_softkeys_set(&srv->softkeys, "Refresh", CMD_OPTIONS,
                       "Back", CMD_BACK, "", CMD_NONE);
    log_populate();
}
static void log_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Converter — unit converter (Length, Weight, Temperature)
 * ======================================================================== */

static void converter_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    ConverterView *cv = (ConverterView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    static const char *cats[] = {"Length", "Weight", "Temperature"};
    WavkRect title_r = {r.x, r.y + 8, r.w, 28};
    if (cv->font_title)
        wavk_font_draw_centered(fb, cv->font_title, title_r, cats[cv->category],
                                 WAVK_COL_HIGHLIGHT);

    /* Category tabs */
    int tw = r.w / 3;
    for (int i = 0; i < 3; i++) {
        WavkRect tab = {r.x + i * tw + 2, r.y + 40, tw - 4, 30};
        WavkColor bg = (i == cv->category) ?
            (WavkColor){30, 80, 160, 220} : (WavkColor){30, 35, 48, 255};
        wavk_draw_rect_round(fb, tab, 4, bg);
        if (cv->font_val) {
            WavkRect tl = {tab.x, tab.y + 6, tab.w, 18};
            wavk_font_draw_centered(fb, cv->font_val, tl, cats[i], WAVK_COL_TEXT);
        }
    }

    /* Input */
    WavkRect inp_r = {r.x + 16, r.y + 84, r.w - 32, 40};
    wavk_draw_rect_round(fb, inp_r, 6, (WavkColor){20, 25, 35, 255});
    if (cv->font_val)
        wavk_font_draw(fb, cv->font_val, inp_r.x + 8, inp_r.y + 10,
                        cv->input_str, WAVK_COL_TEXT);

    /* Conversion results */
    double v = cv->input_val;
    char res[4][64];
    int nres = 0;
    switch (cv->category) {
    case 0:
        snprintf(res[0], 64, "%.3f km = %.3f mi", v, v * 0.621371);
        snprintf(res[1], 64, "%.2f m = %.2f ft", v, v * 3.28084);
        snprintf(res[2], 64, "%.1f cm = %.1f in", v, v * 0.393701);
        nres = 3;
        break;
    case 1:
        snprintf(res[0], 64, "%.2f kg = %.2f lb", v, v * 2.20462);
        snprintf(res[1], 64, "%.1f g = %.1f oz", v, v * 0.035274);
        nres = 2;
        break;
    case 2:
        snprintf(res[0], 64, "%.1f C = %.1f F", v, v*9.0/5.0+32);
        snprintf(res[1], 64, "%.1f F = %.1f C", v, (v-32)*5.0/9.0);
        nres = 2;
        break;
    }
    for (int i = 0; i < nres; i++) {
        WavkRect rr = {r.x + 16, r.y + 140 + i * 36, r.w - 32, 28};
        wavk_draw_rect_round(fb, rr, 4, (WavkColor){25, 30, 42, 255});
        if (cv->font_val)
            wavk_font_draw(fb, cv->font_val, rr.x + 8, rr.y + 5,
                            res[i], WAVK_COL_TEXT);
    }
}

static bool converter_touch(WavkControl *self, WavkEvent ev)
{
    ConverterView *cv = (ConverterView *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;

    /* Category tabs */
    if (ev.y >= r.y + 40 && ev.y < r.y + 70) {
        int tw = r.w / 3;
        int idx = (ev.x - r.x) / tw;
        if (idx >= 0 && idx < 3) { cv->category = idx; return true; }
    }
    return false;
}

static void converter_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Converter");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
    g_converter.category = 0;
    g_converter.input_val = 1.0;
    snprintf(g_converter.input_str, sizeof(g_converter.input_str), "1.0");
}
static void converter_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Bluetooth settings
 * ======================================================================== */

static void bt_populate(void)
{
    wavk_listbox_clear(&g_bt_list);
    wavk_listbox_add(&g_bt_list, "Bluetooth", "Off", NULL, 0);
    wavk_listbox_add(&g_bt_list, "Discoverable", "No", NULL, 1);
    wavk_listbox_add(&g_bt_list, "Device Name", "Webb-N8", NULL, 2);
    wavk_listbox_add(&g_bt_list, "Scan Devices", "Requires hardware", NULL, 3);
}

static void bt_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{ settings_draw(self, fb, clip); }
static bool bt_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int idx = (ev.y - r.y + lb->scroll_offset) / lb->item_height;
    if (idx >= 0 && idx < lb->count) {
        lb->selected_idx = idx;
        if (idx == 0)
            wavk_notif_show(&g_srv->notification, "Bluetooth", "Toggled", NULL, 1500);
        return true;
    }
    return false;
}
static void bt_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Bluetooth");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "", CMD_NONE);
    bt_populate();
}
static void bt_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Camera — viewfinder-style UI (12MP Carl Zeiss)
 * ======================================================================== */

static void camera_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Viewfinder grid (rule of thirds) */
    WavkColor grid_c = {40, 50, 60, 100};
    wavk_draw_vline(fb, r.x + r.w / 3, r.y, r.h, grid_c);
    wavk_draw_vline(fb, r.x + 2 * r.w / 3, r.y, r.h, grid_c);
    wavk_draw_hline(fb, r.x, r.y + r.h / 3, r.w, grid_c);
    wavk_draw_hline(fb, r.x, r.y + 2 * r.h / 3, r.w, grid_c);

    /* Focus square */
    WavkRect focus = {r.x + r.w/2 - 40, r.y + r.h/2 - 40, 80, 80};
    wavk_draw_rect_outline(fb, focus, WAVK_COL_HIGHLIGHT, 2);

    /* Camera info overlay */
    if (sv->font_body) {
        wavk_font_draw(fb, sv->font_body, r.x + 10, r.y + 10,
                        "12MP Carl Zeiss Tessar", (WavkColor){255, 255, 255, 180});
        wavk_font_draw(fb, sv->font_body, r.x + 10, r.y + 30,
                        "1080p HD Video", (WavkColor){255, 255, 255, 120});
    }

    /* Center message */
    if (sv->font_title) {
        WavkRect cr = {r.x, r.y + r.h / 2 - 10, r.w, 24};
        wavk_font_draw_centered(fb, sv->font_title, cr,
                                 "Connect hardware", WAVK_COL_TEXT_DIM);
    }

    /* Bottom bar: capture button */
    int btn_y = r.y + r.h - 60;
    wavk_draw_rect(fb, (WavkRect){r.x, btn_y, r.w, 60}, (WavkColor){0, 0, 0, 180});
    int bcx = r.x + r.w / 2;
    wavk_draw_circle(fb, bcx, btn_y + 30, 22, WAVK_COL_TEXT);
    wavk_draw_circle(fb, bcx, btn_y + 30, 20, WAVK_COL_TEXT);
    wavk_draw_circle_fill(fb, bcx, btn_y + 30, 17, (WavkColor){200, 200, 200, 255});
}

/* ========================================================================
 * Maps — compass and GPS status
 * ======================================================================== */

static void maps_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    /* Dark map background with grid */
    WavkColor bg_top = {20, 30, 40, 255};
    WavkColor bg_bot = {10, 15, 25, 255};
    wavk_draw_gradient_v(fb, r, bg_top, bg_bot);

    WavkColor grid_c = {30, 40, 55, 255};
    for (int x = r.x; x < r.x + r.w; x += 40)
        wavk_draw_vline(fb, x, r.y, r.h, grid_c);
    for (int y = r.y; y < r.y + r.h; y += 40)
        wavk_draw_hline(fb, r.x, y, r.w, grid_c);

    /* Compass */
    int ccx = r.x + r.w / 2, ccy = r.y + r.h / 3;
    wavk_draw_circle(fb, ccx, ccy, 40, WAVK_COL_HIGHLIGHT);
    wavk_draw_circle(fb, ccx, ccy, 41, WAVK_COL_HIGHLIGHT);
    /* N pointer (red) */
    for (int d = 4; d < 36; d++) {
        wavk_draw_pixel(fb, ccx, ccy - d, (WavkColor){255, 60, 60, 255});
        wavk_draw_pixel(fb, ccx + 1, ccy - d, (WavkColor){255, 60, 60, 255});
    }
    /* S pointer */
    for (int d = 4; d < 36; d++)
        wavk_draw_pixel(fb, ccx, ccy + d, WAVK_COL_TEXT_DIM);

    if (sv->font_body) {
        WavkRect nr = {ccx - 8, ccy - 50, 16, 14};
        wavk_font_draw_centered(fb, sv->font_body, nr, "N", (WavkColor){255, 60, 60, 255});
    }

    if (sv->font_title) {
        WavkRect tr = {r.x, r.y + 2 * r.h / 3, r.w, 24};
        wavk_font_draw_centered(fb, sv->font_title, tr, "GPS initializing...", WAVK_COL_TEXT_DIM);
    }
    if (sv->font_body) {
        WavkRect cr = {r.x, r.y + 2 * r.h / 3 + 32, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, cr, "Searching for satellites", WAVK_COL_TEXT_DIM);
    }
}

/* ========================================================================
 * FM Radio — frequency display and tune buttons
 * ======================================================================== */

static float g_radio_freq = 87.5f;

static void radio_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* FM label */
    if (sv->font_body) {
        WavkRect fm = {r.x, r.y + 10, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, fm, "FM Radio", WAVK_COL_HIGHLIGHT);
    }

    /* Frequency display */
    char freq_str[16];
    snprintf(freq_str, sizeof(freq_str), "%.1f MHz", g_radio_freq);
    WavkRect freq_bg = {r.x + 20, r.y + 40, r.w - 40, 80};
    wavk_draw_rect_round(fb, freq_bg, 10, WAVK_COL_BG_PANE);
    wavk_draw_rect_round_outline(fb, freq_bg, 10, WAVK_COL_HIGHLIGHT, 1);
    if (sv->font_title)
        wavk_font_draw_centered(fb, sv->font_title, freq_bg, freq_str, WAVK_COL_TEXT);

    /* Frequency slider */
    int slider_y = r.y + 150;
    wavk_draw_hline(fb, r.x + 30, slider_y, r.w - 60, WAVK_COL_TEXT_DIM);
    for (int f = 88; f <= 108; f += 2) {
        int sx = r.x + 30 + (f - 88) * (r.w - 60) / 20;
        wavk_draw_vline(fb, sx, slider_y - 4, 8, WAVK_COL_TEXT_DIM);
    }
    int pos_x = r.x + 30 + (int)((g_radio_freq - 87.5f) * (r.w - 60) / 20.5f);
    wavk_draw_circle_fill(fb, pos_x, slider_y, 8, WAVK_COL_HIGHLIGHT);

    /* Tune buttons */
    int btn_y = r.y + 190;
    int btn_w = 80, btn_h = 40;
    WavkRect down = {r.x + r.w / 4 - btn_w / 2, btn_y, btn_w, btn_h};
    wavk_draw_rect_round(fb, down, 6, WAVK_COL_BG_LIST);
    WavkRect up = {r.x + 3 * r.w / 4 - btn_w / 2, btn_y, btn_w, btn_h};
    wavk_draw_rect_round(fb, up, 6, WAVK_COL_BG_LIST);
    if (sv->font_body) {
        wavk_font_draw_centered(fb, sv->font_body, down, "< Tune", WAVK_COL_TEXT);
        wavk_font_draw_centered(fb, sv->font_body, up, "Tune >", WAVK_COL_TEXT);
    }

    if (sv->font_body) {
        WavkRect st = {r.x, btn_y + 60, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, st, "Requires FM hardware", WAVK_COL_TEXT_DIM);
        WavkRect st2 = {r.x, btn_y + 85, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, st2, "Connect headphones as antenna", WAVK_COL_TEXT_DIM);
    }
}

static bool radio_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int btn_y = r.y + 190;
    if (ev.y >= btn_y && ev.y < btn_y + 40) {
        if (ev.x < r.x + r.w / 2) {
            g_radio_freq -= 0.1f;
            if (g_radio_freq < 87.5f) g_radio_freq = 87.5f;
        } else {
            g_radio_freq += 0.1f;
            if (g_radio_freq > 108.0f) g_radio_freq = 108.0f;
        }
        return true;
    }
    return false;
}

/* ========================================================================
 * Web — browser UI with URL bar
 * ======================================================================== */

static void web_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* URL bar */
    WavkRect bar = {r.x + 8, r.y + 8, r.w - 16, 36};
    wavk_draw_rect_round(fb, bar, 6, WAVK_COL_BG_LIST);
    wavk_draw_rect_round_outline(fb, bar, 6, WAVK_COL_SEPARATOR, 1);
    if (sv->font_body)
        wavk_font_draw(fb, sv->font_body, bar.x + 10, bar.y + 10,
                        "https://", WAVK_COL_TEXT_DIM);

    /* Page area */
    WavkRect page = {r.x + 8, r.y + 52, r.w - 16, r.h - 60};
    wavk_draw_rect_round(fb, page, 8, WAVK_COL_POPUP_BG);

    if (sv->font_title) {
        WavkRect tr = {page.x, page.y + page.h / 3, page.w, 30};
        wavk_font_draw_centered(fb, sv->font_title, tr, "Web Browser", WAVK_COL_HIGHLIGHT);
    }
    if (sv->font_body) {
        WavkRect lr = {page.x, page.y + page.h / 3 + 40, page.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, lr, "WiFi connection required", WAVK_COL_TEXT_DIM);
        WavkRect lr2 = {page.x, page.y + page.h / 3 + 65, page.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, lr2, "Connect to network in Settings", WAVK_COL_TEXT_DIM);
    }
}

/* ========================================================================
 * Mail — inbox-style UI
 * ======================================================================== */

static void mail_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Inbox header */
    WavkRect hdr = {r.x, r.y, r.w, 44};
    wavk_draw_rect(fb, hdr, WAVK_COL_BG_PANE);
    if (sv->font_title)
        wavk_font_draw_centered(fb, sv->font_title, hdr, "Inbox (0)", WAVK_COL_TEXT);
    wavk_draw_hline(fb, r.x, r.y + 44, r.w, WAVK_COL_SEPARATOR);

    /* Empty inbox illustration */
    int ey = r.y + r.h / 3;
    /* Envelope outline */
    WavkRect env = {r.x + r.w/2 - 30, ey, 60, 40};
    wavk_draw_rect_round(fb, env, 4, WAVK_COL_BG_LIST);
    wavk_draw_rect_round_outline(fb, env, 4, WAVK_COL_TEXT_DIM, 1);
    /* V-flap */
    for (int i = 0; i < 30; i++) {
        wavk_draw_pixel(fb, env.x + i, ey + i * 20 / 30, WAVK_COL_TEXT_DIM);
        wavk_draw_pixel(fb, env.x + 60 - i, ey + i * 20 / 30, WAVK_COL_TEXT_DIM);
    }

    if (sv->font_body) {
        WavkRect t1 = {r.x, ey + 60, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, t1, "No email accounts", WAVK_COL_TEXT_DIM);
        WavkRect t2 = {r.x, ey + 85, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, t2, "Configure in Settings > Mail", WAVK_COL_TEXT_DIM);
        WavkRect t3 = {r.x, ey + 110, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, t3, "WiFi required for IMAP/SMTP", WAVK_COL_TEXT_DIM);
    }
}

/* ========================================================================
 * Recorder — voice recorder with controls
 * ======================================================================== */

static void recorder_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Microphone icon */
    int mcx = r.x + r.w / 2, mcy = r.y + r.h / 3;
    wavk_draw_rect_round(fb, (WavkRect){mcx - 12, mcy - 30, 24, 40}, 12,
                          (WavkColor){60, 80, 120, 255});
    wavk_draw_vline(fb, mcx, mcy + 12, 20, WAVK_COL_TEXT_DIM);
    wavk_draw_hline(fb, mcx - 15, mcy + 32, 30, WAVK_COL_TEXT_DIM);
    for (int a = 0; a < 180; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        wavk_draw_pixel(fb, mcx + (int)(20 * cosf(rad)),
                         mcy + 10 - (int)(20 * sinf(rad)), WAVK_COL_TEXT_DIM);
    }

    /* Record / Stop / Play buttons */
    int btn_y = r.y + 2 * r.h / 3;
    int btn_w = 70, btn_h = 40, gap = 20;
    int total = 3 * btn_w + 2 * gap;
    int start_x = r.x + (r.w - total) / 2;

    /* Record (red) */
    WavkRect rec = {start_x, btn_y, btn_w, btn_h};
    wavk_draw_rect_round(fb, rec, 6, (WavkColor){180, 40, 40, 255});
    wavk_draw_circle_fill(fb, start_x + btn_w/2, btn_y + btn_h/2, 10,
                           (WavkColor){255, 60, 60, 255});

    /* Stop */
    WavkRect stp = {start_x + btn_w + gap, btn_y, btn_w, btn_h};
    wavk_draw_rect_round(fb, stp, 6, WAVK_COL_BG_LIST);
    wavk_draw_rect(fb, (WavkRect){stp.x + btn_w/2 - 8, stp.y + btn_h/2 - 8, 16, 16}, WAVK_COL_TEXT);

    /* Play */
    WavkRect ply = {start_x + 2 * (btn_w + gap), btn_y, btn_w, btn_h};
    wavk_draw_rect_round(fb, ply, 6, WAVK_COL_BG_LIST);
    for (int i = 0; i < 12; i++)
        wavk_draw_vline(fb, ply.x + btn_w / 2 - 6 + i, ply.y + btn_h / 2 - i/2, i, WAVK_COL_TEXT);

    if (sv->font_title) {
        WavkRect tr = {r.x, btn_y + 60, r.w, 24};
        wavk_font_draw_centered(fb, sv->font_title, tr, "Voice Recorder", WAVK_COL_TEXT_DIM);
    }
    if (sv->font_body) {
        WavkRect lr = {r.x, btn_y + 90, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, lr, "Requires audio hardware", WAVK_COL_TEXT_DIM);
    }
}

/* ========================================================================
 * Videos — video player placeholder
 * ======================================================================== */

static void videos_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Widescreen black area */
    WavkRect screen = {r.x + 10, r.y + 10, r.w - 20, (r.w - 20) * 9 / 16};
    wavk_draw_rect(fb, screen, (WavkColor){5, 5, 5, 255});
    wavk_draw_rect_outline(fb, screen, WAVK_COL_SEPARATOR, 1);

    /* Play triangle centered */
    int pcx = screen.x + screen.w / 2, pcy = screen.y + screen.h / 2;
    wavk_draw_circle_fill(fb, pcx, pcy, 25, (WavkColor){255, 255, 255, 60});
    for (int i = 0; i < 15; i++)
        wavk_draw_vline(fb, pcx - 6 + i, pcy - i, 2 * i, WAVK_COL_TEXT);

    /* Progress bar */
    int bar_y = screen.y + screen.h + 10;
    wavk_draw_hline(fb, r.x + 20, bar_y, r.w - 40, WAVK_COL_SEPARATOR);
    wavk_draw_circle_fill(fb, r.x + 20, bar_y, 4, WAVK_COL_HIGHLIGHT);
    if (sv->font_body) {
        wavk_font_draw(fb, sv->font_body, r.x + 10, bar_y + 8,
                        "00:00", WAVK_COL_TEXT_DIM);
        WavkRect dur = {r.x, bar_y + 8, r.w - 10, 16};
        wavk_font_draw_right(fb, sv->font_body, dur, "00:00", WAVK_COL_TEXT_DIM);
    }

    if (sv->font_title) {
        WavkRect tr = {r.x, bar_y + 40, r.w, 24};
        wavk_font_draw_centered(fb, sv->font_title, tr, "Video Player", WAVK_COL_HIGHLIGHT);
    }
    if (sv->font_body) {
        WavkRect lr = {r.x, bar_y + 72, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, lr, "1080p HD playback", WAVK_COL_TEXT_DIM);
        WavkRect lr2 = {r.x, bar_y + 95, r.w, 20};
        wavk_font_draw_centered(fb, sv->font_body, lr2, "Copy videos to /home/videos/", WAVK_COL_TEXT_DIM);
    }
}

static bool stub_touch(WavkControl *self, WavkEvent ev)
{
    (void)self; (void)ev;
    return false;
}

static void stub_activate_camera(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Camera");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_maps(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Maps");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_radio(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "FM Radio");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_web(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Web");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_mail(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Mail");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_recorder(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Recorder");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_activate_videos(WavkView *v, WavkServer *srv) {
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Videos");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}
static void stub_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * scrcpy — Screen mirror server (VNC-like)
 * ======================================================================== */

static void scrcpy_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    int sw = r.w;  /* use full client width */
    int y = r.y + 12;

    /* Status banner: server state */
    WavkRect banner = {r.x + 8, y, sw - 16, 48};
    wavk_draw_rect_round(fb, banner, 6, WAVK_COL_HIGHLIGHT_BG);
    if (sv->font_title) {
        wavk_font_draw(fb, sv->font_title, banner.x + 50, banner.y + 6,
                        "Screen Mirror", WAVK_COL_TEXT);
    }
    if (sv->font_body) {
        wavk_font_draw(fb, sv->font_body, banner.x + 50, banner.y + 28,
                        "VNC server stopped", WAVK_COL_TEXT_DIM);
    }
    wavk_draw_circle_fill(fb, banner.x + 24, banner.y + 24, 14,
                           WAVK_COL_HIGHLIGHT);

    y += 60;

    /* Settings list (Nokia S60 style) */
    struct { const char *label; const char *value; } items[] = {
        {"Protocol",   "VNC / RFB 3.8"},
        {"Port",       "5900"},
        {"Resolution", "360 x 640"},
        {"Encoding",   "ZRLE"},
        {"Quality",    "High"},
        {"Password",   "Not set"},
    };
    int nitems = 6;

    for (int i = 0; i < nitems; i++) {
        int iy = y + i * 50;
        if (iy + 50 < r.y || iy > r.y + r.h) continue;

        wavk_draw_circle_fill(fb, r.x + 32, iy + 25, 14, WAVK_COL_HIGHLIGHT);

        if (sv->font_title)
            wavk_font_draw(fb, sv->font_title, r.x + 56, iy + 6,
                            items[i].label, WAVK_COL_TEXT);
        if (sv->font_body)
            wavk_font_draw(fb, sv->font_body, r.x + 56, iy + 28,
                            items[i].value, WAVK_COL_TEXT_DIM);

        if (i < nitems - 1)
            wavk_draw_hline(fb, r.x + 56, iy + 49, sw - 64, WAVK_COL_SEPARATOR);
    }

    y += nitems * 50 + 12;

    /* Start Server button (S60 style rounded) */
    WavkRect btn = {r.x + 20, y, sw - 40, 44};
    wavk_draw_rect_round(fb, btn, 8, WAVK_COL_HIGHLIGHT);
    if (sv->font_title) {
        WavkRect bt = {btn.x, btn.y + 12, btn.w, 20};
        wavk_font_draw_centered(fb, sv->font_title, bt,
                                 "Start Server", WAVK_COL_BG);
    }

    /* Help text */
    if (sv->font_body) {
        WavkRect hr = {r.x, y + 56, sw, 16};
        wavk_font_draw_centered(fb, sv->font_body, hr,
                                 "PC: scrcpy --tcpip=<IP>:5900",
                                 WAVK_COL_TEXT_DIM);
    }
}

static void scrcpy_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "scrcpy");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
}

/* ========================================================================
 * Claude — AI chat assistant
 * ======================================================================== */

static void draw_claude_spark(WavkFB *fb, int cx, int cy, int size, WavkColor col)
{
    /* Real Claude starburst: 6 tapered rays + center dot */
    static const float angles[] = {
        0.0f, 1.047f, 2.094f, 3.142f, 4.189f, 5.236f  /* 0, 60, 120, 180, 240, 300 deg */
    };
    static const float lens[] = { 1.0f, 0.85f, 0.95f, 1.0f, 0.85f, 0.95f };

    for (int ri = 0; ri < 6; ri++) {
        float a = angles[ri];
        float rlen = (float)size * lens[ri];
        float cosa = cosf(a), sina = sinf(a);

        /* Draw tapered ray as a chain of circles from center to tip */
        int steps = (int)(rlen / 1.5f);
        if (steps < 4) steps = 4;
        for (int s = 0; s <= steps; s++) {
            float t = (float)s / (float)steps;
            float dist = t * rlen;
            int px = cx + (int)(cosa * dist);
            int py = cy - (int)(sina * dist);
            /* Radius: thick at base (size/4), thin at tip (size/8) */
            int rad = (int)((float)size / 4.0f * (1.0f - t * 0.6f));
            if (rad < 1) rad = 1;
            wavk_draw_circle_fill(fb, px, py, rad, col);
        }
        /* Rounded tip */
        int tx = cx + (int)(cosa * rlen);
        int ty = cy - (int)(sina * rlen);
        wavk_draw_circle_fill(fb, tx, ty, size / 6, col);
    }
    /* Center dot */
    wavk_draw_circle_fill(fb, cx, cy, size / 3, col);
}

static void claude_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    StubView *sv = (StubView *)self;
    WavkRect r = self->rect;
    (void)clip;

    int sw = r.w;
    wavk_draw_rect(fb, r, WAVK_COL_BG);

    /* Navi pane - contact bar (Nokia Ovi Chat style) */
    WavkRect contact_bar = {r.x, r.y, sw, 52};
    wavk_draw_rect(fb, contact_bar, (WavkColor){18, 22, 30, 255});
    wavk_draw_hline(fb, r.x, r.y + 51, sw, WAVK_COL_SEPARATOR);

    /* Contact avatar: Claude starburst logo */
    draw_claude_spark(fb, r.x + 30, r.y + 26, 16,
                       (WavkColor){215, 140, 80, 255});

    if (sv->font_title)
        wavk_font_draw(fb, sv->font_title, r.x + 56, r.y + 8,
                        "Claude", WAVK_COL_TEXT);
    if (sv->font_body)
        wavk_font_draw(fb, sv->font_body, r.x + 56, r.y + 30,
                        "AI Assistant  -  Online", WAVK_COL_TEXT_DIM);

    /* Chat area */
    int chat_y = r.y + 54;
    int chat_h = r.h - 54 - 52;

    if (g_claude_chat.msg_count == 0) {
        /* Empty state: Nokia-style centered message */
        if (sv->font_body) {
            int cy = chat_y + chat_h / 2 - 30;

            draw_claude_spark(fb, r.x + sw / 2, cy, 22,
                               (WavkColor){215, 140, 80, 180});

            WavkRect er = {r.x, cy + 32, sw, 20};
            wavk_font_draw_centered(fb, sv->font_title, er,
                                     "No messages", WAVK_COL_TEXT);
            WavkRect er2 = {r.x, cy + 56, sw, 16};
            wavk_font_draw_centered(fb, sv->font_body, er2,
                                     "Write a message to start",
                                     WAVK_COL_TEXT_DIM);
            WavkRect er3 = {r.x, cy + 76, sw, 16};
            wavk_font_draw_centered(fb, sv->font_body, er3,
                                     "Requires WiFi + API key",
                                     WAVK_COL_TEXT_DIM);
        }
    } else {
        /* Messages: Nokia S60 chat bubble style */
        int y = chat_y + 8;
        for (int i = 0; i < g_claude_chat.msg_count && i < 12; i++) {
            int is_user = (i % 2 == 0);
            int bw = sw * 3 / 5;
            int bx = is_user ? r.x + sw - bw - 10 : r.x + 10;

            /* Bubble background */
            WavkColor bubble_bg = is_user
                ? WAVK_COL_HIGHLIGHT_BG
                : (WavkColor){28, 32, 42, 255};

            WavkRect br = {bx, y, bw, 32};
            wavk_draw_rect_round(fb, br, 6, bubble_bg);

            /* Sender label */
            if (sv->font_body) {
                const char *who = is_user ? "You" : "Claude";
                WavkColor lbl = is_user
                    ? WAVK_COL_HIGHLIGHT
                    : (WavkColor){200, 140, 70, 255};
                wavk_font_draw(fb, sv->font_body, bx + 8, y + 2, who, lbl);
            }

            /* Message text */
            if (sv->font_body)
                wavk_font_draw(fb, sv->font_body, bx + 8, y + 16,
                                g_claude_chat.messages[i], WAVK_COL_TEXT);

            y += 40;
        }
    }

    /* Input bar: Nokia S60 editor style */
    int inp_y = r.y + r.h - 50;
    wavk_draw_hline(fb, r.x, inp_y - 1, sw, WAVK_COL_SEPARATOR);
    WavkRect inp_bg = {r.x, inp_y, sw, 50};
    wavk_draw_rect(fb, inp_bg, (WavkColor){18, 22, 30, 255});

    WavkRect inp = {r.x + 8, inp_y + 7, sw - 70, 36};
    wavk_draw_rect_round(fb, inp, 6, (WavkColor){12, 16, 22, 255});
    wavk_draw_rect_outline(fb, inp, WAVK_COL_SEPARATOR, 1);

    if (sv->font_body) {
        const char *txt = g_claude_chat.input_len > 0
            ? g_claude_chat.input : "Write a message...";
        WavkColor tc = g_claude_chat.input_len > 0
            ? WAVK_COL_TEXT : WAVK_COL_TEXT_DIM;
        wavk_font_draw(fb, sv->font_body, inp.x + 8, inp.y + 10, txt, tc);
    }

    /* Send button (S60 highlight color) */
    WavkRect send = {r.x + sw - 54, inp_y + 7, 46, 36};
    wavk_draw_rect_round(fb, send, 6, WAVK_COL_HIGHLIGHT);
    if (sv->font_body) {
        WavkRect st = {send.x, send.y + 10, send.w, 16};
        wavk_font_draw_centered(fb, sv->font_body, st,
                                 "Send", WAVK_COL_BG);
    }
}

static bool claude_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkRect r = self->rect;
    int sw = r.w;
    int inp_y = r.y + r.h - 50;

    /* Send button */
    WavkRect send = {r.x + sw - 54, inp_y + 7, 46, 36};
    if (ev.x >= send.x && ev.x < send.x + send.w &&
        ev.y >= send.y && ev.y < send.y + send.h) {
        if (g_claude_chat.input_len > 0 && g_claude_chat.msg_count < 14) {
            snprintf(g_claude_chat.messages[g_claude_chat.msg_count], 128,
                     "%s", g_claude_chat.input);
            g_claude_chat.msg_count++;
            if (g_claude_chat.msg_count < 15) {
                snprintf(g_claude_chat.messages[g_claude_chat.msg_count], 128,
                         "WiFi + API key required.");
                g_claude_chat.msg_count++;
            }
            g_claude_chat.input[0] = '\0';
            g_claude_chat.input_len = 0;
        }
        return true;
    }

    /* Input bar */
    WavkRect inp = {r.x + 8, inp_y + 7, sw - 70, 36};
    if (ev.x >= inp.x && ev.x < inp.x + inp.w &&
        ev.y >= inp.y && ev.y < inp.y + inp.h) {
        wavk_vkb_show(&g_srv->vkb);
        return true;
    }

    return false;
}

static void claude_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Claude");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE, "Back", CMD_BACK, "", CMD_NONE);
    g_claude_chat.msg_count = 0;
    g_claude_chat.input[0] = '\0';
    g_claude_chat.input_len = 0;
}

/* ========================================================================
 * Webb Tools — sub-grid with security tools
 * ======================================================================== */

static void webbtools_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkGrid *g = (WavkGrid *)self;
    WavkRect r = self->rect;
    (void)clip;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    if (g->count == 0) return;
    int cw = r.w / g->cols;
    int ch = g->cell_h;

    for (int i = 0; i < g->count; i++) {
        int col = i % g->cols;
        int row = i / g->cols;
        int cx = r.x + col * cw;
        int cy = r.y + row * ch - g->scroll_offset;
        if (cy + ch < r.y || cy > r.y + r.h) continue;

        int icn_x = cx + (cw - WAVK_ICON_SIZE) / 2;
        int icn_y = cy + 8;

        if (g->items[i].icon)
            wavk_bitmap_draw(fb, icn_x, icn_y, g->items[i].icon);
        else {
            WavkRect ib = {icn_x, icn_y, WAVK_ICON_SIZE, WAVK_ICON_SIZE};
            wavk_draw_rect_round(fb, ib, 12, (WavkColor){60,60,80,255});
        }

        WavkRect lbl_r = {cx, icn_y + WAVK_ICON_SIZE + 4, cw, 16};
        if (g->font)
            wavk_font_draw_centered(fb, g->font, lbl_r, g->items[i].label,
                (i == g->selected_idx) ? WAVK_COL_HIGHLIGHT : WAVK_COL_TEXT);
    }
}

static bool webbtools_touch(WavkControl *self, WavkEvent ev)
{
    WavkGrid *g = (WavkGrid *)self;
    WavkRect r = self->rect;
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    if (!wavk_rect_contains(r, ev.x, ev.y)) return false;

    int cw = r.w / g->cols;
    int ch = g->cell_h;
    int col = (ev.x - r.x) / cw;
    int row = (ev.y - r.y + g->scroll_offset) / ch;
    int idx = row * g->cols + col;

    if (col >= 0 && col < g->cols && idx >= 0 && idx < g->count) {
        g->selected_idx = idx;
        int cmd = g->items[idx].cmd;
        switch (cmd) {
        case CMD_APP_TERMINAL: nav_push(VIEW_TERMINAL); break;
        case CMD_APP_SSH:      nav_push(VIEW_TERMINAL); break;
        default:
            wavk_notif_show(&g_srv->notification, g->items[idx].label,
                "Starting...", NULL, 2000);
            break;
        }
        return true;
    }
    return false;
}

static void webbtools_activate(WavkView *v, WavkServer *srv)
{
    (void)v;
    wavk_statuspane_set_title(&srv->status_pane, "Webb Tools");
    wavk_softkeys_set(&srv->softkeys, "", CMD_NONE,
                       "Back", CMD_BACK, "Open", CMD_SELECT);
}
static void webbtools_deactivate(WavkView *v, WavkServer *srv) { (void)v; (void)srv; }

/* ========================================================================
 * Global command handler — softkey routing
 * ======================================================================== */

static void handle_softkey(WavkView *v, int cmd)
{
    (void)v;
    switch (cmd) {
    case CMD_BACK:
        nav_back();
        break;
    case CMD_EXIT:
        if (g_srv) wavk_server_quit(g_srv);
        break;
    case CMD_OPTIONS:
        /* Toggle VKB in terminal view, nothing else for now */
        if (g_app && g_app->active_view >= 0 &&
            g_app->views[g_app->active_view].id == VIEW_TERMINAL) {
            if (g_srv->vkb.visible)
                wavk_vkb_hide(&g_srv->vkb);
            else
                wavk_vkb_show(&g_srv->vkb);
        }
        break;
    }
}

/* ========================================================================
 * Virtual framebuffer fallback for QEMU (no /dev/fb0)
 * ======================================================================== */

static WavkFB g_virtual_fb;

static WavkFB *open_fb_or_virtual(void)
{
    WavkFB *fb = wavk_fb_open("/dev/fb0");
    if (fb) return fb;

    /* Virtual framebuffer for serial-only QEMU */
    fprintf(stderr, "[wavk] No /dev/fb0, using virtual %dx%d framebuffer\n",
            WAVK_SCREEN_W, WAVK_SCREEN_H);
    memset(&g_virtual_fb, 0, sizeof(g_virtual_fb));
    g_virtual_fb.fd = -1;
    g_virtual_fb.width = WAVK_SCREEN_W;
    g_virtual_fb.height = WAVK_SCREEN_H;
    g_virtual_fb.bpp = 32;
    g_virtual_fb.stride = WAVK_SCREEN_W * 4;
    g_virtual_fb.backbuf = calloc(WAVK_SCREEN_W * WAVK_SCREEN_H, sizeof(uint32_t));
    g_virtual_fb.pixels = g_virtual_fb.backbuf; /* no real fb — backbuf is "screen" */
    if (!g_virtual_fb.backbuf) {
        fprintf(stderr, "[wavk] Failed to allocate virtual framebuffer\n");
        return NULL;
    }
    return &g_virtual_fb;
}

/* ========================================================================
 * SIGCHLD handler — reap zombie children
 * ======================================================================== */

static void sigchld_handler(int sig)
{
    (void)sig;
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

/* ========================================================================
 * Nokia boot splash — authentic N8 startup sequence
 * ======================================================================== */

static void draw_nokia_logo(WavkFB *fb, WavkFont *font, float progress)
{
    int w = fb->width, h = fb->height;

    /* Black screen → Nokia blue gradient background fade-in */
    uint8_t alpha = (uint8_t)(progress * 255);
    WavkColor bg_top = {0, 42, 92, alpha};     /* Nokia deep blue */
    WavkColor bg_bot = {0, 20, 50, alpha};
    wavk_draw_gradient_v(fb, (WavkRect){0, 0, w, h}, bg_top, bg_bot);

    /* "NOKIA" text — large, centered, white */
    if (font && progress > 0.15f) {
        uint8_t ta = (uint8_t)((progress - 0.15f) / 0.85f * 255);
        WavkColor tc = {255, 255, 255, ta};
        WavkRect logo_r = {0, h / 2 - 30, w, 60};
        wavk_font_draw_centered(fb, font, logo_r, "NOKIA", tc);
    }

    /* Connecting People — below logo */
    if (font && progress > 0.5f) {
        uint8_t sa = (uint8_t)((progress - 0.5f) / 0.5f * 180);
        WavkColor sc = {200, 220, 255, sa};
        WavkRect sub_r = {0, h / 2 + 40, w, 24};
        wavk_font_draw_centered(fb, font, sub_r, "Connecting People", sc);
    }

    wavk_fb_flip(fb);
}

static void nokia_boot_splash(WavkFB *fb, const char *font_dir)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/nstsb60.ttf", font_dir);
    WavkFont *logo_font = wavk_font_load(path, 48.0f);
    if (!logo_font) {
        snprintf(path, sizeof(path), "%s/nosnr60.ttf", font_dir);
        logo_font = wavk_font_load(path, 48.0f);
    }

    WavkFont *sub_font = NULL;
    snprintf(path, sizeof(path), "%s/nosnr60.ttf", font_dir);
    sub_font = wavk_font_load(path, 16.0f);

    fprintf(stderr, "[wavk] Nokia boot splash...\n");

    /* Phase 1: Black → Nokia blue + logo (1.5s) */
    uint32_t start = wavk_tick_ms();
    uint32_t splash_ms = 2500;
    while (1) {
        uint32_t elapsed = wavk_tick_ms() - start;
        if (elapsed >= splash_ms) break;
        float p = (float)elapsed / (float)splash_ms;

        wavk_fb_clear(fb, WAVK_COL_BG);
        draw_nokia_logo(fb, logo_font, p);

        /* also draw sub text with sub_font when available */
        if (sub_font && p > 0.5f) {
            uint8_t sa = (uint8_t)((p - 0.5f) / 0.5f * 180);
            WavkColor sc = {200, 220, 255, sa};
            WavkRect sub_r = {0, fb->height / 2 + 40, fb->width, 24};
            wavk_font_draw_centered(fb, sub_font, sub_r, "Connecting People", sc);
        }

        usleep(33000); /* ~30fps */
    }

    /* Phase 2: Hold splash (0.5s) */
    usleep(500000);

    /* Phase 3: Fade out (0.5s) */
    start = wavk_tick_ms();
    while (1) {
        uint32_t elapsed = wavk_tick_ms() - start;
        if (elapsed >= 500) break;
        float fade = 1.0f - (float)elapsed / 500.0f;

        wavk_fb_clear(fb, WAVK_COL_BG);
        draw_nokia_logo(fb, logo_font, fade);
        usleep(33000);
    }

    wavk_fb_clear(fb, WAVK_COL_BG);
    wavk_fb_flip(fb);

    wavk_font_free(logo_font);
    wavk_font_free(sub_font);
    fprintf(stderr, "[wavk] Boot splash complete\n");
}

/* ========================================================================
 * S60 procedural icons — pixel-art style Nokia S60 app icons
 * ======================================================================== */

static WavkBitmap *create_s60_icon(int size, WavkColor bg, void (*draw_glyph)(uint32_t*, int))
{
    WavkBitmap *bmp = calloc(1, sizeof(WavkBitmap));
    if (!bmp) return NULL;
    bmp->w = size;
    bmp->h = size;
    bmp->pixels = calloc(size * size, sizeof(uint32_t));
    if (!bmp->pixels) { free(bmp); return NULL; }

    /* rounded rect background */
    int r = size / 6;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int dx = 0, dy = 0;
            if (x < r && y < r)         { dx = r - x; dy = r - y; }
            else if (x >= size-r && y < r)   { dx = x - (size-r-1); dy = r - y; }
            else if (x < r && y >= size-r)   { dx = r - x; dy = y - (size-r-1); }
            else if (x >= size-r && y >= size-r) { dx = x-(size-r-1); dy = y-(size-r-1); }
            if (dx*dx + dy*dy <= r*r || (dx == 0 && dy == 0))
                bmp->pixels[y * size + x] = ((uint32_t)bg.a << 24) |
                    ((uint32_t)bg.r << 16) | ((uint32_t)bg.g << 8) | bg.b;
        }
    }

    if (draw_glyph)
        draw_glyph(bmp->pixels, size);

    return bmp;
}

/* pixel helper */
static void icon_px(uint32_t *px, int s, int x, int y, uint32_t c)
{
    if (x >= 0 && x < s && y >= 0 && y < s)
        px[y * s + x] = c;
}

static void icon_line_h(uint32_t *px, int s, int x, int y, int w, uint32_t c)
{
    for (int i = 0; i < w; i++) icon_px(px, s, x+i, y, c);
}

static void icon_line_v(uint32_t *px, int s, int x, int y, int h, uint32_t c)
{
    for (int i = 0; i < h; i++) icon_px(px, s, x, y+i, c);
}

static void icon_rect(uint32_t *px, int s, int x, int y, int w, int h, uint32_t c)
{
    for (int iy = y; iy < y+h; iy++)
        for (int ix = x; ix < x+w; ix++)
            icon_px(px, s, ix, iy, c);
}

#define WHT 0xFFFFFFFF
#define BLK 0xFF000000

/* Terminal: ">_" cursor on dark screen */
static void glyph_terminal(uint32_t *px, int s)
{
    int m = s/5;
    icon_rect(px, s, m, m, s-2*m, s-2*m, 0xFF0A1628);
    icon_line_h(px, s, m+2, m+s/4, s/5, 0xFF00FF00);     /* > */
    icon_line_v(px, s, m+2, m+s/4-1, 3, 0xFF00FF00);
    icon_rect(px, s, m+s/4+1, m+s/4+2, s/5, 2, 0xFF00FF00); /* _ */
}

/* SSH: padlock */
static void glyph_ssh(uint32_t *px, int s)
{
    int cx = s/2, m = s/5;
    /* lock body */
    icon_rect(px, s, cx-s/5, s/2, s*2/5, s/3, WHT);
    /* shackle arc */
    for (int a = 0; a < 180; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        int px_ = cx + (int)(m * cosf(rad));
        int py_ = s/2 - (int)(m * sinf(rad));
        icon_px(px, s, px_, py_, WHT);
        icon_px(px, s, px_+1, py_, WHT);
    }
    /* keyhole */
    icon_rect(px, s, cx-1, s/2+s/8, 3, s/6, BLK);
}

/* VoIP: phone handset */
static void glyph_voip(uint32_t *px, int s)
{
    int m = s/4;
    /* handset shape: two blobs connected by bar */
    icon_rect(px, s, m, m, s/5, s/4, WHT);
    icon_rect(px, s, s-m-s/5, m, s/5, s/4, WHT);
    icon_rect(px, s, m+s/10, m+s/4-2, s-2*m-s/5, 4, WHT);
    /* curved line hint */
    icon_rect(px, s, m+2, s-m-s/5, s-2*m-4, 2, 0x80FFFFFF);
}

/* Messages: envelope */
static void glyph_msg(uint32_t *px, int s)
{
    int m = s/4, w = s-2*m, h = s/2;
    icon_rect(px, s, m, m+2, w, h, WHT);
    /* V-flap */
    for (int i = 0; i < w/2; i++) {
        icon_px(px, s, m+i, m+2+i*h/(w/2 ? w/2 : 1), 0xFFCCCCCC);
        icon_px(px, s, m+w-1-i, m+2+i*h/(w/2 ? w/2 : 1), 0xFFCCCCCC);
    }
}

/* Network: globe with grid lines */
static void glyph_net(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r = s/3;
    /* circle */
    for (int a = 0; a < 360; a += 2) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
    }
    /* horizontal line */
    icon_line_h(px, s, cx-r, cy, 2*r, WHT);
    /* vertical line */
    icon_line_v(px, s, cx, cy-r, 2*r, WHT);
    /* ellipse horizontal */
    for (int a = 0; a < 360; a += 4) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*0.5f*cosf(rad)), cy+(int)(r*sinf(rad)), 0xBBFFFFFF);
    }
}

/* Bluetooth: BT rune */
static void glyph_bt(uint32_t *px, int s)
{
    int cx = s/2, m = s/4;
    icon_line_v(px, s, cx, m, s-2*m, WHT);
    icon_line_v(px, s, cx+1, m, s-2*m, WHT);
    /* upper chevron */
    for (int i = 0; i < s/4; i++) {
        icon_px(px, s, cx+i, m+i, WHT);
        icon_px(px, s, cx+s/4-i, m+s/4+i, WHT);
    }
    /* lower chevron */
    for (int i = 0; i < s/4; i++) {
        icon_px(px, s, cx+i, s-m-i, WHT);
        icon_px(px, s, cx+s/4-i, s-m-s/4-i, WHT);
    }
}

/* Files: folder */
static void glyph_files(uint32_t *px, int s)
{
    int m = s/4;
    /* tab */
    icon_rect(px, s, m, m, s/3, 3, WHT);
    /* body */
    icon_rect(px, s, m, m+3, s-2*m, s/2, WHT);
    /* slightly darker inside */
    icon_rect(px, s, m+2, m+5, s-2*m-4, s/2-4, 0xFFDDDDDD);
}

/* Settings: gear */
static void glyph_settings(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r1 = s/4, r2 = s/3;
    for (int a = 0; a < 360; a += 2) {
        float rad = (float)a * 3.14159f / 180.0f;
        int r = ((a / 30) % 2 == 0) ? r2 : r1;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
        icon_px(px, s, cx+(int)(r*cosf(rad))+1, cy+(int)(r*sinf(rad)), WHT);
    }
    /* center hole */
    for (int a = 0; a < 360; a += 4) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r1/2*cosf(rad)), cy+(int)(r1/2*sinf(rad)), BLK);
    }
}

/* Contacts: person silhouette */
static void glyph_contacts(uint32_t *px, int s)
{
    int cx = s/2;
    /* head circle */
    int hr = s/6;
    for (int y = -hr; y <= hr; y++)
        for (int x = -hr; x <= hr; x++)
            if (x*x + y*y <= hr*hr)
                icon_px(px, s, cx+x, s/3+y, WHT);
    /* body arc */
    int br = s/3;
    for (int y = 0; y <= br; y++)
        for (int x = -br; x <= br; x++)
            if (x*x + y*y <= br*br && x*x + y*y >= (br-3)*(br-3))
                icon_px(px, s, cx+x, s/2+s/8+y, WHT);
}

/* Camera: camera body + lens */
static void glyph_camera(uint32_t *px, int s)
{
    int m = s/4;
    icon_rect(px, s, m, m+4, s-2*m, s/2-2, WHT);
    /* viewfinder bump */
    icon_rect(px, s, s/2-s/8, m, s/4, 5, WHT);
    /* lens circle */
    int cx = s/2, cy = m+4+s/4-1, r = s/6;
    for (int a = 0; a < 360; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), BLK);
        icon_px(px, s, cx+(int)((r-1)*cosf(rad)), cy+(int)((r-1)*sinf(rad)), BLK);
    }
}

/* Clock: circular clock face */
static void glyph_clock(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r = s/3;
    for (int a = 0; a < 360; a += 2) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
    }
    /* hour hand (10:10 position) */
    icon_line_v(px, s, cx, cy-r+3, r-3, WHT);     /* 12 o'clock */
    icon_line_h(px, s, cx, cy, r-5, WHT);          /* 3 o'clock */
    /* center dot */
    icon_px(px, s, cx, cy, WHT);
    icon_px(px, s, cx+1, cy, WHT);
    icon_px(px, s, cx, cy+1, WHT);
}

/* About: (i) info circle */
static void glyph_about(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r = s/3;
    for (int a = 0; a < 360; a += 2) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
        icon_px(px, s, cx+(int)((r-1)*cosf(rad)), cy+(int)((r-1)*sinf(rad)), WHT);
    }
    /* i dot */
    icon_rect(px, s, cx-1, cy-r/2, 3, 3, WHT);
    /* i stem */
    icon_rect(px, s, cx-1, cy-r/2+5, 3, r-2, WHT);
}

/* Gallery: landscape/photo */
static void glyph_gallery(uint32_t *px, int s)
{
    int m = s/5;
    icon_rect(px, s, m, m+2, s-2*m, s-2*m-4, WHT);
    /* Mountain shapes */
    for (int i = 0; i < s/4; i++) {
        icon_px(px, s, s/3+i, s*2/3-i, 0xFF88BB88);
        icon_px(px, s, s/3-i, s*2/3-i, 0xFF88BB88);
    }
    for (int i = 0; i < s/5; i++) {
        icon_px(px, s, s*2/3+i, s*2/3-i, 0xFF88BB88);
        icon_px(px, s, s*2/3-i, s*2/3-i, 0xFF88BB88);
    }
    /* Sun */
    int sr = s/10, scx = s*3/4, scy = m + s/6;
    for (int y = -sr; y <= sr; y++)
        for (int x = -sr; x <= sr; x++)
            if (x*x + y*y <= sr*sr)
                icon_px(px, s, scx+x, scy+y, 0xFFFFDD44);
}

/* Music: music note */
static void glyph_music(uint32_t *px, int s)
{
    int x = s/2 + 2, y = s/4;
    icon_line_v(px, s, x, y, s/2, WHT);
    icon_line_v(px, s, x+1, y, s/2, WHT);
    int r = s/7;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx*dx + dy*dy <= r*r)
                icon_px(px, s, x-r+dx, y+s/2+dy, WHT);
    /* Flag */
    icon_line_h(px, s, x+1, y, s/5, WHT);
    icon_line_h(px, s, x+1, y+1, s/5, WHT);
    icon_line_h(px, s, x+1, y+s/8, s/5, WHT);
}

/* Videos: play button in screen */
static void glyph_videos(uint32_t *px, int s)
{
    int m = s/4;
    icon_rect(px, s, m, m, s-2*m, s-2*m, WHT);
    icon_rect(px, s, m+2, m+2, s-2*m-4, s-2*m-4, BLK);
    for (int i = 0; i < s/4; i++)
        icon_line_v(px, s, s/2-s/8+i, s/2-i, 2*i, WHT);
}

/* Maps: compass rose */
static void glyph_maps(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r = s/3;
    for (int a = 0; a < 360; a += 2) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
    }
    for (int d = 0; d < r-4; d++) {
        icon_px(px, s, cx, cy-d, 0xFFFF4444);
        icon_px(px, s, cx+1, cy-d, 0xFFFF4444);
    }
    for (int d = 0; d < r-4; d++)
        icon_px(px, s, cx, cy+d, 0xFFCCCCCC);
}

/* Calendar: calendar grid */
static void glyph_calendar_icon(uint32_t *px, int s)
{
    int m = s/5;
    icon_rect(px, s, m, m, s-2*m, s-2*m, WHT);
    icon_rect(px, s, m, m, s-2*m, s/6, 0xFF4488CC);
    int gw = (s-2*m) / 3;
    for (int i = 1; i < 3; i++)
        icon_line_v(px, s, m + i*gw, m+s/6, s-2*m-s/6, 0xFFAAAAAA);
    int gh = (s-2*m-s/6) / 3;
    for (int i = 1; i <= 2; i++)
        icon_line_h(px, s, m, m+s/6+i*gh, s-2*m, 0xFFAAAAAA);
}

/* Calculator: calculator buttons */
static void glyph_calc(uint32_t *px, int s)
{
    int m = s/5;
    icon_rect(px, s, m, m, s-2*m, s-2*m, 0xFF555555);
    icon_rect(px, s, m+2, m+2, s-2*m-4, s/5, 0xFF88BBBB);
    int bm = m + s/5 + 4;
    int bw = (s-2*m-8) / 3;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            icon_rect(px, s, m+2+c*(bw+2), bm+r*(bw+2), bw, bw, 0xFFCCCCCC);
}

/* Notes: notepad lines */
static void glyph_notes(uint32_t *px, int s)
{
    int m = s/5;
    icon_rect(px, s, m, m, s-2*m, s-2*m, 0xFFEEDD88);
    for (int i = 0; i < 4; i++)
        icon_line_h(px, s, m+4, m+s/5+i*s/7, s-2*m-8, 0xFF886644);
}

/* Profiles: speaker */
static void glyph_profiles(uint32_t *px, int s)
{
    int m = s/3;
    icon_rect(px, s, m, s/2-s/8, s/5, s/4, WHT);
    for (int i = 0; i < s/4; i++)
        icon_line_v(px, s, m+s/5+i, s/2-s/8-i, s/4+2*i, WHT);
    for (int ring = 1; ring <= 2; ring++) {
        int r = ring * s/8;
        for (int a = -60; a < 60; a += 3) {
            float rad = (float)a * 3.14159f / 180.0f;
            icon_px(px, s, m+s/5+s/4+(int)(r*cosf(rad)), s/2+(int)(r*sinf(rad)), WHT);
        }
    }
}

/* Converter: bidirectional arrows */
static void glyph_converter(uint32_t *px, int s)
{
    int cy = s/2, m = s/4;
    icon_line_h(px, s, m, cy-4, s-2*m, WHT);
    icon_px(px, s, s-m-1, cy-6, WHT); icon_px(px, s, s-m-1, cy-2, WHT);
    icon_px(px, s, s-m, cy-5, WHT); icon_px(px, s, s-m, cy-3, WHT);
    icon_line_h(px, s, m, cy+4, s-2*m, WHT);
    icon_px(px, s, m, cy+2, WHT); icon_px(px, s, m, cy+6, WHT);
    icon_px(px, s, m-1, cy+3, WHT); icon_px(px, s, m-1, cy+5, WHT);
}

/* Recorder: microphone */
static void glyph_recorder(uint32_t *px, int s)
{
    int cx = s/2, cy = s/3;
    icon_rect(px, s, cx-4, cy-s/6, 9, s/3, WHT);
    icon_line_v(px, s, cx, cy+s/6+2, s/5, WHT);
    icon_line_h(px, s, cx-s/6, cy+s/6+2+s/5, s/3, WHT);
    for (int a = 0; a < 180; a += 4) {
        float rad = (float)a * 3.14159f / 180.0f;
        int r = s/5;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+s/6-(int)(r*sinf(rad))+2, WHT);
    }
}

/* Radio: antenna with waves */
static void glyph_radio_icon(uint32_t *px, int s)
{
    int cx = s/2, by = s*2/3;
    icon_line_v(px, s, cx, s/4, s/2, WHT);
    icon_line_v(px, s, cx+1, s/4, s/2, WHT);
    icon_px(px, s, cx-1, s/4, WHT); icon_px(px, s, cx+2, s/4, WHT);
    icon_rect(px, s, cx-s/4, by-2, s/2, s/4, WHT);
    for (int ring = 1; ring <= 2; ring++) {
        int r = ring * s/7;
        for (int a = 220; a < 320; a += 3) {
            float rad = (float)a * 3.14159f / 180.0f;
            icon_px(px, s, cx+(int)(r*cosf(rad)), s/4+(int)(r*sinf(rad)), WHT);
        }
    }
}

/* Webb Tools: shield with W */
static void glyph_webbtools(uint32_t *px, int s)
{
    int cx = s/2, m = s/4;
    for (int y = m; y < s - m; y++) {
        int hw = (s/3) * (s-m-y) / (s-2*m);
        if (hw < 2) hw = 2;
        icon_px(px, s, cx-hw, y, WHT);
        icon_px(px, s, cx+hw, y, WHT);
    }
    icon_line_h(px, s, cx-s/3, m, s*2/3, WHT);
    int wy = s/2 - 2;
    icon_line_v(px, s, cx-6, wy-4, 8, WHT);
    icon_line_v(px, s, cx-3, wy, 4, WHT);
    icon_line_v(px, s, cx, wy-4, 8, WHT);
    icon_line_v(px, s, cx+3, wy, 4, WHT);
    icon_line_v(px, s, cx+6, wy-4, 8, WHT);
}

/* ---- NetHunter glyphs ---- */

/* Scanner: radar sweep */
static void glyph_scan(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2, r = s/3;
    for (int a = 0; a < 360; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
    }
    /* sweep line */
    for (int d = 0; d < r; d++) {
        float rad = 45.0f * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(d*cosf(rad)), cy-(int)(d*sinf(rad)), WHT);
    }
    /* dots (found hosts) */
    icon_px(px, s, cx+r/3, cy-r/4, WHT);
    icon_px(px, s, cx-r/4, cy-r/3, WHT);
    icon_px(px, s, cx+r/2, cy+r/6, WHT);
}

/* Sniffer: eye symbol */
static void glyph_sniff(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2;
    /* eye outline — almond shape */
    for (int x = -s/3; x <= s/3; x++) {
        int yh = (s/3 - abs(x)) * 2 / 3;
        icon_px(px, s, cx+x, cy-yh, WHT);
        icon_px(px, s, cx+x, cy+yh, WHT);
    }
    /* pupil */
    int pr = s/8;
    for (int y = -pr; y <= pr; y++)
        for (int x = -pr; x <= pr; x++)
            if (x*x + y*y <= pr*pr)
                icon_px(px, s, cx+x, cy+y, WHT);
}

/* Netcat: bidirectional arrows */
static void glyph_nc(uint32_t *px, int s)
{
    int m = s/4, cy = s/2;
    /* right arrow */
    icon_line_h(px, s, m, cy-s/8, s/2-m, WHT);
    icon_px(px, s, s/2+2, cy-s/8-2, WHT);
    icon_px(px, s, s/2+2, cy-s/8+2, WHT);
    icon_px(px, s, s/2+4, cy-s/8-1, WHT);
    icon_px(px, s, s/2+4, cy-s/8+1, WHT);
    /* left arrow */
    icon_line_h(px, s, m+4, cy+s/8, s/2-m, WHT);
    icon_px(px, s, m+2, cy+s/8-2, WHT);
    icon_px(px, s, m+2, cy+s/8+2, WHT);
    icon_px(px, s, m, cy+s/8-1, WHT);
    icon_px(px, s, m, cy+s/8+1, WHT);
}

/* ARP: network broadcast symbol */
static void glyph_arp(uint32_t *px, int s)
{
    int cx = s/2, cy = s/3;
    /* center device */
    icon_rect(px, s, cx-3, cy-2, 7, 5, WHT);
    /* broadcast waves */
    for (int ring = 1; ring <= 3; ring++) {
        int r = ring * s/8;
        for (int a = 200; a < 340; a += 3) {
            float rad = (float)a * 3.14159f / 180.0f;
            icon_px(px, s, cx+(int)(r*cosf(rad)), cy+(int)(r*sinf(rad)), WHT);
        }
    }
}

/* Crack: key/lock symbol */
static void glyph_crack(uint32_t *px, int s)
{
    int cx = s/2, cy = s/3+2;
    /* lock body */
    icon_rect(px, s, cx-s/5, cy, s*2/5, s/3, WHT);
    /* shackle arc */
    int r = s/5;
    for (int a = 0; a < 180; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(r*cosf(rad)), cy-(int)(r*sinf(rad)), WHT);
        icon_px(px, s, cx+(int)((r-2)*cosf(rad)), cy-(int)((r-2)*sinf(rad)), WHT);
    }
    /* broken shackle — gap on right */
    icon_rect(px, s, cx+r-2, cy-r/2, 4, r/2, 0x00000000);
    /* keyhole */
    icon_px(px, s, cx, cy+s/8, BLK);
    icon_px(px, s, cx, cy+s/8+1, BLK);
    icon_line_v(px, s, cx, cy+s/8+2, s/8, BLK);
}

/* MITM: man-in-middle diagram */
static void glyph_mitm(uint32_t *px, int s)
{
    int y = s/2;
    /* left node */
    icon_rect(px, s, s/6-2, y-2, 5, 5, WHT);
    /* right node */
    icon_rect(px, s, s-s/6-2, y-2, 5, 5, WHT);
    /* center (attacker) — diamond */
    int cx = s/2, d = s/8;
    icon_px(px, s, cx, y-d, WHT); icon_px(px, s, cx, y+d, WHT);
    icon_px(px, s, cx-d, y, WHT); icon_px(px, s, cx+d, y, WHT);
    for (int i = 1; i < d; i++) {
        icon_px(px, s, cx-i, y-d+i, WHT); icon_px(px, s, cx+i, y-d+i, WHT);
        icon_px(px, s, cx-i, y+d-i, WHT); icon_px(px, s, cx+i, y+d-i, WHT);
    }
    /* connection lines */
    icon_line_h(px, s, s/6+3, y, cx-d-s/6-3, WHT);
    icon_line_h(px, s, cx+d+1, y, s-s/6-cx-d-3, WHT);
}

/* WiFi: signal waves */
static void glyph_wifi_icon(uint32_t *px, int s)
{
    int cx = s/2, by = s*2/3;
    /* base dot */
    icon_px(px, s, cx, by, WHT);
    icon_px(px, s, cx+1, by, WHT);
    icon_px(px, s, cx, by+1, WHT);
    icon_px(px, s, cx+1, by+1, WHT);
    /* arcs */
    for (int ring = 1; ring <= 3; ring++) {
        int r = ring * s/7;
        for (int a = 220; a < 320; a += 3) {
            float rad = (float)a * 3.14159f / 180.0f;
            icon_px(px, s, cx+(int)(r*cosf(rad)), by+(int)(r*sinf(rad)), WHT);
        }
    }
}

/* Exploit: skull and crossbones (simplified) */
static void glyph_exploit(uint32_t *px, int s)
{
    int cx = s/2, cy = s/3+2;
    /* skull oval */
    int rx = s/4, ry = s/5;
    for (int a = 0; a < 360; a += 3) {
        float rad = (float)a * 3.14159f / 180.0f;
        icon_px(px, s, cx+(int)(rx*cosf(rad)), cy+(int)(ry*sinf(rad)), WHT);
    }
    /* eyes */
    icon_rect(px, s, cx-rx/2-1, cy-2, 3, 3, BLK);
    icon_rect(px, s, cx+rx/2-1, cy-2, 3, 3, BLK);
    /* jaw line */
    icon_line_h(px, s, cx-rx/2, cy+ry+2, rx, WHT);
    /* crossbones */
    int blen = s/4;
    for (int i = 0; i < blen; i++) {
        icon_px(px, s, cx-blen/2+i, cy+ry+4+i/2, WHT);
        icon_px(px, s, cx+blen/2-i, cy+ry+4+i/2, WHT);
    }
}

static void glyph_scrcpy(uint32_t *px, int s)
{
    int cx = s/2, cy = s/2;
    /* Phone outline */
    for (int y = -12; y <= 12; y++)
        for (int x = -6; x <= 6; x++)
            if (abs(y) == 12 || abs(x) == 6)
                icon_px(px, s, cx-10+x, cy+y, WHT);
    /* Arrow pointing right */
    for (int i = 0; i < 10; i++)
        icon_px(px, s, cx+2+i, cy, WHT);
    for (int i = 0; i < 5; i++) {
        icon_px(px, s, cx+8+i, cy-i, WHT);
        icon_px(px, s, cx+8+i, cy+i, WHT);
    }
    /* PC outline */
    for (int y = -8; y <= 8; y++)
        for (int x = -10; x <= 10; x++)
            if (abs(y) == 8 || abs(x) == 10)
                icon_px(px, s, cx+18+x, cy+y, WHT);
}

static void glyph_claude(uint32_t *px, int s)
{
    uint32_t COL = 0xFFD4B48C;
    int cx = s/2, cy = s/2;
    /* Stylized "C" */
    for (int a = 40; a <= 320; a += 4) {
        double rad = a * 3.14159 / 180.0;
        int x = cx + (int)(12.0 * cos(rad));
        int y = cy + (int)(12.0 * sin(rad));
        icon_px(px, s, x, y, COL);
        icon_px(px, s, x+1, y, COL);
    }
    /* Dot below */
    icon_px(px, s, cx, cy+16, COL);
    icon_px(px, s, cx+1, cy+16, COL);
    icon_px(px, s, cx, cy+17, COL);
    icon_px(px, s, cx+1, cy+17, COL);
}

typedef void (*GlyphFunc)(uint32_t*, int);

static const struct {
    const char *label;
    WavkColor bg;
    GlyphFunc glyph;
    int cmd;
} s60_app_icons[] = {
    /* Nokia N8 main app grid — real phone layout */
    {"Phone",     {40, 180, 60, 255},   glyph_voip,          CMD_APP_PHONE},
    {"Contacts",  {50, 140, 110, 255},  glyph_contacts,      CMD_APP_CONTACTS},
    {"Messaging", {60, 110, 180, 255},  glyph_msg,           CMD_APP_MESSAGING},
    {"Mail",      {30, 100, 170, 255},  glyph_net,           CMD_APP_MAIL},
    {"Web",       {100, 50, 150, 255},  glyph_net,           CMD_APP_WEB},
    {"Camera",    {170, 50, 50, 255},   glyph_camera,        CMD_APP_CAMERA},
    {"Gallery",   {80, 160, 120, 255},  glyph_gallery,       CMD_APP_GALLERY},
    {"Music",     {200, 60, 100, 255},  glyph_music,         CMD_APP_MUSIC},
    {"Videos",    {180, 60, 30, 255},   glyph_videos,        CMD_APP_VIDEOS},
    {"Maps",      {60, 120, 160, 255},  glyph_maps,          CMD_APP_MAPS},
    {"Calendar",  {40, 100, 180, 255},  glyph_calendar_icon, CMD_APP_CALENDAR},
    {"Clock",     {80, 100, 140, 255},  glyph_clock,         CMD_APP_CLOCK},
    {"Calculator",{50, 60, 80, 255},    glyph_calc,          CMD_APP_CALCULATOR},
    {"Notes",     {160, 140, 60, 255},  glyph_notes,         CMD_APP_NOTES},
    {"File Mgr",  {170, 140, 40, 255},  glyph_files,         CMD_APP_FILEMANAGER},
    {"Settings",  {80, 80, 90, 255},    glyph_settings,      CMD_APP_SETTINGS},
    {"Bluetooth", {30, 80, 160, 255},   glyph_bt,            CMD_APP_BLUETOOTH},
    {"Profiles",  {100, 60, 120, 255},  glyph_profiles,      CMD_APP_PROFILES},
    {"Log",       {60, 90, 60, 255},    glyph_terminal,      CMD_APP_LOG},
    {"Converter", {90, 70, 130, 255},   glyph_converter,     CMD_APP_CONVERTER},
    {"Recorder",  {140, 50, 50, 255},   glyph_recorder,      CMD_APP_RECORDER},
    {"Radio",     {40, 100, 80, 255},   glyph_radio_icon,    CMD_APP_RADIO},
    {"Webb Tools",{0, 42, 92, 255},     glyph_webbtools,     CMD_APP_WEBBTOOLS},
    {"scrcpy",    {40, 90, 50, 255},    glyph_scrcpy,        CMD_APP_SCRCPY},
    {"Claude",    {45, 30, 70, 255},    glyph_claude,        CMD_APP_CLAUDE},
    {"About",     {70, 100, 140, 255},  glyph_about,         CMD_APP_ABOUT},
};

/* Webb Tools sub-grid icons */
static const struct {
    const char *label;
    WavkColor bg;
    GlyphFunc glyph;
    int cmd;
} s60_webb_icons[] = {
    {"Terminal",  {0, 42, 92, 255},     glyph_terminal,  CMD_APP_TERMINAL},
    {"SSH",       {40, 120, 60, 255},   glyph_ssh,       CMD_APP_SSH},
    {"VoIP Cfg",  {180, 60, 30, 255},   glyph_voip,      CMD_APP_VOIP},
    {"Scanner",   {200, 40, 40, 255},   glyph_scan,      CMD_APP_SCAN},
    {"Sniffer",   {160, 30, 60, 255},   glyph_sniff,     CMD_APP_SNIFF},
    {"Netcat",    {140, 50, 80, 255},   glyph_nc,        CMD_APP_NC},
    {"ARP Tools", {120, 40, 100, 255},  glyph_arp,       CMD_APP_ARP},
    {"Cracker",   {180, 50, 20, 255},   glyph_crack,     CMD_APP_CRACK},
    {"MITM",      {150, 30, 50, 255},   glyph_mitm,      CMD_APP_MITM},
    {"WiFi Audit",{100, 60, 120, 255},  glyph_wifi_icon, CMD_APP_WIFI},
    {"Exploit",   {80, 20, 20, 255},    glyph_exploit,   CMD_APP_EXPLOIT},
};

#define S60_WEBB_ICON_COUNT (sizeof(s60_webb_icons) / sizeof(s60_webb_icons[0]))

#define S60_ICON_COUNT (sizeof(s60_app_icons) / sizeof(s60_app_icons[0]))

/* ========================================================================
 * main()
 * ======================================================================== */

int main(int argc, char **argv)
{
    int start_view = VIEW_IDLE;
    int grid_scroll_rows = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--apps")) start_view = VIEW_APPS;
        if (!strcmp(argv[i], "--view") && i + 1 < argc)
            start_view = atoi(argv[++i]);
        if (!strcmp(argv[i], "--grid-scroll") && i + 1 < argc)
            grid_scroll_rows = atoi(argv[++i]);
    }

    signal(SIGCHLD, sigchld_handler);

    /* Open framebuffer */
    WavkFB *fb = open_fb_or_virtual();
    if (!fb) {
        fprintf(stderr, "[wavk] Cannot open framebuffer\n");
        return 1;
    }

    wavk_input_set_fb_size(fb->width, fb->height);
    wavk_input_open();

    /* Font directory — try Nokia ROFS2 fonts first, then system */
    const char *font_dir = "/usr/share/fonts";
    if (access("/resource/Fonts/nosnr60.ttf", F_OK) == 0)
        font_dir = "/resource/Fonts";
    else if (access("/usr/share/fonts/nokia/nosnr60.ttf", F_OK) == 0)
        font_dir = "/usr/share/fonts/nokia";

    /* Nokia boot splash — just like the real N8 */
    nokia_boot_splash(fb, font_dir);

    /* Create server */
    g_srv = wavk_server_create(fb, font_dir);
    if (!g_srv) {
        fprintf(stderr, "[wavk] Cannot create server\n");
        return 1;
    }

    /* Create app */
    g_app = wavk_app_create("WebbOS", g_srv);

    /* ---- Idle screen ---- */
    memset(&g_idle, 0, sizeof(g_idle));
    wavk_idle_init(&g_idle, g_srv->font_s60_digital, g_srv->font_s60_title,
                    g_srv->font_s60_small);
    g_idle.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_idle.base.visible = true;
    g_idle.base.draw = idle_draw;
    g_idle.base.handle_touch = idle_touch;
    snprintf(g_idle.operator_name, sizeof(g_idle.operator_name), "WebbOS");
    g_idle.battery_pct = 85;
    g_idle.wifi_bars = 3;
    /* Use S60 skin idle wallpaper */
    if (g_srv->skin && g_srv->skin->bg_idle)
        g_idle.wallpaper = g_srv->skin->bg_idle;

    WavkView v_idle = {
        .id = VIEW_IDLE, .name = "WebbOS",
        .root = (WavkControl *)&g_idle,
        .activate = idle_activate, .deactivate = idle_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_idle);

    /* ---- App menu grid ---- */
    memset(&g_app_grid, 0, sizeof(g_app_grid));
    wavk_grid_init(&g_app_grid, 3, 4, g_srv->font_s60_small);
    g_app_grid.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_app_grid.base.visible = true;
    g_app_grid.base.draw = grid_draw;
    g_app_grid.base.handle_touch = grid_touch;
    g_app_grid.cell_h = WAVK_CLIENT_H / 4;

    /* Load real Nokia S60 icons — Nokia N8 layout (24 apps) */
    static const char *icon_files[] = {
        "phone", "contacts", "messages", "mail", "network", "camera",
        "gallery", "music", "video", "maps", "calendar", "clock",
        "calculator", "notes", "filemanager", "settings", "bluetooth", "profiles",
        "log", "converter", "recorder", "radio", "webbtools", "scrcpy", "claude",
        "about",
    };
    WavkBitmap *app_icons[S60_ICON_COUNT];
    for (int i = 0; i < (int)S60_ICON_COUNT; i++) {
        char path[256];
        snprintf(path, sizeof(path), "/usr/share/avkon/icons/%s.rgba", icon_files[i]);
        app_icons[i] = wavk_rgba_load(path, 64, 64);
        if (!app_icons[i])
            app_icons[i] = create_s60_icon(WAVK_ICON_SIZE, s60_app_icons[i].bg,
                                            s60_app_icons[i].glyph);
    }

    for (int i = 0; i < (int)S60_ICON_COUNT; i++)
        wavk_grid_add(&g_app_grid, s60_app_icons[i].label, app_icons[i],
                       s60_app_icons[i].cmd);

    /* ---- Webb Tools sub-grid ---- */
    static const char *webb_icon_files[] = {
        "terminal", "ssh", "voip", "scanner", "sniffer", "netcat",
        "arp", "cracker", "mitm", "wifi", "exploit",
    };
    memset(&g_webb_tools_grid, 0, sizeof(g_webb_tools_grid));
    wavk_grid_init(&g_webb_tools_grid, 3, 4, g_srv->font_s60_small);
    g_webb_tools_grid.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_webb_tools_grid.base.visible = true;
    g_webb_tools_grid.base.draw = webbtools_draw;
    g_webb_tools_grid.base.handle_touch = webbtools_touch;
    g_webb_tools_grid.cell_h = WAVK_CLIENT_H / 4;

    WavkBitmap *webb_icons[S60_WEBB_ICON_COUNT];
    for (int i = 0; i < (int)S60_WEBB_ICON_COUNT; i++) {
        char path[256];
        snprintf(path, sizeof(path), "/usr/share/avkon/icons/%s.rgba", webb_icon_files[i]);
        webb_icons[i] = wavk_rgba_load(path, 64, 64);
        if (!webb_icons[i])
            webb_icons[i] = create_s60_icon(WAVK_ICON_SIZE, s60_webb_icons[i].bg,
                                             s60_webb_icons[i].glyph);
    }
    for (int i = 0; i < (int)S60_WEBB_ICON_COUNT; i++)
        wavk_grid_add(&g_webb_tools_grid, s60_webb_icons[i].label, webb_icons[i],
                       s60_webb_icons[i].cmd);

    WavkView v_apps = {
        .id = VIEW_APPS, .name = "Applications",
        .root = (WavkControl *)&g_app_grid,
        .activate = apps_activate, .deactivate = apps_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_apps);

    /* ---- Terminal ---- */
    memset(&g_term, 0, sizeof(g_term));
    g_term.pty_master = -1;
    g_term.child_pid = -1;
    g_term.font = g_srv->font_s60_small;
    g_term.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_term.base.visible = true;
    g_term.base.draw = term_draw;
    g_term.base.handle_touch = term_touch;

    WavkView v_term = {
        .id = VIEW_TERMINAL, .name = "Terminal",
        .root = (WavkControl *)&g_term,
        .activate = term_activate, .deactivate = term_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_term);

    /* ---- Settings ---- */
    memset(&g_settings_list, 0, sizeof(g_settings_list));
    wavk_listbox_init(&g_settings_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_settings_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_settings_list.base.visible = true;
    g_settings_list.base.draw = settings_draw;
    g_settings_list.base.handle_touch = settings_touch;

    wavk_listbox_add(&g_settings_list, "WiFi", "WPA2 — Connected", NULL, CMD_SET_WIFI);
    wavk_listbox_add(&g_settings_list, "Bluetooth", "Off", NULL, CMD_SET_BT);
    wavk_listbox_add(&g_settings_list, "Display", "360x640 nHD AMOLED", NULL, CMD_SET_DISPLAY);
    wavk_listbox_add(&g_settings_list, "Sound & Profiles", "General", NULL, CMD_SET_SOUND);
    wavk_listbox_add(&g_settings_list, "Security", "LUKS AES-256-XTS + ASLR", NULL, CMD_SET_SECURITY);
    wavk_listbox_add(&g_settings_list, "Date & Time", "Automatic", NULL, CMD_SET_DATE);
    wavk_listbox_add(&g_settings_list, "Language", "English (UK)", NULL, CMD_SET_LANGUAGE);
    wavk_listbox_add(&g_settings_list, "About Phone", "WebbOS v3.0", NULL, CMD_SET_ABOUT);

    WavkView v_settings = {
        .id = VIEW_SETTINGS, .name = "Settings",
        .root = (WavkControl *)&g_settings_list,
        .activate = settings_activate, .deactivate = settings_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_settings);

    /* ---- Files ---- */
    memset(&g_files_list, 0, sizeof(g_files_list));
    wavk_listbox_init(&g_files_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_files_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_files_list.base.visible = true;
    g_files_list.base.draw = files_draw;
    g_files_list.base.handle_touch = files_touch;

    WavkView v_filemgr = {
        .id = VIEW_FILEMANAGER, .name = "File Mgr",
        .root = (WavkControl *)&g_files_list,
        .activate = files_activate, .deactivate = files_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_filemgr);

    /* ---- Clock ---- */
    memset(&g_clock_view, 0, sizeof(g_clock_view));
    g_clock_view.font_big = g_srv->font_s60_digital;
    g_clock_view.font_date = g_srv->font_s60_title;
    g_clock_view.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_clock_view.base.visible = true;
    g_clock_view.base.draw = clock_draw;
    g_clock_view.base.handle_touch = clock_touch;

    WavkView v_clock = {
        .id = VIEW_CLOCK, .name = "Clock",
        .root = (WavkControl *)&g_clock_view,
        .activate = clock_activate, .deactivate = clock_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_clock);

    /* ---- About ---- */
    memset(&g_about_view, 0, sizeof(g_about_view));
    g_about_view.font_title = g_srv->font_s60_title;
    g_about_view.font_body = g_srv->font_s60_small;
    g_about_view.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_about_view.base.visible = true;
    g_about_view.base.draw = about_draw;
    g_about_view.base.handle_touch = about_touch;

    WavkView v_about = {
        .id = VIEW_ABOUT, .name = "About",
        .root = (WavkControl *)&g_about_view,
        .activate = about_activate, .deactivate = about_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_about);

    /* ---- Phone (VoIP Dialer) ---- */
    memset(&g_phone, 0, sizeof(g_phone));
    g_phone.font_num = g_srv->font_s60_title;
    g_phone.font_key = g_srv->font_s60_regular;
    g_phone.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_phone.base.visible = true;
    g_phone.base.draw = phone_draw;
    g_phone.base.handle_touch = phone_touch;
    WavkView v_phone = {
        .id = VIEW_PHONE, .name = "Phone",
        .root = (WavkControl *)&g_phone,
        .activate = phone_activate, .deactivate = phone_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_phone);

    /* ---- Contacts ---- */
    memset(&g_contacts_list, 0, sizeof(g_contacts_list));
    wavk_listbox_init(&g_contacts_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_contacts_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_contacts_list.base.visible = true;
    g_contacts_list.base.draw = contacts_draw;
    g_contacts_list.base.handle_touch = contacts_touch;
    WavkView v_contacts = {
        .id = VIEW_CONTACTS, .name = "Contacts",
        .root = (WavkControl *)&g_contacts_list,
        .activate = contacts_activate, .deactivate = contacts_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_contacts);

    /* ---- Messaging ---- */
    memset(&g_messaging_list, 0, sizeof(g_messaging_list));
    wavk_listbox_init(&g_messaging_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_messaging_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_messaging_list.base.visible = true;
    g_messaging_list.base.draw = messaging_draw;
    g_messaging_list.base.handle_touch = messaging_touch;
    WavkView v_messaging = {
        .id = VIEW_MESSAGING, .name = "Messaging",
        .root = (WavkControl *)&g_messaging_list,
        .activate = messaging_activate, .deactivate = messaging_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_messaging);

    /* ---- Calculator ---- */
    memset(&g_calc, 0, sizeof(g_calc));
    g_calc.font_display = g_srv->font_s60_title;
    g_calc.font_key = g_srv->font_s60_regular;
    g_calc.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_calc.base.visible = true;
    g_calc.base.draw = calc_draw;
    g_calc.base.handle_touch = calc_touch;
    calc_reset();
    WavkView v_calc = {
        .id = VIEW_CALCULATOR, .name = "Calculator",
        .root = (WavkControl *)&g_calc,
        .activate = calc_activate, .deactivate = calc_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_calc);

    /* ---- Calendar ---- */
    memset(&g_calendar, 0, sizeof(g_calendar));
    g_calendar.font_title = g_srv->font_s60_title;
    g_calendar.font_day = g_srv->font_s60_regular;
    g_calendar.font_small = g_srv->font_s60_small;
    g_calendar.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_calendar.base.visible = true;
    g_calendar.base.draw = calendar_draw;
    g_calendar.base.handle_touch = calendar_touch;
    { time_t now = time(NULL); struct tm *t = localtime(&now);
      g_calendar.year = t->tm_year+1900; g_calendar.month = t->tm_mon+1; }
    WavkView v_calendar = {
        .id = VIEW_CALENDAR, .name = "Calendar",
        .root = (WavkControl *)&g_calendar,
        .activate = calendar_activate, .deactivate = calendar_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_calendar);

    /* ---- Notes ---- */
    memset(&g_notes_list, 0, sizeof(g_notes_list));
    wavk_listbox_init(&g_notes_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_notes_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_notes_list.base.visible = true;
    g_notes_list.base.draw = notes_draw;
    g_notes_list.base.handle_touch = notes_touch;
    WavkView v_notes = {
        .id = VIEW_NOTES, .name = "Notes",
        .root = (WavkControl *)&g_notes_list,
        .activate = notes_activate, .deactivate = notes_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_notes);

    /* ---- Gallery ---- */
    memset(&g_gallery_list, 0, sizeof(g_gallery_list));
    wavk_listbox_init(&g_gallery_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_gallery_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_gallery_list.base.visible = true;
    g_gallery_list.base.draw = gallery_draw;
    g_gallery_list.base.handle_touch = gallery_touch;
    WavkView v_gallery = {
        .id = VIEW_GALLERY, .name = "Gallery",
        .root = (WavkControl *)&g_gallery_list,
        .activate = gallery_activate, .deactivate = gallery_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_gallery);

    /* ---- Music ---- */
    memset(&g_music_list, 0, sizeof(g_music_list));
    wavk_listbox_init(&g_music_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_music_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_music_list.base.visible = true;
    g_music_list.base.draw = music_draw;
    g_music_list.base.handle_touch = music_touch;
    WavkView v_music = {
        .id = VIEW_MUSIC, .name = "Music",
        .root = (WavkControl *)&g_music_list,
        .activate = music_activate, .deactivate = music_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_music);

    /* ---- Videos (custom player placeholder) ---- */
    {
        static StubView g_videos_stub;
        memset(&g_videos_stub, 0, sizeof(g_videos_stub));
        g_videos_stub.app_name = "Videos";
        g_videos_stub.detail_line1 = "1080p HD playback";
        g_videos_stub.detail_line2 = "Copy videos to /home/videos/";
        g_videos_stub.font_title = g_srv->font_s60_title;
        g_videos_stub.font_body = g_srv->font_s60_small;
        g_videos_stub.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
        g_videos_stub.base.visible = true;
        g_videos_stub.base.draw = videos_draw;
        g_videos_stub.base.handle_touch = stub_touch;
        WavkView v_videos = {
            .id = VIEW_VIDEOS, .name = "Videos",
            .root = (WavkControl *)&g_videos_stub,
            .activate = stub_activate_videos, .deactivate = stub_deactivate,
            .handle_command = handle_softkey,
        };
        wavk_app_add_view(g_app, &v_videos);
    }

    /* ---- Profiles ---- */
    memset(&g_profiles, 0, sizeof(g_profiles));
    g_profiles.active_profile = 0;
    g_profiles.font_title = g_srv->font_s60_title;
    g_profiles.font_item = g_srv->font_s60_small;
    g_profiles.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_profiles.base.visible = true;
    g_profiles.base.draw = profiles_draw;
    g_profiles.base.handle_touch = profiles_touch;
    WavkView v_profiles = {
        .id = VIEW_PROFILES, .name = "Profiles",
        .root = (WavkControl *)&g_profiles,
        .activate = profiles_activate, .deactivate = profiles_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_profiles);

    /* ---- Log ---- */
    memset(&g_log_list, 0, sizeof(g_log_list));
    wavk_listbox_init(&g_log_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_log_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_log_list.base.visible = true;
    g_log_list.base.draw = log_draw;
    g_log_list.base.handle_touch = log_touch;
    WavkView v_log = {
        .id = VIEW_LOG, .name = "Log",
        .root = (WavkControl *)&g_log_list,
        .activate = log_activate, .deactivate = log_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_log);

    /* ---- Converter ---- */
    memset(&g_converter, 0, sizeof(g_converter));
    g_converter.font_title = g_srv->font_s60_title;
    g_converter.font_val = g_srv->font_s60_regular;
    g_converter.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_converter.base.visible = true;
    g_converter.base.draw = converter_draw;
    g_converter.base.handle_touch = converter_touch;
    WavkView v_converter = {
        .id = VIEW_CONVERTER, .name = "Converter",
        .root = (WavkControl *)&g_converter,
        .activate = converter_activate, .deactivate = converter_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_converter);

    /* ---- Bluetooth ---- */
    memset(&g_bt_list, 0, sizeof(g_bt_list));
    wavk_listbox_init(&g_bt_list, g_srv->font_s60_regular,
                       g_srv->font_s60_small, true);
    g_bt_list.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H};
    g_bt_list.base.visible = true;
    g_bt_list.base.draw = bt_draw;
    g_bt_list.base.handle_touch = bt_touch;
    WavkView v_bt = {
        .id = VIEW_BLUETOOTH, .name = "Bluetooth",
        .root = (WavkControl *)&g_bt_list,
        .activate = bt_activate, .deactivate = bt_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_bt);

    /* ---- Hardware-dependent views with rich custom draws ---- */
    #define INIT_HW_VIEW(var, vname, vn, d1, d2, vid, afunc, drawfn, touchfn) \
        memset(&var, 0, sizeof(var)); \
        var.app_name = vname; var.detail_line1 = d1; var.detail_line2 = d2; \
        var.font_title = g_srv->font_s60_title; \
        var.font_body = g_srv->font_s60_small; \
        var.base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_CLIENT_H}; \
        var.base.visible = true; var.base.draw = drawfn; \
        var.base.handle_touch = touchfn; { \
        WavkView vn = { .id = vid, .name = vname, \
            .root = (WavkControl *)&var, \
            .activate = afunc, .deactivate = stub_deactivate, \
            .handle_command = handle_softkey }; \
        wavk_app_add_view(g_app, &vn); }

    INIT_HW_VIEW(g_camera_stub, "Camera", v_cam, "12MP Carl Zeiss Tessar",
              "Connect Nokia N8 hardware", VIEW_CAMERA, stub_activate_camera,
              camera_draw, stub_touch);
    INIT_HW_VIEW(g_maps_stub, "Maps", v_maps, "GPS initializing...",
              "Connect Nokia N8 hardware", VIEW_MAPS, stub_activate_maps,
              maps_draw, stub_touch);
    INIT_HW_VIEW(g_radio_stub, "Radio", v_radio, "FM Radio — 87.5 MHz",
              "Connect Nokia N8 hardware", VIEW_RADIO, stub_activate_radio,
              radio_draw, radio_touch);
    INIT_HW_VIEW(g_web_stub, "Web", v_web, "Enter web address",
              "WiFi connection required", VIEW_WEB, stub_activate_web,
              web_draw, stub_touch);
    INIT_HW_VIEW(g_mail_stub, "Mail", v_mail, "No email accounts",
              "Configure in Settings", VIEW_MAIL, stub_activate_mail,
              mail_draw, stub_touch);
    INIT_HW_VIEW(g_recorder_stub, "Recorder", v_rec, "Voice Recorder",
              "Connect Nokia N8 hardware", VIEW_RECORDER, stub_activate_recorder,
              recorder_draw, stub_touch);

    INIT_HW_VIEW(g_scrcpy_stub, "scrcpy", v_scrcpy, "Screen Mirror",
              "VNC server for PC control", VIEW_SCRCPY, scrcpy_activate,
              scrcpy_draw, stub_touch);

    INIT_HW_VIEW(g_claude_stub, "Claude", v_claude, "AI Assistant",
              "Requires WiFi + API key", VIEW_CLAUDE, claude_activate,
              claude_draw, claude_touch);

    /* ---- Webb Tools grid ---- */
    WavkView v_webbtools = {
        .id = VIEW_WEBBTOOLS, .name = "Webb Tools",
        .root = (WavkControl *)&g_webb_tools_grid,
        .activate = webbtools_activate, .deactivate = webbtools_deactivate,
        .handle_command = handle_softkey,
    };
    wavk_app_add_view(g_app, &v_webbtools);

    /* Apply grid scroll if requested */
    if (grid_scroll_rows > 0) {
        int ch = g_app_grid.cell_h > 0 ? g_app_grid.cell_h : (WAVK_CLIENT_H / 4);
        g_app_grid.scroll_offset = grid_scroll_rows * ch;
        fprintf(stderr, "[wavk] grid_scroll: rows=%d ch=%d offset=%d\n",
                grid_scroll_rows, ch, g_app_grid.scroll_offset);
    }

    /* ---- Start on idle screen (or --apps) ---- */
    g_nav_stack[0] = start_view;
    g_nav_depth = 1;
    wavk_app_activate_view(g_app, start_view);

    fprintf(stderr, "[wavk] WebbOS v4.1 Nokia N8 -- %dx%d -- %d views\n",
            fb->width, fb->height, g_app->view_count);
    fprintf(stderr, "[wavk] Nokia N8 apps: Phone, Contacts, Messaging, Mail, Web, Camera,\n");
    fprintf(stderr, "[wavk]   Gallery, Music, Videos, Maps, Calendar, Clock, Calculator,\n");
    fprintf(stderr, "[wavk]   Notes, File Mgr, Settings, Bluetooth, Profiles, Log,\n");
    fprintf(stderr, "[wavk]   Converter, Recorder, Radio, Webb Tools, Terminal, About\n");

    /* Run event loop */
    wavk_app_run(g_app);

    /* Shutdown splash — Nokia style */
    fprintf(stderr, "[wavk] Shutting down...\n");
    wavk_fb_clear(fb, WAVK_COL_BG);
    {
        char spath[256];
        snprintf(spath, sizeof(spath), "%s/nosnr60.ttf", font_dir);
        WavkFont *sf = wavk_font_load(spath, 20.0f);
        if (sf) {
            WavkRect sr = {0, fb->height/2 - 10, fb->width, 20};
            wavk_font_draw_centered(fb, sf, sr, "Shutting down", WAVK_COL_TEXT_DIM);
            wavk_fb_flip(fb);
            usleep(800000);
            wavk_font_free(sf);
        }
    }
    wavk_fb_clear(fb, WAVK_COL_BG);
    wavk_fb_flip(fb);

    /* Cleanup */
    for (int i = 0; i < (int)S60_ICON_COUNT; i++)
        wavk_bitmap_free(app_icons[i]);
    term_stop_shell(&g_term);
    wavk_app_destroy(g_app);
    wavk_server_destroy(g_srv);
    if (fb != &g_virtual_fb) {
        wavk_fb_close(fb);
    } else {
        free(g_virtual_fb.backbuf);
    }

    fprintf(stderr, "[wavk] WebbOS UI exited cleanly\n");
    return 0;
}
