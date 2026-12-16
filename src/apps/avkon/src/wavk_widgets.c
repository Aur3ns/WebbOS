/*
 * wavk_widgets.c — Avkon UI widget implementations for Linux framebuffer
 *
 * Reimplemented from Nokia S60 Avkon/CONE/Eikon headers (EPL).
 * All widgets target Nokia N8 nHD 360x640 AMOLED.
 */

#include "webb_avkon.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <math.h>

/* Utilities and CONE base are in wavk_gfx.c — no duplication */

static int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void snprintf_safe(char *dst, int n, const char *src)
{
    if (!src) { dst[0] = '\0'; return; }
    snprintf(dst, n, "%s", src);
}

/* ========================================================================
 * CEikStatusPane — S60 status bar
 * ======================================================================== */

static void statuspane_draw_signal(WavkFB *fb, int x, int y, int bars)
{
    /* 5 vertical bars of increasing height, S60 style */
    for (int i = 0; i < 5; i++) {
        int bh = 4 + i * 3;  /* heights: 4,7,10,13,16 */
        int bx = x + i * 5;
        int by = y + 20 - bh;
        WavkColor c;
        if (bars < 0) {
            /* no cellular — draw X */
            c = (WavkColor){80, 80, 80, 255};
        } else if (i < bars) {
            c = WAVK_COL_SIGNAL;
        } else {
            c = (WavkColor){60, 60, 70, 255};
        }
        wavk_draw_rect(fb, (WavkRect){bx, by, 3, bh}, c);
    }
}

static void statuspane_draw_wifi(WavkFB *fb, int x, int y, int bars, bool connected)
{
    /* 3 concentric quarter-arcs + center dot */
    WavkColor active = connected ? WAVK_COL_HIGHLIGHT : (WavkColor){60, 60, 70, 255};
    WavkColor dim = (WavkColor){60, 60, 70, 255};
    int cx = x + 10;
    int cy = y + 16;

    /* center dot */
    wavk_draw_circle_fill(fb, cx, cy, 2, bars > 0 ? active : dim);

    /* arcs approximated as partial circles */
    for (int arc = 0; arc < 3; arc++) {
        int r = 5 + arc * 4;
        WavkColor ac = (arc < bars) ? active : dim;
        /* draw upper-right quadrant of circle outline */
        for (int a = 0; a < 90; a += 2) {
            float rad = (float)a * 3.14159f / 180.0f;
            int px = cx + (int)(r * cosf(rad));
            int py = cy - (int)(r * sinf(rad));
            wavk_draw_pixel(fb, px, py, ac);
            if (r > 5) {
                /* thicker arcs */
                wavk_draw_pixel(fb, px + 1, py, ac);
                wavk_draw_pixel(fb, px, py + 1, ac);
            }
        }
    }
}

static void statuspane_draw_battery(WavkFB *fb, int x, int y, int pct)
{
    /* battery outline: 24x12 rect with 2x4 terminal nub */
    WavkColor outline = WAVK_COL_TEXT_DIM;
    wavk_draw_rect_outline(fb, (WavkRect){x, y + 4, 24, 12}, outline, 1);
    wavk_draw_rect(fb, (WavkRect){x + 24, y + 7, 2, 6}, outline);

    /* fill */
    int fill_w = (20 * pct) / 100;
    WavkColor fill;
    if (pct > 30)      fill = WAVK_COL_BATTERY_OK;
    else if (pct > 15) fill = WAVK_COL_BATTERY_LOW;
    else               fill = WAVK_COL_BATTERY_CRIT;
    if (fill_w > 0)
        wavk_draw_rect(fb, (WavkRect){x + 2, y + 6, fill_w, 8}, fill);
}

static void statuspane_draw_bluetooth(WavkFB *fb, int x, int y, bool on)
{
    if (!on) return;
    WavkColor c = WAVK_COL_HIGHLIGHT;
    /* simplified BT rune: vertical line + two chevrons */
    int cx = x + 6;
    wavk_draw_vline(fb, cx, y + 4, 14, c);
    /* upper chevron */
    wavk_draw_line(fb, cx, y + 8, cx + 4, y + 4, c);
    wavk_draw_line(fb, cx + 4, y + 4, cx, y + 11, c);
    /* lower chevron */
    wavk_draw_line(fb, cx, y + 11, cx + 4, y + 18, c);
    wavk_draw_line(fb, cx + 4, y + 18, cx, y + 14, c);
}

static void statuspane_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkStatusPane *sp = (WavkStatusPane *)self;
    WavkRect r = self->rect;

    /* background */
    wavk_draw_rect(fb, r, WAVK_COL_STATUSBAR);
    /* subtle bottom border */
    wavk_draw_hline(fb, r.x, r.y + r.h - 1, r.w, WAVK_COL_SEPARATOR);

    int pad = 8;

    /* left zone: signal + wifi + BT indicators */
    int ix = r.x + pad;
    int iy = r.y + (r.h - 20) / 2;

    statuspane_draw_signal(fb, ix, iy, sp->signal_bars);
    ix += 28;
    statuspane_draw_wifi(fb, ix, iy, sp->wifi_bars, sp->wifi_connected);
    ix += 24;
    statuspane_draw_bluetooth(fb, ix, iy, sp->bluetooth_on);

    /* right zone: battery + clock */
    int rx = r.x + r.w - pad;
    /* clock */
    if (sp->font_status && sp->clock[0]) {
        int cw = wavk_font_text_width(sp->font_status, sp->clock);
        wavk_font_draw(fb, sp->font_status, rx - cw, r.y + (r.h - wavk_font_height(sp->font_status)) / 2,
                        sp->clock, WAVK_COL_TEXT);
        rx -= cw + 8;
    }
    /* battery */
    statuspane_draw_battery(fb, rx - 28, r.y + (r.h - 20) / 2, sp->battery_pct);
    rx -= 36;

    /* center: title */
    if (sp->font_title && sp->title[0]) {
        int left_end = r.x + 100;
        int right_start = rx;
        int title_zone_w = right_start - left_end;
        if (title_zone_w > 20) {
            WavkRect tz = {left_end, r.y, title_zone_w, r.h};
            wavk_font_draw_centered(fb, sp->font_title, tz, sp->title, WAVK_COL_TEXT_TITLE);
        }
    }
}

static bool statuspane_touch(WavkControl *self, WavkEvent ev)
{
    (void)self; (void)ev;
    return false;
}

void wavk_statuspane_init(WavkStatusPane *sp, WavkFont *ftitle, WavkFont *fstatus)
{
    wavk_ctrl_init(&sp->base);
    sp->base.rect = (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_STATUS_H};
    sp->base.draw = statuspane_draw;
    sp->base.handle_touch = statuspane_touch;
    sp->font_title = ftitle;
    sp->font_status = fstatus;
    sp->battery_pct = 100;
    sp->signal_bars = -1;  /* WiFi-only device */
    sp->wifi_bars = 4;
    sp->wifi_connected = true;
    sp->bluetooth_on = false;
    sp->alarm_set = false;
    sp->silent_mode = false;
    snprintf_safe(sp->title, sizeof(sp->title), "WebbOS");
    wavk_statuspane_update_clock(sp);
}

void wavk_statuspane_set_title(WavkStatusPane *sp, const char *title)
{
    snprintf_safe(sp->title, sizeof(sp->title), title);
}

void wavk_statuspane_update_clock(WavkStatusPane *sp)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    snprintf(sp->clock, sizeof(sp->clock), "%02d:%02d", tm->tm_hour, tm->tm_min);
}

/* ========================================================================
 * CAknNavigationDecorator — navigation pane with tabs
 * ======================================================================== */

