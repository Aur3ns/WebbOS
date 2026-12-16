#ifndef WEBB_AVKON_H
#define WEBB_AVKON_H

#include <stdint.h>
#include <stdbool.h>

/*
 * WebbAvkon — Nokia S60 Avkon UI adapted for Linux framebuffer
 *
 * Reimplemented from 1322 Nokia Avkon headers (EPL).
 * Graphics pipeline ported from Symbian WServ/BitGDI/FBS sources.
 * Uses Nokia S60 TTF fonts and MBM/MIF skin assets from ROFS2.
 *
 * Target: Nokia N8 RM-596 — 360x640 nHD AMOLED, capacitive touch
 */

/* Display constants — Nokia N8 nHD */
#define WAVK_SCREEN_W        360
#define WAVK_SCREEN_H        640
#define WAVK_STATUS_H         56   /* S60 status pane height */
#define WAVK_SOFTKEY_H        64   /* S60 CBA (softkey bar) height */
#define WAVK_NAVI_H           40   /* Navigation pane height */
#define WAVK_CLIENT_Y         (WAVK_STATUS_H)
#define WAVK_CLIENT_H         (WAVK_SCREEN_H - WAVK_STATUS_H - WAVK_SOFTKEY_H)
#define WAVK_TAB_H            32
#define WAVK_LIST_ITEM_H      64   /* Standard list row height */
#define WAVK_GRID_COLS         3
#define WAVK_GRID_ROWS         3
#define WAVK_ICON_SIZE        40   /* Standard icon size */
#define WAVK_ICON_LARGE       64
#define WAVK_TOOLBAR_H        56

/* S60 5th Ed color palette — Nokia "Starter" theme */
typedef struct {
    uint8_t r, g, b, a;
} WavkColor;

#define WAVK_COL_BG           (WavkColor){0, 0, 0, 255}         /* AMOLED black */
#define WAVK_COL_BG_PANE      (WavkColor){20, 20, 24, 255}      /* Dark panel */
#define WAVK_COL_BG_LIST      (WavkColor){28, 28, 32, 255}      /* List background */
#define WAVK_COL_TEXT          (WavkColor){255, 255, 255, 255}   /* Primary text */
#define WAVK_COL_TEXT_DIM      (WavkColor){180, 180, 185, 255}   /* Secondary text */
#define WAVK_COL_TEXT_TITLE    (WavkColor){255, 255, 255, 255}   /* Title pane */
#define WAVK_COL_HIGHLIGHT     (WavkColor){0, 162, 232, 255}     /* S60 blue highlight */
#define WAVK_COL_HIGHLIGHT_BG  (WavkColor){0, 80, 130, 200}      /* Selection bg */
#define WAVK_COL_SOFTKEY       (WavkColor){140, 200, 255, 255}   /* Softkey text */
#define WAVK_COL_SEPARATOR     (WavkColor){60, 60, 70, 255}      /* List separator */
#define WAVK_COL_STATUSBAR     (WavkColor){10, 10, 14, 240}      /* Status pane bg */
#define WAVK_COL_NAVI          (WavkColor){15, 15, 20, 240}      /* Navi pane bg */
#define WAVK_COL_TOOLBAR_BG    (WavkColor){25, 25, 30, 240}      /* Toolbar bg */
#define WAVK_COL_POPUP_BG      (WavkColor){35, 35, 42, 245}      /* Popup background */
#define WAVK_COL_POPUP_BORDER  (WavkColor){80, 80, 100, 255}     /* Popup border */
#define WAVK_COL_SCROLL        (WavkColor){100, 100, 120, 180}   /* Scrollbar */
#define WAVK_COL_ICON_DEFAULT  (WavkColor){0, 162, 232, 255}     /* Default icon tint */
#define WAVK_COL_BATTERY_OK    (WavkColor){100, 220, 100, 255}
#define WAVK_COL_BATTERY_LOW   (WavkColor){255, 180, 0, 255}
#define WAVK_COL_BATTERY_CRIT  (WavkColor){255, 60, 60, 255}
#define WAVK_COL_SIGNAL        (WavkColor){255, 255, 255, 255}

/* Rect (matches Symbian TRect) */
typedef struct {
    int x, y, w, h;
} WavkRect;

/* Point (matches Symbian TPoint) */
typedef struct {
    int x, y;
} WavkPoint;

/* Size (matches Symbian TSize) */
typedef struct {
    int w, h;
} WavkSize;