static void navipane_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkNaviPane *np = (WavkNaviPane *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_NAVI);

    if (np->tab_count == 0 || !np->font) return;

    int tab_w = r.w / np->tab_count;
    for (int i = 0; i < np->tab_count; i++) {
        WavkRect tr = {r.x + i * tab_w, r.y, tab_w, r.h};

        if (i == np->active_tab) {
            /* active tab: highlight background + underline */
            wavk_draw_rect(fb, tr, WAVK_COL_HIGHLIGHT_BG);
            wavk_draw_rect(fb, (WavkRect){tr.x, tr.y + tr.h - 3, tr.w, 3}, WAVK_COL_HIGHLIGHT);
            wavk_font_draw_centered(fb, np->font, tr, np->labels[i], WAVK_COL_TEXT);
        } else {
            wavk_font_draw_centered(fb, np->font, tr, np->labels[i], WAVK_COL_TEXT_DIM);
        }

        /* separator between tabs */
        if (i < np->tab_count - 1)
            wavk_draw_vline(fb, tr.x + tr.w, r.y + 6, r.h - 12, WAVK_COL_SEPARATOR);
    }
}

static bool navipane_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkNaviPane *np = (WavkNaviPane *)self;
    WavkRect r = self->rect;
    if (np->tab_count == 0) return false;

    int tab_w = r.w / np->tab_count;
    int idx = (ev.x - r.x) / tab_w;
    if (idx >= 0 && idx < np->tab_count) {
        np->active_tab = idx;
        return true;
    }
    return false;
}

void wavk_navipane_init(WavkNaviPane *np, WavkFont *f)
{
    wavk_ctrl_init(&np->base);
    np->base.rect = (WavkRect){0, WAVK_STATUS_H, WAVK_SCREEN_W, WAVK_NAVI_H};
    np->base.draw = navipane_draw;
    np->base.handle_touch = navipane_touch;
    np->font = f;
    np->tab_count = 0;
    np->active_tab = 0;
}

void wavk_navipane_add_tab(WavkNaviPane *np, const char *label)
{
    if (np->tab_count >= 8) return;
    snprintf_safe(np->labels[np->tab_count], 32, label);
    np->tab_count++;
}

void wavk_navipane_set_active(WavkNaviPane *np, int idx)
{
    if (idx >= 0 && idx < np->tab_count)
        np->active_tab = idx;
}

/* ========================================================================
 * CEikButtonGroupContainer — softkey bar (LSK / MSK / RSK)
 * ======================================================================== */

static void softkeys_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkSoftkeys *sk = (WavkSoftkeys *)self;
    WavkRect r = self->rect;

    /* dark background with top border */
    wavk_draw_rect(fb, r, WAVK_COL_BG_PANE);
    wavk_draw_hline(fb, r.x, r.y, r.w, WAVK_COL_SEPARATOR);

    if (!sk->font) return;

    int third = r.w / 3;
    int ty = r.y + (r.h - wavk_font_height(sk->font)) / 2;

    /* left softkey */
    if (sk->left_label[0])
        wavk_font_draw(fb, sk->font, r.x + 12, ty, sk->left_label, WAVK_COL_SOFTKEY);

    /* middle softkey */
    if (sk->middle_label[0]) {
        WavkRect mz = {r.x + third, r.y, third, r.h};
        wavk_font_draw_centered(fb, sk->font, mz, sk->middle_label, WAVK_COL_SOFTKEY);
    }

    /* right softkey */
    if (sk->right_label[0]) {
        WavkRect rz = {r.x + 2 * third, r.y, third, r.h};
        wavk_font_draw_right(fb, sk->font, rz, sk->right_label, WAVK_COL_SOFTKEY);
    }
}

static bool softkeys_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkSoftkeys *sk = (WavkSoftkeys *)self;
    WavkRect r = self->rect;
    if (!wavk_rect_contains(r, ev.x, ev.y)) return false;

    int third = r.w / 3;
    int rel_x = ev.x - r.x;
    int cmd = -1;

    if (rel_x < third)
        cmd = sk->left_cmd;
    else if (rel_x < 2 * third)
        cmd = sk->middle_cmd;
    else
        cmd = sk->right_cmd;

    /* store selected command in userdata for retrieval */
    if (cmd >= 0) {
        sk->base.userdata = (void *)(intptr_t)cmd;
        return true;
    }
    return false;
}

void wavk_softkeys_init(WavkSoftkeys *sk, WavkFont *f)
{
    wavk_ctrl_init(&sk->base);
    sk->base.rect = (WavkRect){0, WAVK_SCREEN_H - WAVK_SOFTKEY_H, WAVK_SCREEN_W, WAVK_SOFTKEY_H};
    sk->base.draw = softkeys_draw;
    sk->base.handle_touch = softkeys_touch;
    sk->font = f;
    sk->left_cmd = sk->right_cmd = sk->middle_cmd = -1;
}

void wavk_softkeys_set(WavkSoftkeys *sk, const char *left, int lcmd,
                        const char *right, int rcmd, const char *mid, int mcmd)
{
    snprintf_safe(sk->left_label, 32, left);
    snprintf_safe(sk->right_label, 32, right);
    snprintf_safe(sk->middle_label, 32, mid);
    sk->left_cmd = lcmd;
    sk->right_cmd = rcmd;
    sk->middle_cmd = mcmd;
}

/* ========================================================================
 * CAknSingleStyleListBox / CAknDoubleStyleListBox
 * ======================================================================== */

static void listbox_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkListBox *lb = (WavkListBox *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG_LIST);

    if (!lb->items || lb->count == 0) return;

    int ih = lb->item_height;
    int first_visible = lb->scroll_offset / ih;
    int y_off = -(lb->scroll_offset % ih);

    for (int i = first_visible; i < lb->count; i++) {
        int iy = r.y + y_off + (i - first_visible) * ih;
        if (iy >= r.y + r.h) break;
        if (iy + ih <= r.y) continue;

        WavkListItem *item = &lb->items[i];
        WavkRect ir = {r.x, iy, r.w, ih};

        /* selection highlight */
        if (i == lb->selected_idx) {
            wavk_draw_rect(fb, ir, WAVK_COL_HIGHLIGHT_BG);
            /* left accent bar */
            wavk_draw_rect(fb, (WavkRect){r.x, iy, 3, ih}, WAVK_COL_HIGHLIGHT);
        }

        /* separator */
        wavk_draw_hline(fb, r.x + 12, iy + ih - 1, r.w - 24, WAVK_COL_SEPARATOR);

        int tx = r.x + 12;

        /* icon */
        if (lb->has_icons && item->icon) {
            int icon_y = iy + (ih - WAVK_ICON_SIZE) / 2;
            wavk_bitmap_draw_scaled(fb, (WavkRect){tx, icon_y, WAVK_ICON_SIZE, WAVK_ICON_SIZE},
                                     item->icon);
            tx += WAVK_ICON_SIZE + 10;
        } else if (lb->has_icons) {
            tx += WAVK_ICON_SIZE + 10;
        }

        /* text */
        if (lb->double_line) {
            /* primary: upper half */
            if (lb->font_primary && item->primary[0]) {
                int py = iy + 8;
                WavkColor pc = (i == lb->selected_idx) ? WAVK_COL_TEXT : WAVK_COL_TEXT;
                wavk_font_draw(fb, lb->font_primary, tx, py, item->primary, pc);
            }
            /* secondary: lower half */
            if (lb->font_secondary && item->secondary[0]) {
                int sy = iy + ih / 2 + 2;
                wavk_font_draw(fb, lb->font_secondary, tx, sy, item->secondary, WAVK_COL_TEXT_DIM);
            }
        } else {
            /* single line centered vertically */
            if (lb->font_primary && item->primary[0]) {
                int fh = wavk_font_height(lb->font_primary);
                int py = iy + (ih - fh) / 2;
                wavk_font_draw(fb, lb->font_primary, tx, py, item->primary, WAVK_COL_TEXT);
            }
        }
    }

    /* scrollbar indicator if content overflows */
    int total_h = lb->count * ih;
    if (total_h > r.h) {
        int sb_h = (r.h * r.h) / total_h;
        if (sb_h < 20) sb_h = 20;
        int sb_y = r.y + (lb->scroll_offset * (r.h - sb_h)) / (total_h - r.h);
        wavk_draw_rect_round(fb, (WavkRect){r.x + r.w - 4, sb_y, 3, sb_h}, 1, WAVK_COL_SCROLL);
    }
}

/* kinetic scroll state embedded in userdata */
typedef struct {
    int drag_start_y;
    int drag_start_scroll;
    bool dragging;
    float velocity;
    uint32_t last_move_time;
    int last_move_y;
} ListScrollState;

static bool listbox_touch(WavkControl *self, WavkEvent ev)
{
    WavkListBox *lb = (WavkListBox *)self;
    WavkRect r = self->rect;
    if (!wavk_rect_contains(r, ev.x, ev.y) && ev.type != WAVK_TOUCH_UP)
        return false;

    static ListScrollState ss;  /* ponytail: static single-instance, per-listbox state if multi needed */

    int total_h = lb->count * lb->item_height;
    int max_scroll = total_h - r.h;
    if (max_scroll < 0) max_scroll = 0;

    switch (ev.type) {
    case WAVK_TOUCH_DOWN:
        ss.drag_start_y = ev.y;
        ss.drag_start_scroll = lb->scroll_offset;
        ss.dragging = false;
        ss.velocity = 0;
        ss.last_move_time = ev.timestamp;
        ss.last_move_y = ev.y;
        return true;

    case WAVK_TOUCH_MOVE: {
        int dy = ss.drag_start_y - ev.y;
        if (abs(dy) > 8)
            ss.dragging = true;
        if (ss.dragging) {
            lb->scroll_offset = clamp_i(ss.drag_start_scroll + dy, 0, max_scroll);
            /* velocity for kinetic */
            uint32_t dt = ev.timestamp - ss.last_move_time;
            if (dt > 0)
                ss.velocity = (float)(ss.last_move_y - ev.y) / (float)dt * 16.0f;
            ss.last_move_time = ev.timestamp;
            ss.last_move_y = ev.y;
        }
        return true;
    }

    case WAVK_TOUCH_UP:
        if (!ss.dragging) {
            /* tap — select item */
            int rel_y = ev.y - r.y + lb->scroll_offset;
            int idx = rel_y / lb->item_height;
            if (idx >= 0 && idx < lb->count)
                lb->selected_idx = idx;
        } else {
            /* apply kinetic momentum */
            lb->scroll_offset = clamp_i(lb->scroll_offset + (int)ss.velocity * 4, 0, max_scroll);
        }
        ss.dragging = false;
        return true;

    default:
        break;
    }
    return false;
}

void wavk_listbox_init(WavkListBox *lb, WavkFont *fprim, WavkFont *fsec, bool dbl)
{
    wavk_ctrl_init(&lb->base);
    lb->base.draw = listbox_draw;
    lb->base.handle_touch = listbox_touch;
    lb->items = NULL;
    lb->count = 0;
    lb->capacity = 0;
    lb->scroll_offset = 0;
    lb->selected_idx = 0;
    lb->item_height = dbl ? 72 : WAVK_LIST_ITEM_H;
    lb->double_line = dbl;
    lb->has_icons = true;
    lb->font_primary = fprim;
    lb->font_secondary = fsec;
}

int wavk_listbox_add(WavkListBox *lb, const char *primary, const char *secondary,
                      WavkBitmap *icon, int cmd)
{
    if (lb->count >= lb->capacity) {
        int newcap = lb->capacity ? lb->capacity * 2 : 16;
        WavkListItem *newitems = realloc(lb->items, newcap * sizeof(WavkListItem));
        if (!newitems) return -1;
        lb->items = newitems;
        lb->capacity = newcap;
    }
    WavkListItem *item = &lb->items[lb->count];
    memset(item, 0, sizeof(WavkListItem));
    snprintf_safe(item->primary, sizeof(item->primary), primary);
    snprintf_safe(item->secondary, sizeof(item->secondary), secondary);
    item->icon = icon;
    item->cmd = cmd;
    return lb->count++;
}

void wavk_listbox_clear(WavkListBox *lb)
{
    lb->count = 0;
    lb->scroll_offset = 0;
    lb->selected_idx = 0;
}

void wavk_listbox_scroll_to(WavkListBox *lb, int idx)
{
    if (idx < 0 || idx >= lb->count) return;
    lb->scroll_offset = idx * lb->item_height;
    int max_scroll = lb->count * lb->item_height - lb->base.rect.h;
    if (max_scroll < 0) max_scroll = 0;
    lb->scroll_offset = clamp_i(lb->scroll_offset, 0, max_scroll);
}

/* ========================================================================
 * CAknGrid — icon grid (app launcher)
 * ======================================================================== */

static void grid_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkGrid *g = (WavkGrid *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_BG);

    if (g->count == 0) return;

    int cw = g->cell_w;
    int ch = g->cell_h;
    int icon_sz = WAVK_ICON_LARGE;

    for (int i = 0; i < g->count; i++) {
        int col = i % g->cols;
        int row = i / g->cols;
        int cx = r.x + col * cw;
        int cy = r.y + row * ch - g->scroll_offset;

        if (cy + ch <= r.y || cy >= r.y + r.h) continue;

        WavkRect cell = {cx, cy, cw, ch};

        /* selection highlight */
        if (i == g->selected_idx) {
            WavkRect hl = wavk_rect_inset(cell, 4, 4);
            wavk_draw_rect_round(fb, hl, 8, WAVK_COL_HIGHLIGHT_BG);
        }

        /* icon centered horizontally in cell */
        int icon_x = cx + (cw - icon_sz) / 2;
        int icon_y = cy + 10;
        if (g->items[i].icon) {
            wavk_bitmap_draw_scaled(fb, (WavkRect){icon_x, icon_y, icon_sz, icon_sz},
                                     g->items[i].icon);
        } else {
            /* placeholder icon: rounded rect with first letter */
            WavkRect pr = {icon_x, icon_y, icon_sz, icon_sz};
            wavk_draw_rect_round(fb, pr, 12, WAVK_COL_ICON_DEFAULT);
            if (g->font && g->items[i].label[0]) {
                char initial[2] = {g->items[i].label[0], '\0'};
                wavk_font_draw_centered(fb, g->font, pr, initial, WAVK_COL_BG);
            }
        }

        /* label below icon */
        if (g->font && g->items[i].label[0]) {
            WavkRect lr = {cx, cy + icon_sz + 14, cw, ch - icon_sz - 14};
            wavk_font_draw_centered(fb, g->font, lr, g->items[i].label, WAVK_COL_TEXT_DIM);
        }
    }
}

static bool grid_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkGrid *g = (WavkGrid *)self;
    WavkRect r = self->rect;
    if (!wavk_rect_contains(r, ev.x, ev.y)) return false;

    int col = (ev.x - r.x) / g->cell_w;
    int row = (ev.y - r.y + g->scroll_offset) / g->cell_h;
    int idx = row * g->cols + col;

    if (col >= 0 && col < g->cols && idx >= 0 && idx < g->count) {
        g->selected_idx = idx;
        g->base.userdata = (void *)(intptr_t)g->items[idx].cmd;
        return true;
    }
    return false;
}

void wavk_grid_init(WavkGrid *g, int cols, int rows, WavkFont *f)
{
    wavk_ctrl_init(&g->base);
    g->base.draw = grid_draw;
    g->base.handle_touch = grid_touch;
    g->count = 0;
    g->cols = cols;
    g->rows = rows;
    g->selected_idx = 0;
    g->scroll_offset = 0;
    g->font = f;
    /* compute cell size from available client area */
    g->cell_w = WAVK_SCREEN_W / cols;
    g->cell_h = WAVK_CLIENT_H / rows;
}

int wavk_grid_add(WavkGrid *g, const char *label, WavkBitmap *icon, int cmd)
{
    if (g->count >= 64) return -1;
    WavkGridItem *item = &g->items[g->count];
    snprintf_safe(item->label, sizeof(item->label), label);
    item->icon = icon;
    item->cmd = cmd;
    return g->count++;
}

/* ========================================================================
 * CAknPopupList — modal popup menu
 * ======================================================================== */