/* ========== Framebuffer (ported from Symbian SCDV/screendriver) ========== */

typedef struct {
    int fd;
    uint32_t *pixels;       /* mmap'd framebuffer */
    int width, height;
    int stride;             /* bytes per line */
    int bpp;                /* bits per pixel (16 or 32) */
    uint32_t *backbuf;      /* double-buffer (malloc'd) */
    bool dirty;
} WavkFB;

WavkFB *wavk_fb_open(const char *dev);
void    wavk_fb_close(WavkFB *fb);
void    wavk_fb_flip(WavkFB *fb);
void    wavk_fb_clear(WavkFB *fb, WavkColor c);

/* ========== BitGDI primitives (ported from Symbian CFbsBitGc) ========== */

void wavk_draw_pixel(WavkFB *fb, int x, int y, WavkColor c);
void wavk_draw_rect(WavkFB *fb, WavkRect r, WavkColor c);
void wavk_draw_rect_outline(WavkFB *fb, WavkRect r, WavkColor c, int thick);
void wavk_draw_rect_round(WavkFB *fb, WavkRect r, int radius, WavkColor c);
void wavk_draw_rect_round_outline(WavkFB *fb, WavkRect r, int radius, WavkColor c, int thick);
void wavk_draw_line(WavkFB *fb, int x0, int y0, int x1, int y1, WavkColor c);
void wavk_draw_hline(WavkFB *fb, int x, int y, int w, WavkColor c);
void wavk_draw_vline(WavkFB *fb, int x, int y, int h, WavkColor c);
void wavk_draw_circle(WavkFB *fb, int cx, int cy, int r, WavkColor c);
void wavk_draw_circle_fill(WavkFB *fb, int cx, int cy, int r, WavkColor c);
void wavk_draw_gradient_v(WavkFB *fb, WavkRect r, WavkColor top, WavkColor bottom);
void wavk_draw_gradient_h(WavkFB *fb, WavkRect r, WavkColor left, WavkColor right);
void wavk_blit_alpha(WavkFB *fb, int dx, int dy, const uint32_t *src, int sw, int sh, int spitch);

/* ========== FBS — Font rendering (TrueType via stb_truetype) ========== */

typedef struct WavkFont WavkFont;

WavkFont *wavk_font_load(const char *ttf_path, float size_px);
void      wavk_font_free(WavkFont *f);
void      wavk_font_draw(WavkFB *fb, WavkFont *f, int x, int y, const char *text, WavkColor c);
void      wavk_font_draw_centered(WavkFB *fb, WavkFont *f, WavkRect r, const char *text, WavkColor c);
void      wavk_font_draw_right(WavkFB *fb, WavkFont *f, WavkRect r, const char *text, WavkColor c);
int       wavk_font_text_width(WavkFont *f, const char *text);
int       wavk_font_height(WavkFont *f);

/* ========== MBM/MIF asset loader (Symbian Multi-Bitmap) ========== */

typedef struct {
    uint32_t *pixels;
    int w, h;
} WavkBitmap;

WavkBitmap *wavk_mbm_load(const char *path, int index);
int         wavk_mbm_count(const char *path);
WavkBitmap *wavk_mif_load(const char *path, int index);
WavkBitmap *wavk_rgba_load(const char *path, int w, int h);
void        wavk_bitmap_free(WavkBitmap *bmp);
void        wavk_bitmap_draw(WavkFB *fb, int x, int y, WavkBitmap *bmp);
void        wavk_bitmap_draw_scaled(WavkFB *fb, WavkRect dst, WavkBitmap *bmp);

/* ========== S60 Skin Theme ========== */

typedef struct {
    WavkBitmap *bg_main;        /* Main area background (143x111 → scaled to screen) */
    WavkBitmap *bg_main_mask;   /* Alpha mask for main bg */
    WavkBitmap *bg_idle;        /* Idle screen background */
    WavkBitmap *bg_idle_mask;
    WavkBitmap *status_bar;     /* Status bar texture (24x226) */
    WavkBitmap *status_mask;
    WavkBitmap *panel_top;      /* Top panel (166x101) */
    WavkBitmap *panel_top_mask;
    WavkBitmap *panel_bottom;   /* Bottom panel (166x101) */
    WavkBitmap *panel_btm_mask;
    char skin_dir[256];
} WavkSkin;

WavkSkin *wavk_skin_load(const char *skin_dir);
void      wavk_skin_free(WavkSkin *skin);
void      wavk_skin_draw_bg(WavkFB *fb, WavkSkin *skin, WavkRect area);

/* ========== Touch input (Linux /dev/input) ========== */

typedef enum {
    WAVK_TOUCH_DOWN,
    WAVK_TOUCH_UP,
    WAVK_TOUCH_MOVE,
    WAVK_KEY_PRESS,
    WAVK_KEY_RELEASE,
    WAVK_TIMER,
    WAVK_NONE
} WavkEventType;

typedef struct {
    WavkEventType type;
    int x, y;           /* touch coords or 0 */
    int key;            /* keycode or 0 */
    uint32_t timestamp; /* ms */
} WavkEvent;

int       wavk_input_open(void);
void      wavk_input_close(void);
void      wavk_input_set_fb_size(int w, int h);
WavkEvent wavk_input_poll(int timeout_ms);

/* ========== CONE — Control Environment (from CCoeControl) ========== */

typedef struct WavkControl WavkControl;

typedef void (*WavkDrawFunc)(WavkControl *self, WavkFB *fb, WavkRect clip);
typedef bool (*WavkTouchFunc)(WavkControl *self, WavkEvent ev);
typedef void (*WavkSizeFunc)(WavkControl *self, WavkRect newrect);
typedef void (*WavkDestroyFunc)(WavkControl *self);

#define WAVK_MAX_CHILDREN 32

struct WavkControl {
    WavkRect       rect;
    WavkControl   *parent;
    WavkControl   *children[WAVK_MAX_CHILDREN];
    int            child_count;
    bool           visible;
    bool           focusable;
    bool           focused;
    int            id;
    void          *userdata;

    /* Virtual function table (matches Symbian CCoeControl virtuals) */
    WavkDrawFunc    draw;
    WavkTouchFunc   handle_touch;
    WavkSizeFunc    size_changed;
    WavkDestroyFunc destroy;
};

void wavk_ctrl_init(WavkControl *c);
void wavk_ctrl_add_child(WavkControl *parent, WavkControl *child);
void wavk_ctrl_remove_child(WavkControl *parent, WavkControl *child);
void wavk_ctrl_draw_tree(WavkControl *root, WavkFB *fb, WavkRect clip);
bool wavk_ctrl_dispatch_touch(WavkControl *root, WavkEvent ev);
WavkControl *wavk_ctrl_hit_test(WavkControl *root, int x, int y);

/* ========== Avkon Widgets (from CAkn* headers) ========== */

/* CEikStatusPane — top bar with signal, battery, clock, title */
typedef struct {
    WavkControl base;
    char title[64];
    int  battery_pct;
    int  signal_bars;      /* 0-5, -1 = no cellular (WiFi only) */
    int  wifi_bars;        /* 0-4 */
    bool wifi_connected;
    bool bluetooth_on;
    bool alarm_set;
    bool silent_mode;
    char clock[6];         /* HH:MM */
    WavkFont *font_title;
    WavkFont *font_status;
} WavkStatusPane;

void wavk_statuspane_init(WavkStatusPane *sp, WavkFont *ftitle, WavkFont *fstatus);
void wavk_statuspane_set_title(WavkStatusPane *sp, const char *title);
void wavk_statuspane_update_clock(WavkStatusPane *sp);

/* CAknNavigationDecorator — navigation pane (tabs, breadcrumb) */
typedef struct {
    WavkControl base;
    char labels[8][32];
    int  tab_count;
    int  active_tab;
    WavkFont *font;
} WavkNaviPane;

void wavk_navipane_init(WavkNaviPane *np, WavkFont *f);
void wavk_navipane_add_tab(WavkNaviPane *np, const char *label);
void wavk_navipane_set_active(WavkNaviPane *np, int idx);

/* CEikButtonGroupContainer — softkey bar (LSK, RSK, MSK) */
typedef struct {
    WavkControl base;
    char left_label[32];   /* Left Softkey */
    char right_label[32];  /* Right Softkey */
    char middle_label[32]; /* Middle Softkey (5-way select) */
    WavkFont *font;
    int  left_cmd;
    int  right_cmd;
    int  middle_cmd;
} WavkSoftkeys;

void wavk_softkeys_init(WavkSoftkeys *sk, WavkFont *f);
void wavk_softkeys_set(WavkSoftkeys *sk, const char *left, int lcmd,
                        const char *right, int rcmd, const char *mid, int mcmd);