static void popup_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkPopup *p = (WavkPopup *)self;
    if (!p->visible) return;

    /* semi-transparent overlay */
    wavk_draw_rect(fb, (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H},
                   (WavkColor){0, 0, 0, 160});

    /* popup box centered */
    int pw = WAVK_SCREEN_W - 40;
    int item_h = 48;
    int heading_h = p->heading[0] ? 48 : 0;
    int ph = heading_h + p->count * item_h + 16;
    int px = 20;
    int py = (WAVK_SCREEN_H - ph) / 2;

    WavkRect box = {px, py, pw, ph};

    /* background + border with rounded corners */
    wavk_draw_rect_round(fb, box, 12, WAVK_COL_POPUP_BG);
    wavk_draw_rect_round_outline(fb, box, 12, WAVK_COL_POPUP_BORDER, 1);

    int y = py + 8;

    /* heading */
    if (p->heading[0] && p->font_heading) {
        WavkRect hr = {px, y, pw, heading_h};
        wavk_font_draw_centered(fb, p->font_heading, hr, p->heading, WAVK_COL_TEXT);
        y += heading_h;
        wavk_draw_hline(fb, px + 16, y - 1, pw - 32, WAVK_COL_SEPARATOR);
    }

    /* items */
    for (int i = 0; i < p->count; i++) {
        WavkRect ir = {px + 8, y, pw - 16, item_h};

        if (i == p->selected) {
            wavk_draw_rect_round(fb, ir, 6, WAVK_COL_HIGHLIGHT_BG);
        }

        if (p->font_items) {
            WavkColor tc = (i == p->selected) ? WAVK_COL_TEXT : WAVK_COL_TEXT_DIM;
            wavk_font_draw(fb, p->font_items, ir.x + 12,
                            ir.y + (ir.h - wavk_font_height(p->font_items)) / 2,
                            p->items[i].primary, tc);
        }

        if (i < p->count - 1)
            wavk_draw_hline(fb, px + 24, y + item_h - 1, pw - 48, WAVK_COL_SEPARATOR);

        y += item_h;
    }
}

static bool popup_touch(WavkControl *self, WavkEvent ev)
{
    WavkPopup *p = (WavkPopup *)self;
    if (!p->visible) return false;
    if (ev.type != WAVK_TOUCH_DOWN) return true; /* consume all events when modal */

    int pw = WAVK_SCREEN_W - 40;
    int item_h = 48;
    int heading_h = p->heading[0] ? 48 : 0;
    int ph = heading_h + p->count * item_h + 16;
    int px = 20;
    int py = (WAVK_SCREEN_H - ph) / 2;

    WavkRect box = {px, py, pw, ph};
    if (!wavk_rect_contains(box, ev.x, ev.y)) {
        /* tap outside dismisses */
        p->visible = false;
        p->selected = -1;
        return true;
    }

    /* hit test items */
    int iy = py + 8 + heading_h;
    for (int i = 0; i < p->count; i++) {
        WavkRect ir = {px + 8, iy, pw - 16, item_h};
        if (wavk_rect_contains(ir, ev.x, ev.y)) {
            p->selected = i;
            p->visible = false;
            return true;
        }
        iy += item_h;
    }
    return true;
}

void wavk_popup_init(WavkPopup *p, const char *heading, WavkFont *fh, WavkFont *fi)
{
    wavk_ctrl_init(&p->base);
    p->base.rect = (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H};
    p->base.draw = popup_draw;
    p->base.handle_touch = popup_touch;
    snprintf_safe(p->heading, sizeof(p->heading), heading);
    p->count = 0;
    p->selected = -1;
    p->visible = false;
    p->font_heading = fh;
    p->font_items = fi;
}

int wavk_popup_add_item(WavkPopup *p, const char *text, int cmd)
{
    if (p->count >= 16) return -1;
    WavkListItem *item = &p->items[p->count];
    memset(item, 0, sizeof(WavkListItem));
    snprintf_safe(item->primary, sizeof(item->primary), text);
    item->cmd = cmd;
    return p->count++;
}

int wavk_popup_show(WavkPopup *p)
{
    p->visible = true;
    p->selected = -1;
    return 0;
}

/* ========================================================================
 * CAknDialog / CAknForm — form dialog
 * ======================================================================== */

static void dialog_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkDialog *d = (WavkDialog *)self;
    WavkRect r = self->rect;

    /* overlay */
    wavk_draw_rect(fb, (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H},
                   (WavkColor){0, 0, 0, 140});

    /* dialog box */
    int dw = WAVK_SCREEN_W - 32;
    int field_h = 56;
    int title_h = 52;
    int dh = title_h + d->field_count * field_h + 24;
    int dx = 16;
    int dy = (WAVK_SCREEN_H - dh) / 2;

    WavkRect box = {dx, dy, dw, dh};
    wavk_draw_rect_round(fb, box, 10, WAVK_COL_POPUP_BG);
    wavk_draw_rect_round_outline(fb, box, 10, WAVK_COL_POPUP_BORDER, 1);

    /* title */
    if (d->font_title && d->title[0]) {
        WavkRect tr = {dx, dy, dw, title_h};
        wavk_font_draw_centered(fb, d->font_title, tr, d->title, WAVK_COL_TEXT);
        wavk_draw_hline(fb, dx + 16, dy + title_h - 1, dw - 32, WAVK_COL_SEPARATOR);
    }

    /* fields */
    int fy = dy + title_h + 4;
    for (int i = 0; i < d->field_count; i++) {
        WavkField *f = &d->fields[i];
        WavkRect fr = {dx + 16, fy, dw - 32, field_h};
        bool focused = (i == d->focus_field);

        /* label */
        if (d->font_label && f->label[0]) {
            wavk_font_draw(fb, d->font_label, fr.x, fr.y + 4, f->label, WAVK_COL_TEXT_DIM);
        }

        /* input field background */
        int label_h = d->font_label ? wavk_font_height(d->font_label) + 6 : 16;
        WavkRect input_r = {fr.x, fr.y + label_h, fr.w, field_h - label_h - 4};
        WavkColor ibg = focused ? (WavkColor){40, 40, 50, 255} : (WavkColor){30, 30, 36, 255};
        wavk_draw_rect_round(fb, input_r, 4, ibg);
        if (focused)
            wavk_draw_rect_round_outline(fb, input_r, 4, WAVK_COL_HIGHLIGHT, 1);

        /* value */
        if (d->font_value) {
            const char *display;
            char masked[128];

            if (f->type == WAVK_FIELD_PASSWORD && f->value[0]) {
                int len = (int)strlen(f->value);
                if (len > 127) len = 127;
                memset(masked, '*', len);
                masked[len] = '\0';
                display = masked;
            } else if (f->type == WAVK_FIELD_CHOICE) {
                display = (f->choice_sel >= 0 && f->choice_sel < f->choice_count)
                          ? f->choices[f->choice_sel] : "";
            } else {
                display = f->value;
            }

            wavk_font_draw(fb, d->font_value, input_r.x + 8,
                            input_r.y + (input_r.h - wavk_font_height(d->font_value)) / 2,
                            display, WAVK_COL_TEXT);

            /* cursor blink for focused text fields */
            if (focused && f->type != WAVK_FIELD_CHOICE) {
                uint32_t t = wavk_tick_ms();
                if ((t / 500) & 1) {
                    int cw = wavk_font_text_width(d->font_value, display);
                    int cur_x = input_r.x + 8 + cw + 1;
                    int cur_y = input_r.y + 4;
                    wavk_draw_vline(fb, cur_x, cur_y, input_r.h - 8, WAVK_COL_HIGHLIGHT);
                }
            }
        }

        fy += field_h;
    }
}

static bool dialog_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return true; /* modal — consume all */
    WavkDialog *d = (WavkDialog *)self;

    int dw = WAVK_SCREEN_W - 32;
    int field_h = 56;
    int title_h = 52;
    int dh = title_h + d->field_count * field_h + 24;
    int dx = 16;
    int dy = (WAVK_SCREEN_H - dh) / 2;

    WavkRect box = {dx, dy, dw, dh};
    if (!wavk_rect_contains(box, ev.x, ev.y)) {
        d->confirmed = false;
        d->base.visible = false;
        return true;
    }

    /* hit test fields to focus */
    int fy = dy + title_h + 4;
    for (int i = 0; i < d->field_count; i++) {
        WavkRect fr = {dx + 16, fy, dw - 32, field_h};
        if (wavk_rect_contains(fr, ev.x, ev.y)) {
            d->focus_field = i;
            /* cycle choice fields on tap */
            WavkField *f = &d->fields[i];
            if (f->type == WAVK_FIELD_CHOICE && f->choice_count > 0)
                f->choice_sel = (f->choice_sel + 1) % f->choice_count;
            return true;
        }
        fy += field_h;
    }
    return true;
}

void wavk_dialog_init(WavkDialog *d, const char *title, WavkFont *ft, WavkFont *fl, WavkFont *fv)
{
    wavk_ctrl_init(&d->base);
    d->base.rect = (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H};
    d->base.draw = dialog_draw;
    d->base.handle_touch = dialog_touch;
    snprintf_safe(d->title, sizeof(d->title), title);
    d->field_count = 0;
    d->focus_field = 0;
    d->confirmed = false;
    d->font_title = ft;
    d->font_label = fl;
    d->font_value = fv;
}

int wavk_dialog_add_field(WavkDialog *d, WavkFieldType type, const char *label, const char *def)
{
    if (d->field_count >= 16) return -1;
    WavkField *f = &d->fields[d->field_count];
    memset(f, 0, sizeof(WavkField));
    f->type = type;
    snprintf_safe(f->label, sizeof(f->label), label);
    snprintf_safe(f->value, sizeof(f->value), def);
    f->choice_sel = -1;
    return d->field_count++;
}

/* ========================================================================
 * CAknToolbar — horizontal touch toolbar
 * ======================================================================== */

static void toolbar_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkToolbar *tb = (WavkToolbar *)self;
    WavkRect r = self->rect;

    wavk_draw_rect(fb, r, WAVK_COL_TOOLBAR_BG);
    wavk_draw_hline(fb, r.x, r.y, r.w, WAVK_COL_SEPARATOR);

    if (tb->count == 0) return;

    int btn_w = r.w / tb->count;
    for (int i = 0; i < tb->count; i++) {
        WavkToolbarBtn *b = &tb->buttons[i];
        WavkRect br = {r.x + i * btn_w, r.y, btn_w, r.h};

        WavkColor tc = b->enabled ? WAVK_COL_TEXT : (WavkColor){80, 80, 80, 255};

        /* icon */
        if (b->icon) {
            int isz = 28;
            int ix = br.x + (btn_w - isz) / 2;
            int iy = br.y + 4;
            wavk_bitmap_draw_scaled(fb, (WavkRect){ix, iy, isz, isz}, b->icon);
        }

        /* label */
        if (tb->font && b->label[0]) {
            WavkRect lr = {br.x, br.y + r.h - 20, btn_w, 18};
            wavk_font_draw_centered(fb, tb->font, lr, b->label, tc);
        }

        /* separator */
        if (i < tb->count - 1)
            wavk_draw_vline(fb, br.x + btn_w, r.y + 8, r.h - 16, WAVK_COL_SEPARATOR);
    }
}

static bool toolbar_touch(WavkControl *self, WavkEvent ev)
{
    if (ev.type != WAVK_TOUCH_DOWN) return false;
    WavkToolbar *tb = (WavkToolbar *)self;
    WavkRect r = self->rect;
    if (!wavk_rect_contains(r, ev.x, ev.y)) return false;

    int btn_w = r.w / (tb->count ? tb->count : 1);
    int idx = (ev.x - r.x) / btn_w;
    if (idx >= 0 && idx < tb->count && tb->buttons[idx].enabled) {
        tb->base.userdata = (void *)(intptr_t)tb->buttons[idx].cmd;
        return true;
    }
    return false;
}

void wavk_toolbar_init(WavkToolbar *tb, WavkFont *f)
{
    wavk_ctrl_init(&tb->base);
    tb->base.draw = toolbar_draw;
    tb->base.handle_touch = toolbar_touch;
    tb->count = 0;
    tb->font = f;
}

int wavk_toolbar_add(WavkToolbar *tb, const char *label, WavkBitmap *icon, int cmd)
{
    if (tb->count >= 8) return -1;
    WavkToolbarBtn *b = &tb->buttons[tb->count];
    snprintf_safe(b->label, sizeof(b->label), label);
    b->icon = icon;
    b->cmd = cmd;
    b->enabled = true;
    return tb->count++;
}

/* ========================================================================
 * CAknNotificationDialog — toast notification
 * ======================================================================== */

static void notif_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkNotification *n = (WavkNotification *)self;
    if (!n->text[0] || n->show_time == 0) return;

    uint32_t elapsed = wavk_tick_ms() - n->show_time;
    if (n->timeout_ms > 0 && elapsed > (uint32_t)n->timeout_ms + 300)
        return; /* fully hidden */

    /* slide animation: 0-200ms slide in, timeout-ms..+300ms slide out */
    int notif_h = 60;
    int y_target = WAVK_STATUS_H + 4;
    int y_hidden = -notif_h;
    int y;

    if (elapsed < 200) {
        /* slide in */
        float t = (float)elapsed / 200.0f;
        y = y_hidden + (int)((y_target - y_hidden) * t);
    } else if (n->timeout_ms > 0 && elapsed > (uint32_t)n->timeout_ms) {
        /* slide out */
        float t = (float)(elapsed - n->timeout_ms) / 300.0f;
        if (t > 1.0f) t = 1.0f;
        y = y_target + (int)((y_hidden - y_target) * t);
    } else {
        y = y_target;
    }

    WavkRect box = {12, y, WAVK_SCREEN_W - 24, notif_h};
    wavk_draw_rect_round(fb, box, 10, WAVK_COL_POPUP_BG);
    wavk_draw_rect_round_outline(fb, box, 10, WAVK_COL_HIGHLIGHT, 1);

    int tx = box.x + 12;

    /* icon */
    if (n->icon) {
        wavk_bitmap_draw_scaled(fb, (WavkRect){tx, box.y + 10, 40, 40}, n->icon);
        tx += 50;
    }

    /* text */
    if (n->font) {
        int fh = wavk_font_height(n->font);
        if (n->secondary[0]) {
            wavk_font_draw(fb, n->font, tx, box.y + 8, n->text, WAVK_COL_TEXT);
            wavk_font_draw(fb, n->font, tx, box.y + 8 + fh + 2, n->secondary, WAVK_COL_TEXT_DIM);
        } else {
            wavk_font_draw(fb, n->font, tx, box.y + (notif_h - fh) / 2, n->text, WAVK_COL_TEXT);
        }
    }
}

static bool notif_touch(WavkControl *self, WavkEvent ev)
{
    /* tap to dismiss */
    WavkNotification *n = (WavkNotification *)self;
    if (ev.type == WAVK_TOUCH_DOWN && n->show_time != 0) {
        uint32_t elapsed = wavk_tick_ms() - n->show_time;
        if (n->timeout_ms <= 0 || elapsed <= (uint32_t)n->timeout_ms) {
            /* force slide-out now */
            n->show_time = wavk_tick_ms() - n->timeout_ms;
            return true;
        }
    }
    return false;
}

void wavk_notif_init(WavkNotification *n, WavkFont *f)
{
    wavk_ctrl_init(&n->base);
    n->base.rect = (WavkRect){0, 0, WAVK_SCREEN_W, 80};
    n->base.draw = notif_draw;
    n->base.handle_touch = notif_touch;
    n->font = f;
    n->show_time = 0;
    n->timeout_ms = 3000;
}

void wavk_notif_show(WavkNotification *n, const char *text, const char *sub,
                      WavkBitmap *icon, int timeout_ms)
{
    snprintf_safe(n->text, sizeof(n->text), text);
    snprintf_safe(n->secondary, sizeof(n->secondary), sub);
    n->icon = icon;
    n->timeout_ms = timeout_ms;
    n->show_time = wavk_tick_ms();
}

/* ========================================================================
 * Virtual Keyboard — S60 5th Ed touch QWERTY
 * ======================================================================== */

static const char *vkb_rows_lower[4] = {
    "qwertyuiop",
    "asdfghjkl",
    "zxcvbnm",
    " "
};