/* CAknSingleStyleListBox / CAknDoubleStyleListBox — list views */
typedef struct {
    char primary[128];
    char secondary[64];
    WavkBitmap *icon;
    int  cmd;
    bool selected;
} WavkListItem;

typedef struct {
    WavkControl base;
    WavkListItem *items;
    int  count;
    int  capacity;
    int  scroll_offset;    /* px scrolled */
    int  selected_idx;
    int  item_height;
    bool double_line;      /* CAknDoubleStyleListBox mode */
    bool has_icons;
    WavkFont *font_primary;
    WavkFont *font_secondary;
} WavkListBox;

void wavk_listbox_init(WavkListBox *lb, WavkFont *fprim, WavkFont *fsec, bool dbl);
int  wavk_listbox_add(WavkListBox *lb, const char *primary, const char *secondary,
                       WavkBitmap *icon, int cmd);
void wavk_listbox_clear(WavkListBox *lb);
void wavk_listbox_scroll_to(WavkListBox *lb, int idx);

/* CAknGrid — icon grid (home screen app launcher) */
typedef struct {
    char label[32];
    WavkBitmap *icon;
    int  cmd;
} WavkGridItem;

typedef struct {
    WavkControl base;
    WavkGridItem items[64];
    int  count;
    int  cols, rows;
    int  selected_idx;
    int  scroll_offset;
    int  cell_w, cell_h;
    WavkFont *font;
} WavkGrid;

void wavk_grid_init(WavkGrid *g, int cols, int rows, WavkFont *f);
int  wavk_grid_add(WavkGrid *g, const char *label, WavkBitmap *icon, int cmd);

/* CAknPopupList — popup menu/selection */
typedef struct {
    WavkControl base;
    char heading[64];
    WavkListItem items[16];
    int  count;
    int  selected;
    bool visible;
    WavkFont *font_heading;
    WavkFont *font_items;
} WavkPopup;

void wavk_popup_init(WavkPopup *p, const char *heading, WavkFont *fh, WavkFont *fi);
int  wavk_popup_add_item(WavkPopup *p, const char *text, int cmd);
int  wavk_popup_show(WavkPopup *p);

/* CAknDialog / CAknForm — dialog boxes */
typedef enum {
    WAVK_FIELD_TEXT,
    WAVK_FIELD_NUMBER,
    WAVK_FIELD_PASSWORD,
    WAVK_FIELD_CHOICE
} WavkFieldType;

typedef struct {
    WavkFieldType type;
    char label[32];
    char value[128];
    char choices[8][32];
    int  choice_count;
    int  choice_sel;
} WavkField;

typedef struct {
    WavkControl base;
    char title[64];
    WavkField fields[16];
    int  field_count;
    int  focus_field;
    bool confirmed;
    WavkFont *font_title;
    WavkFont *font_label;
    WavkFont *font_value;
} WavkDialog;

void wavk_dialog_init(WavkDialog *d, const char *title, WavkFont *ft, WavkFont *fl, WavkFont *fv);
int  wavk_dialog_add_field(WavkDialog *d, WavkFieldType type, const char *label, const char *def);

/* CAknToolbar — touch toolbar */
typedef struct {
    char label[16];
    WavkBitmap *icon;
    int  cmd;
    bool enabled;
} WavkToolbarBtn;

typedef struct {
    WavkControl base;
    WavkToolbarBtn buttons[8];
    int  count;
    WavkFont *font;
} WavkToolbar;

void wavk_toolbar_init(WavkToolbar *tb, WavkFont *f);
int  wavk_toolbar_add(WavkToolbar *tb, const char *label, WavkBitmap *icon, int cmd);

/* CAknNotificationDialog — notification popup */
typedef struct {
    WavkControl base;
    char text[128];
    char secondary[64];
    WavkBitmap *icon;
    int  timeout_ms;
    uint32_t show_time;
    WavkFont *font;
} WavkNotification;

void wavk_notif_init(WavkNotification *n, WavkFont *f);
void wavk_notif_show(WavkNotification *n, const char *text, const char *sub,
                      WavkBitmap *icon, int timeout_ms);

/* Virtual keyboard (S60 5th Ed touch QWERTY) */
typedef struct {
    WavkControl base;
    bool visible;
    bool shift;
    bool symbols;
    char buf[256];
    int  cursor;
    WavkFont *font;
    void (*on_text)(const char *buf, void *ctx);
    void *callback_ctx;
} WavkVKB;