static const char *vkb_rows_upper[4] = {
    "QWERTYUIOP",
    "ASDFGHJKL",
    "ZXCVBNM",
    " "
};

static const char *vkb_rows_symbols[4] = {
    "1234567890",
    "@#$%&*-+=",
    "()!?/\\:;",
    " "
};

static void vkb_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkVKB *kb = (WavkVKB *)self;
    if (!kb->visible) return;

    WavkRect r = self->rect;
    wavk_draw_rect(fb, r, (WavkColor){18, 18, 22, 245});
    wavk_draw_hline(fb, r.x, r.y, r.w, WAVK_COL_SEPARATOR);

    if (!kb->font) return;

    const char **rows = kb->symbols ? vkb_rows_symbols :
                        (kb->shift ? vkb_rows_upper : vkb_rows_lower);

    int row_h = (r.h - 44) / 4; /* 44px for bottom control row */
    int fh = wavk_font_height(kb->font);

    for (int row = 0; row < 4; row++) {
        const char *keys = rows[row];
        int nkeys = (int)strlen(keys);

        if (row == 3) {
            /* bottom row: special keys */
            /* Shift | Space (wide) | Backspace | Enter */
            int y = r.y + row * row_h;
            int bw = 60;
            int space_w = r.w - 4 * bw;

            /* Shift */
            WavkRect sr = {r.x, y, bw, row_h};
            wavk_draw_rect_round(fb, wavk_rect_inset(sr, 2, 2), 4,
                                  kb->shift ? WAVK_COL_HIGHLIGHT : (WavkColor){40, 40, 48, 255});
            wavk_font_draw_centered(fb, kb->font, sr, kb->shift ? "ABC" : "abc", WAVK_COL_TEXT);

            /* Symbols */
            WavkRect symr = {r.x + bw, y, bw, row_h};
            wavk_draw_rect_round(fb, wavk_rect_inset(symr, 2, 2), 4,
                                  kb->symbols ? WAVK_COL_HIGHLIGHT : (WavkColor){40, 40, 48, 255});
            wavk_font_draw_centered(fb, kb->font, symr, "!@#", WAVK_COL_TEXT);

            /* Space */
            WavkRect spc = {r.x + 2 * bw, y, space_w, row_h};
            wavk_draw_rect_round(fb, wavk_rect_inset(spc, 2, 2), 4, (WavkColor){50, 50, 58, 255});
            wavk_font_draw_centered(fb, kb->font, spc, "space", WAVK_COL_TEXT_DIM);

            /* Backspace */
            WavkRect bsr = {r.x + 2 * bw + space_w, y, bw, row_h};
            wavk_draw_rect_round(fb, wavk_rect_inset(bsr, 2, 2), 4, (WavkColor){60, 30, 30, 255});
            wavk_font_draw_centered(fb, kb->font, bsr, "<x", WAVK_COL_TEXT);

            /* Enter */
            WavkRect enr = {r.x + 3 * bw + space_w, y, bw, row_h};
            wavk_draw_rect_round(fb, wavk_rect_inset(enr, 2, 2), 4, WAVK_COL_HIGHLIGHT);
            wavk_font_draw_centered(fb, kb->font, enr, "OK", WAVK_COL_TEXT);
            continue;
        }

        if (nkeys == 0) continue;
        int key_w = r.w / nkeys;
        int x_offset = (r.w - nkeys * key_w) / 2; /* center the row */
        int y = r.y + row * row_h;

        for (int k = 0; k < nkeys; k++) {
            int kx = r.x + x_offset + k * key_w;
            WavkRect kr = {kx, y, key_w, row_h};

            /* key background */
            wavk_draw_rect_round(fb, wavk_rect_inset(kr, 2, 2), 4, (WavkColor){40, 40, 48, 255});

            /* key label */
            char lbl[2] = {keys[k], '\0'};
            wavk_font_draw_centered(fb, kb->font, kr, lbl, WAVK_COL_TEXT);
        }
    }
}

static bool vkb_touch(WavkControl *self, WavkEvent ev)
{
    WavkVKB *kb = (WavkVKB *)self;
    if (!kb->visible || ev.type != WAVK_TOUCH_DOWN) return false;

    WavkRect r = self->rect;
    if (!wavk_rect_contains(r, ev.x, ev.y)) return false;

    const char **rows = kb->symbols ? vkb_rows_symbols :
                        (kb->shift ? vkb_rows_upper : vkb_rows_lower);

    int row_h = (r.h - 44) / 4;
    int row = (ev.y - r.y) / row_h;
    if (row < 0) row = 0;
    if (row > 3) row = 3;

    if (row == 3) {
        /* bottom control row */
        int bw = 60;
        int space_w = r.w - 4 * bw;
        int rx = ev.x - r.x;

        if (rx < bw) {
            /* shift toggle */
            kb->shift = !kb->shift;
            kb->symbols = false;
        } else if (rx < 2 * bw) {
            /* symbols toggle */
            kb->symbols = !kb->symbols;
            kb->shift = false;
        } else if (rx < 2 * bw + space_w) {
            /* space */
            if (kb->cursor < 255) {
                kb->buf[kb->cursor++] = ' ';
                kb->buf[kb->cursor] = '\0';
            }
        } else if (rx < 3 * bw + space_w) {
            /* backspace */
            if (kb->cursor > 0) {
                kb->buf[--kb->cursor] = '\0';
            }
        } else {
            /* enter — commit text */
            if (kb->on_text)
                kb->on_text(kb->buf, kb->callback_ctx);
        }
        return true;
    }

    /* regular key row */
    const char *keys = rows[row];
    int nkeys = (int)strlen(keys);
    if (nkeys == 0) return true;

    int key_w = r.w / nkeys;
    int x_offset = (r.w - nkeys * key_w) / 2;
    int kidx = (ev.x - r.x - x_offset) / key_w;
    if (kidx < 0) kidx = 0;
    if (kidx >= nkeys) kidx = nkeys - 1;

    char ch = keys[kidx];
    if (kb->cursor < 255) {
        kb->buf[kb->cursor++] = ch;
        kb->buf[kb->cursor] = '\0';
    }

    /* auto-unshift after one character */
    if (kb->shift && !kb->symbols)
        kb->shift = false;

    return true;
}

void wavk_vkb_init(WavkVKB *kb, WavkFont *f)
{
    wavk_ctrl_init(&kb->base);
    int vkb_h = (int)(WAVK_SCREEN_H * 0.40f);
    kb->base.rect = (WavkRect){0, WAVK_SCREEN_H - vkb_h, WAVK_SCREEN_W, vkb_h};
    kb->base.draw = vkb_draw;
    kb->base.handle_touch = vkb_touch;
    kb->visible = false;
    kb->shift = false;
    kb->symbols = false;
    kb->buf[0] = '\0';
    kb->cursor = 0;
    kb->font = f;
    kb->on_text = NULL;
    kb->callback_ctx = NULL;
}

void wavk_vkb_show(WavkVKB *kb)
{
    kb->visible = true;
}

void wavk_vkb_hide(WavkVKB *kb)
{
    kb->visible = false;
}

/* ========================================================================
 * CEikScrollBar — thin scrollbar indicator
 * ======================================================================== */

static void scrollbar_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkScrollbar *sb = (WavkScrollbar *)self;
    if (sb->total_range <= sb->visible_range) return; /* no scroll needed */

    WavkRect r = self->rect;
    int track_len = sb->vertical ? r.h : r.w;

    /* thumb size proportional to visible/total */
    int thumb_len = (sb->visible_range * track_len) / sb->total_range;
    if (thumb_len < 16) thumb_len = 16;

    /* thumb position */
    int max_pos = sb->total_range - sb->visible_range;
    if (max_pos <= 0) max_pos = 1;
    int thumb_offset = (sb->position * (track_len - thumb_len)) / max_pos;

    WavkRect thumb;
    if (sb->vertical) {
        thumb = (WavkRect){r.x, r.y + thumb_offset, r.w, thumb_len};
    } else {
        thumb = (WavkRect){r.x + thumb_offset, r.y, thumb_len, r.h};
    }

    WavkColor c = sb->dragging ? WAVK_COL_HIGHLIGHT : WAVK_COL_SCROLL;
    wavk_draw_rect_round(fb, thumb, 2, c);
}

static bool scrollbar_touch(WavkControl *self, WavkEvent ev)
{
    WavkScrollbar *sb = (WavkScrollbar *)self;
    WavkRect r = self->rect;

    if (ev.type == WAVK_TOUCH_DOWN && wavk_rect_contains(r, ev.x, ev.y)) {
        sb->dragging = true;
        return true;
    }
    if (ev.type == WAVK_TOUCH_MOVE && sb->dragging) {
        int track_len = sb->vertical ? r.h : r.w;
        int rel = sb->vertical ? (ev.y - r.y) : (ev.x - r.x);
        int max_pos = sb->total_range - sb->visible_range;
        sb->position = clamp_i((rel * max_pos) / track_len, 0, max_pos);
        return true;
    }
    if (ev.type == WAVK_TOUCH_UP) {
        sb->dragging = false;
        return true;
    }
    return false;
}

void wavk_scrollbar_init(WavkScrollbar *sb, bool vertical)
{
    wavk_ctrl_init(&sb->base);
    sb->base.draw = scrollbar_draw;
    sb->base.handle_touch = scrollbar_touch;
    sb->vertical = vertical;
    sb->total_range = 100;
    sb->visible_range = 100;
    sb->position = 0;
    sb->dragging = false;
    /* default: thin bar on right edge */
    if (vertical)
        sb->base.rect = (WavkRect){WAVK_SCREEN_W - 4, WAVK_STATUS_H, 4, WAVK_CLIENT_H};
    else
        sb->base.rect = (WavkRect){0, WAVK_SCREEN_H - WAVK_SOFTKEY_H - 4, WAVK_SCREEN_W, 4};
}

void wavk_scrollbar_update(WavkScrollbar *sb, int total, int visible, int pos)
{
    sb->total_range = total > 0 ? total : 1;
    sb->visible_range = visible > 0 ? visible : 1;
    sb->position = clamp_i(pos, 0, sb->total_range - sb->visible_range);
}

/* ========================================================================
 * WavkIdleScreen — S60 idle/home screen
 * ======================================================================== */

static void idle_draw(WavkControl *self, WavkFB *fb, WavkRect clip)
{
    WavkIdleScreen *idle = (WavkIdleScreen *)self;
    WavkRect r = self->rect;

    /* wallpaper or black */
    if (idle->wallpaper) {
        wavk_bitmap_draw_scaled(fb, r, idle->wallpaper);
    } else {
        wavk_draw_rect(fb, r, WAVK_COL_BG);
    }

    /* dark gradient overlay at bottom for text readability */
    int grad_h = r.h / 3;
    wavk_draw_gradient_v(fb, (WavkRect){r.x, r.y + r.h - grad_h, r.w, grad_h},
                          (WavkColor){0, 0, 0, 0}, (WavkColor){0, 0, 0, 200});

    /* large digital clock — centered upper third */
    if (idle->font_clock && idle->time_str[0]) {
        int cw = wavk_font_text_width(idle->font_clock, idle->time_str);
        int ch = wavk_font_height(idle->font_clock);
        int cx = r.x + (r.w - cw) / 2;
        int cy = r.y + r.h / 3 - ch / 2;
        wavk_font_draw(fb, idle->font_clock, cx, cy, idle->time_str, WAVK_COL_TEXT);
    }

    /* date below clock */
    if (idle->font_date && idle->date_str[0]) {
        int dw = wavk_font_text_width(idle->font_date, idle->date_str);
        int dh = wavk_font_height(idle->font_date);
        int dx = r.x + (r.w - dw) / 2;
        int dy = r.y + r.h / 3 + wavk_font_height(idle->font_clock ? idle->font_clock : idle->font_date) / 2 + 12;
        wavk_font_draw(fb, idle->font_date, dx, dy, idle->date_str, WAVK_COL_TEXT_DIM);
    }

    /* operator / WiFi network name — bottom area */
    if (idle->font_info && idle->operator_name[0]) {
        int ow = wavk_font_text_width(idle->font_info, idle->operator_name);
        int ox = r.x + (r.w - ow) / 2;
        int oy = r.y + r.h - 80;
        wavk_font_draw(fb, idle->font_info, ox, oy, idle->operator_name, WAVK_COL_TEXT_DIM);
    }

    /* swipe-up indicator at very bottom */
    if (idle->font_info) {
        const char *hint = "swipe up to unlock";
        int hw = wavk_font_text_width(idle->font_info, hint);
        int hx = r.x + (r.w - hw) / 2;
        /* pulsing alpha via sin */
        uint32_t t = wavk_tick_ms();
        float pulse = 0.5f + 0.5f * sinf((float)t / 1000.0f * 3.14159f);
        uint8_t alpha = (uint8_t)(100 + (int)(155 * pulse));
        wavk_font_draw(fb, idle->font_info, hx, r.y + r.h - 32, hint,
                        wavk_color_alpha(WAVK_COL_TEXT_DIM, alpha));
    }

    /* small up-arrow chevron */
    int ax = r.x + r.w / 2;
    int ay = r.y + r.h - 48;
    wavk_draw_line(fb, ax - 12, ay + 8, ax, ay, WAVK_COL_TEXT_DIM);
    wavk_draw_line(fb, ax, ay, ax + 12, ay + 8, WAVK_COL_TEXT_DIM);
}

static bool idle_touch(WavkControl *self, WavkEvent ev)
{
    /* detect swipe up gesture — store start y on DOWN, check on UP */
    static int touch_start_y = -1;
    if (ev.type == WAVK_TOUCH_DOWN) {
        touch_start_y = ev.y;
        return true;
    }
    if (ev.type == WAVK_TOUCH_UP && touch_start_y >= 0) {
        int dy = touch_start_y - ev.y;
        touch_start_y = -1;
        if (dy > 80) {
            /* swipe up detected — signal unlock via userdata */
            self->userdata = (void *)1;
            return true;
        }
    }
    return false;
}

void wavk_idle_init(WavkIdleScreen *idle, WavkFont *fclock, WavkFont *fdate, WavkFont *finfo)
{
    wavk_ctrl_init(&idle->base);
    idle->base.rect = (WavkRect){0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H};
    idle->base.draw = idle_draw;
    idle->base.handle_touch = idle_touch;
    idle->font_clock = fclock;
    idle->font_date = fdate;
    idle->font_info = finfo;
    idle->wallpaper = NULL;
    idle->battery_pct = 100;
    idle->wifi_bars = 4;
    snprintf_safe(idle->operator_name, sizeof(idle->operator_name), "WebbOS WiFi");
    wavk_idle_update(idle);
}

void wavk_idle_update(WavkIdleScreen *idle)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    snprintf(idle->time_str, sizeof(idle->time_str), "%02d:%02d", tm->tm_hour, tm->tm_min);

    static const char *months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    static const char *days[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    snprintf(idle->date_str, sizeof(idle->date_str), "%s %d %s %d",
             days[tm->tm_wday], tm->tm_mday, months[tm->tm_mon], 1900 + tm->tm_year);
}

/* ========================================================================
 * WServ Lite — single-process window compositor
 * ======================================================================== */