void wavk_vkb_init(WavkVKB *kb, WavkFont *f);
void wavk_vkb_show(WavkVKB *kb);
void wavk_vkb_hide(WavkVKB *kb);

/* Scrollbar (matches CEikScrollBar) */
typedef struct {
    WavkControl base;
    int  total_range;
    int  visible_range;
    int  position;
    bool vertical;
    bool dragging;
} WavkScrollbar;

void wavk_scrollbar_init(WavkScrollbar *sb, bool vertical);
void wavk_scrollbar_update(WavkScrollbar *sb, int total, int visible, int pos);

/* ========== WServ Lite — single-process window compositor ========== */

typedef struct WavkWindow WavkWindow;

#define WAVK_MAX_WINDOWS 32

struct WavkWindow {
    WavkRect    rect;
    WavkControl *root_control;
    int         z_order;
    bool        visible;
    bool        needs_redraw;
    char        name[32];
};

typedef struct {
    WavkFB        *fb;
    WavkWindow     windows[WAVK_MAX_WINDOWS];
    int            window_count;
    WavkFont      *font_s60_regular;    /* S60 Sans Regular ~18px */
    WavkFont      *font_s60_small;      /* S60 Sans Small ~14px */
    WavkFont      *font_s60_title;      /* S60 Sans Title ~22px */
    WavkFont      *font_s60_large;      /* S60 Sans Large ~28px */
    WavkFont      *font_s60_digital;    /* Clock font */
    int            active_window;
    bool           running;
    uint32_t       frame_count;
    uint32_t       last_tick;            /* ms */

    /* Avkon chrome */
    WavkStatusPane    status_pane;
    WavkSoftkeys      softkeys;
    WavkNaviPane       navi_pane;
    WavkNotification   notification;
    WavkVKB            vkb;
    WavkSkin          *skin;         /* S60 skin theme textures */
} WavkServer;

WavkServer *wavk_server_create(WavkFB *fb, const char *font_dir);
void        wavk_server_destroy(WavkServer *srv);
int         wavk_server_add_window(WavkServer *srv, const char *name, WavkRect r,
                                    WavkControl *root, int z);
void        wavk_server_remove_window(WavkServer *srv, int id);
void        wavk_server_redraw(WavkServer *srv);
void        wavk_server_run(WavkServer *srv);    /* main event loop */
void        wavk_server_quit(WavkServer *srv);

/* ========== App framework (matches CAknApplication/CAknAppUi/CAknView) ========== */

typedef struct WavkApp WavkApp;
typedef struct WavkView WavkView;

#define WAVK_MAX_VIEWS 32

struct WavkView {
    int          id;
    char         name[32];
    WavkControl *root;
    void        (*activate)(WavkView *v, WavkServer *srv);
    void        (*deactivate)(WavkView *v, WavkServer *srv);
    void        (*handle_command)(WavkView *v, int cmd);
    void        *userdata;
};

struct WavkApp {
    WavkServer   *server;
    WavkView      views[WAVK_MAX_VIEWS];
    int           view_count;
    int           active_view;
    char          name[32];
};

WavkApp *wavk_app_create(const char *name, WavkServer *srv);
void     wavk_app_destroy(WavkApp *app);
int      wavk_app_add_view(WavkApp *app, WavkView *view);
void     wavk_app_activate_view(WavkApp *app, int view_id);
void     wavk_app_run(WavkApp *app);

/* ========== Idle screen (S60 home screen) ========== */

typedef struct {
    WavkControl base;
    char time_str[6];
    char date_str[32];
    char operator_name[32];
    int  battery_pct;
    int  wifi_bars;
    WavkFont *font_clock;
    WavkFont *font_date;
    WavkFont *font_info;
    WavkBitmap *wallpaper;
} WavkIdleScreen;

void wavk_idle_init(WavkIdleScreen *idle, WavkFont *fclock, WavkFont *fdate, WavkFont *finfo);
void wavk_idle_update(WavkIdleScreen *idle);

/* ========== Utility ========== */

uint32_t wavk_tick_ms(void);
WavkColor wavk_color_lerp(WavkColor a, WavkColor b, float t);
WavkColor wavk_color_alpha(WavkColor c, uint8_t a);
bool wavk_rect_contains(WavkRect r, int x, int y);
WavkRect wavk_rect_intersect(WavkRect a, WavkRect b);
WavkRect wavk_rect_inset(WavkRect r, int dx, int dy);

#endif /* WEBB_AVKON_H */