WavkServer *wavk_server_create(WavkFB *fb, const char *font_dir)
{
    WavkServer *srv = calloc(1, sizeof(WavkServer));
    if (!srv) return NULL;
    srv->fb = fb;

    /* load S60 fonts from Nokia ROFS2 TTF directory */
    char path[256];

    /* try Nokia S60 Sans (nosnr60.ttf = Nokia Sans Regular) */
    snprintf(path, sizeof(path), "%s/nosnr60.ttf", font_dir);
    srv->font_s60_regular = wavk_font_load(path, 18.0f);
    srv->font_s60_small = wavk_font_load(path, 14.0f);
    srv->font_s60_title = wavk_font_load(path, 22.0f);
    srv->font_s60_large = wavk_font_load(path, 28.0f);

    /* Nokia Sans Bold for headings */
    snprintf(path, sizeof(path), "%s/nstsb60.ttf", font_dir);
    if (!srv->font_s60_title)
        srv->font_s60_title = wavk_font_load(path, 22.0f);
    if (!srv->font_s60_large)
        srv->font_s60_large = wavk_font_load(path, 28.0f);

    /* S60 digital clock font */
    snprintf(path, sizeof(path), "%s/S60ZDIGI.ttf", font_dir);
    srv->font_s60_digital = wavk_font_load(path, 56.0f);
    if (!srv->font_s60_digital) {
        snprintf(path, sizeof(path), "%s/nosnr60.ttf", font_dir);
        srv->font_s60_digital = wavk_font_load(path, 56.0f);
    }

    /* Load S60 skin textures */
    snprintf(path, sizeof(path), "%s/../skins", font_dir);
    srv->skin = wavk_skin_load(path);
    if (!srv->skin) {
        /* Try alternate path */
        srv->skin = wavk_skin_load("/usr/share/avkon/skins");
    }

    /* init chrome */
    wavk_statuspane_init(&srv->status_pane, srv->font_s60_title, srv->font_s60_small);
    wavk_softkeys_init(&srv->softkeys, srv->font_s60_regular);
    wavk_navipane_init(&srv->navi_pane, srv->font_s60_small);
    wavk_notif_init(&srv->notification, srv->font_s60_regular);
    wavk_vkb_init(&srv->vkb, srv->font_s60_regular);

    srv->window_count = 0;
    srv->active_window = -1;
    srv->running = true;

    return srv;
}

void wavk_server_destroy(WavkServer *srv)
{
    if (!srv) return;
    wavk_font_free(srv->font_s60_regular);
    wavk_font_free(srv->font_s60_small);
    wavk_font_free(srv->font_s60_title);
    wavk_font_free(srv->font_s60_large);
    wavk_font_free(srv->font_s60_digital);
    wavk_skin_free(srv->skin);
    free(srv);
}

int wavk_server_add_window(WavkServer *srv, const char *name, WavkRect r,
                            WavkControl *root, int z)
{
    if (srv->window_count >= WAVK_MAX_WINDOWS) return -1;
    int id = srv->window_count;
    WavkWindow *w = &srv->windows[id];
    w->rect = r;
    w->root_control = root;
    w->z_order = z;
    w->visible = true;
    w->needs_redraw = true;
    snprintf_safe(w->name, sizeof(w->name), name);
    if (root)
        root->rect = r;
    srv->window_count++;
    srv->active_window = id;
    return id;
}

void wavk_server_remove_window(WavkServer *srv, int id)
{
    if (id < 0 || id >= srv->window_count) return;
    srv->windows[id].visible = false;
    srv->windows[id].root_control = NULL;
    if (srv->active_window == id) {
        srv->active_window = -1;
        for (int i = srv->window_count - 1; i >= 0; i--) {
            if (srv->windows[i].visible) {
                srv->active_window = i;
                break;
            }
        }
    }
}

static int window_z_cmp(const void *a, const void *b)
{
    const int *ia = a, *ib = b;
    /* sort indices by z_order ascending */
    return 0; /* ponytail: stable order, z-sort if >8 windows */
}

void wavk_server_redraw(WavkServer *srv)
{
    WavkFB *fb = srv->fb;
    wavk_fb_clear(fb, WAVK_COL_BG);

    /* Draw S60 skin background */
    if (srv->skin) {
        WavkRect client = {0, WAVK_STATUS_H, WAVK_SCREEN_W,
                          WAVK_SCREEN_H - WAVK_STATUS_H - WAVK_SOFTKEY_H};
        wavk_skin_draw_bg(fb, srv->skin, client);
    }

    /* draw windows back-to-front */
    for (int i = 0; i < srv->window_count; i++) {
        WavkWindow *w = &srv->windows[i];
        if (!w->visible || !w->root_control) continue;
        wavk_ctrl_draw_tree(w->root_control, fb, w->rect);
    }

    /* draw chrome on top */
    WavkRect screen = {0, 0, WAVK_SCREEN_W, WAVK_SCREEN_H};
    wavk_ctrl_draw_tree(&srv->status_pane.base, fb, screen);
    wavk_ctrl_draw_tree(&srv->navi_pane.base, fb, screen);
    wavk_ctrl_draw_tree(&srv->softkeys.base, fb, screen);
    wavk_ctrl_draw_tree(&srv->notification.base, fb, screen);

    /* VKB on top of everything */
    if (srv->vkb.visible)
        wavk_ctrl_draw_tree(&srv->vkb.base, fb, screen);

    wavk_fb_flip(fb);
    srv->frame_count++;
}

void wavk_server_run(WavkServer *srv)
{
    srv->running = true;
    srv->last_tick = wavk_tick_ms();

    while (srv->running) {
        uint32_t now = wavk_tick_ms();

        /* update clock every second */
        if (now - srv->last_tick >= 1000) {
            wavk_statuspane_update_clock(&srv->status_pane);
            srv->last_tick = now;
        }

        /* poll input */
        WavkEvent ev = wavk_input_poll(16); /* ~60fps target */

        if (ev.type != WAVK_NONE) {
            /* VKB gets priority when visible */
            bool handled = false;
            if (srv->vkb.visible)
                handled = wavk_ctrl_dispatch_touch(&srv->vkb.base, ev);

            /* notification tap-to-dismiss */
            if (!handled)
                handled = wavk_ctrl_dispatch_touch(&srv->notification.base, ev);

            /* chrome */
            if (!handled)
                handled = wavk_ctrl_dispatch_touch(&srv->softkeys.base, ev);
            if (!handled)
                handled = wavk_ctrl_dispatch_touch(&srv->navi_pane.base, ev);
            if (!handled)
                handled = wavk_ctrl_dispatch_touch(&srv->status_pane.base, ev);

            /* active window */
            if (!handled && srv->active_window >= 0) {
                WavkWindow *aw = &srv->windows[srv->active_window];
                if (aw->visible && aw->root_control)
                    wavk_ctrl_dispatch_touch(aw->root_control, ev);
            }
        }

        wavk_server_redraw(srv);
    }
}

void wavk_server_quit(WavkServer *srv)
{
    srv->running = false;
}

/* ========================================================================
 * App framework (CAknApplication / CAknAppUi / CAknView)
 * ======================================================================== */

WavkApp *wavk_app_create(const char *name, WavkServer *srv)
{
    WavkApp *app = calloc(1, sizeof(WavkApp));
    if (!app) return NULL;
    app->server = srv;
    snprintf_safe(app->name, sizeof(app->name), name);
    app->view_count = 0;
    app->active_view = -1;
    return app;
}

void wavk_app_destroy(WavkApp *app)
{
    if (!app) return;
    free(app);
}

int wavk_app_add_view(WavkApp *app, WavkView *view)
{
    if (app->view_count >= WAVK_MAX_VIEWS) return -1;
    app->views[app->view_count] = *view;
    return app->view_count++;
}

void wavk_app_activate_view(WavkApp *app, int view_id)
{
    /* deactivate current */
    if (app->active_view >= 0 && app->active_view < app->view_count) {
        WavkView *cur = &app->views[app->active_view];
        if (cur->deactivate)
            cur->deactivate(cur, app->server);
        if (app->active_view >= 0)
            wavk_server_remove_window(app->server, app->active_view);
    }

    /* find and activate new */
    for (int i = 0; i < app->view_count; i++) {
        if (app->views[i].id == view_id) {
            app->active_view = i;
            WavkView *v = &app->views[i];
            if (v->activate)
                v->activate(v, app->server);
            if (v->root) {
                WavkRect client = {0, WAVK_STATUS_H + WAVK_NAVI_H,
                                   WAVK_SCREEN_W, WAVK_CLIENT_H - WAVK_NAVI_H};
                wavk_server_add_window(app->server, v->name, client, v->root, 0);
            }
            wavk_statuspane_set_title(&app->server->status_pane, v->name);
            return;
        }
    }
}

void wavk_app_run(WavkApp *app)
{
    if (app->view_count > 0 && app->active_view < 0)
        wavk_app_activate_view(app, app->views[0].id);
    wavk_server_run(app->server);
}
