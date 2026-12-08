/* state.h: what every part of lantern-menu shares.
 *   1. the types (a colour, a row's live state)
 *   2. S: the one place everything the program remembers lives
 *   3. each file's functions, grouped by file, so you can see who offers what
 * Every .c file includes this first. */
#ifndef LANTERN_STATE_H
#define LANTERN_STATE_H
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>                 /* OpenGL ES 3.0: what PCs (through Mesa) and small boards like the Pi 4/5 both offer */
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "conf.h"
#include "stb_truetype.h"

/* how many grains of sand: the words, the picture on the right, the dust in the air */
#define N_WORDS 16000
#define N_PIC 12000
#define N_DUST 4000
#define N_ALL (N_WORDS + N_PIC + N_DUST)

/* ------------------------------------------------------------------ 1. types */
typedef struct { unsigned char r, g, b; } RGB;

typedef struct {                       /* one row's state while the program runs */
    char *value, *pick, *msg, *buf;    /* value in force, value picked, message under it, text being typed */
    bool reading, touched, err, keep;
    double next_read;
    char *details; bool details_reading; double details_next;   /* its details command's output (the right pane) */
    double confirm_until;              /* confirm rows: a second Enter before this runs it */
} Live;

enum { M_MENU, M_PANEL, M_READ };      /* which screen is open */
enum { E_VALUE, E_APPLIED, E_CORNER, E_ROWS, E_CMD, E_DETAILS, E_WATCH, E_PICTURE };   /* what a finished command was for (E_CMD: words from outside) */

typedef struct ev { int kind; int idx; int gen; bool ok; char *out; struct ev *next; } Ev;   /* gen: S.gen when it started */

/* a clickable spot, noted by a screen while it paints (mouse.c): what it is, which one (a, b), where */
enum { H_MENU, H_TAB, H_PAGE, H_ROW, H_CHOICE, H_SLIDER, H_SHELF, H_GUIDE };
typedef struct { int kind, a, b; float x0, y0, x1, y1; } Hit;
#define MAX_HITS 512

/* ------------------------------------------------------------------ 2. everything the program remembers */
typedef struct {
    /* the window, and how it's drawn: with sand (an OpenGL ES context) or PLAIN (SDL's own 2D drawing) */
    SDL_Window *win; SDL_GLContext gl;
    bool plain;
    SDL_Renderer *ren; SDL_Texture *ptex, *glow;       /* PLAIN only */
    int slow_steps;                                    /* times AUTO stepped down because frames were slow */
    int W, H;
    bool shown, quit;
    bool daemon;                       /* running in the background: closing only hides (daemon.c) */
    bool start_hidden;
    /* lantern.conf */
    Conf *conf; char path[512];
    time_t mtimes[16];
    Tab *tabs; int ntabs;              /* the file's tabs, APPEARANCE and PROBLEMS */
    Tab mimic, mistakes;
    Live *lives; int nlives;
    int gen;                           /* goes up each time lantern.conf is read: results from before are dropped */
    bool reload_pending;               /* read lantern.conf again at the start of the next frame */
    /* the look (look.c) */
    bool ink, sandy; char anim[16];
    RGB t_void, t_shade, t_mist, t_text, t_pale, red;
    float drift, trans_len, lamp_size, lamp_glow, lamp_speed, shine, night[3];
    bool trans, lamp_on, ring, diamond, night_on;
    bool hints;
    bool no_pic;                        /* picture none: menu.c gives the picture's grains to the words */                         /* ? or F1 in the settings: the keys line and the help pane */
    int trans_mode;                    /* sand between pages: 0 off, 1 only when the tab changes, 2 everywhere */
    int n_dust, fps;
    float font_scale;
    /* fonts (text.c) */
    stbtt_fontinfo font, fallback; bool has_font, has_fallback;
    unsigned char *font_data, *fallback_data;
    /* the sharp picture each screen paints (screens/) */
    unsigned char *crisp;              /* W*H*4 RGBA */
    bool dirty;                        /* the picture must be painted again */
    float light;                       /* 1 normally; dims to 0 while the paper turns over (yinyang.c) */
    bool scrolling;                    /* a long label is sliding, so keep painting (text_fit) */
    /* the sand (sand.c) */
    GLuint prog, lamp_prog, quad_prog, tint_prog, vao, vbo, empty_vao, crisp_tex;
    float *grains_cur;                 /* where the word and picture grains are going: (N_WORDS+N_PIC)*3 */
    float seeds[N_ALL], dust[N_DUST * 3];
    float *pic; int pic_w, pic_h;      /* the picture on the right, grey 0..1, half the screen's size (picture.c) */
    float *scene;                      /* the picture's grains */
    float *panel_homes;
    double t0, fly_t0, fly_len, slow, crisp_wait;
    float sand_alpha, sand_goal, crisp_alpha, crisp_goal, erase, erase_goal;
    /* the cursor (cursor.c) and the mouse (mouse.c) */
    float lamp[2], lamp_goal[2], lamp_row[2];
    double pulse_t0;
    float mouse[2]; double mouse_t;    /* where the pointer is (0..1), and when it last moved */
    bool ring_once; double blow_until; /* effects: a ring asked for (even with `ring off`); the words come back at */
    char toast[256]; double toast_until;   /* a notification, and until when it shows (0: waiting for the menu) */
    Hit hits[MAX_HITS]; int nhits;
    /* leaving: the words scatter, then AFTER happens (run a command, or quit) */
    bool idle, leaving; char *after;
    double last_key;
    /* where we are */
    int mode;
    char menu_name[48];
    Word *items; int nitems; int sel;
    bool in_continue;                  /* the menu is CONTINUE's list of open programs */
    Word progs[64]; char prog_ids[64][24]; int nprogs;
    int tab, page, row; bool focus_rows;
    char footer[256];
    char *alert; int alert_presses;
    char corner_text[4][128];
    double corner_next[8]; bool corner_busy[8];   /* per corner line: when it runs next, and whether it's running */
    /* INFO: the reader */
    char info_dir[512]; char shelves[8][48]; int nshelves, shelf;
    char guides[256][256]; char gtitle[256][96]; int nguides, guide, scroll; bool reading_text;
    char query[96]; bool typing_query;
    char **lines; int nlines;
    /* finished commands arrive from threads */
    pthread_mutex_t lock;
} State;
extern State S;

/* ------------------------------------------------------------------ 3. who offers what */
/* main.c */
double now(void);
float frand(void);
RGB hexrgb(const char *h);
const char *L(const char *key);              /* a look setting's value */
const char *base_dir(void);                  /* the folder lantern-menu sits in, ending in / */
void command(const char *cmd);
void restyle(void);                          /* show the open screen again after the look changed */               /* show | slumber | fate [TAB [/ PAGE]] | info | alert TEXT | reload | hide */

/* commands.c */
bool run_cmd(const char *cmd, bool admin, bool secret, int timeout, const char *value, char **out);   /* fills {value} */
void job(int kind, int idx, const char *cmd, bool admin, bool secret, int timeout, const char *value);   /* in a thread */
void launch(const char *cmd);                /* start it and forget it */
Ev *take_events(void);                       /* the commands that finished since last time */
void post_command(char *words);              /* words from outside (daemon.c), done on the next frame */

/* daemon.c */
bool daemon_send(const char *words);         /* to the one already running; false if none is */
bool daemon_listen(void);
void window_show(void);
void window_hide(void);
void window_done(void);                      /* hide (in the background) or close */
bool under_lantern(void);                    /* on the Lantern desktop (lantern, compositor/)? */
char *ask_lantern(const char *words);        /* to the desktop: list | focus ID | close ID | raise | hide ...; NULL if none */

/* effects.c */
void effect(const char *what, const char *output);   /* do WHAT: flip; ring; notify TEXT; run CMD; show ... */
void event(const char *name);                /* something happened (alert, notify, show, hide, start, applied, failed) */
void effects_tick(void);                     /* the `every`s and watches that are due */
void watch_done(int i, bool ok, const char *out);
void effects_reset(void);                    /* lantern.conf was read again */
void notify(const char *text);

/* yinyang.c */
void yinyang_flip(void);                     /* B: turn the paper over (shadow <-> negative) */
float yinyang_light(void);

/* sound.c */
void sound(const char *kind);                /* "move" or "choose" */

/* look.c */
void apply_look(void);

/* keys.c */
void key(SDL_Keycode k);
void key_back(void);                         /* what the back key does, wherever you are */

/* mouse.c */
void hit_reset(void);
void hit_add(int kind, int a, int b, float x0, float y0, float x1, float y1);
void mouse_move(float wx, float wy);
void mouse_click(float wx, float wy, int button);
void mouse_wheel(float dy);

/* draw/text.c */
void fonts(void);
float text_width(const char *s, float px);
float ui_px(void);                           /* the panel's text size for this screen */
float draw_text(unsigned char *rgba, float *gray, int W, int H, float x, float y, const char *s, RGB col,
                float px, char anchor, float glow);
float text_fit(float x, float y, const char *s, RGB col, float px, float maxw, bool scroll);   /* long: scroll or "…" */
int wrap_text(const char *s, float px, float width, char (*out)[256], int max);
void rect(int x0, int y0, int x1, int y1, RGB c);
void drawn_reset(void);
void drawn_add(const char *s, float x, float y);
const char *drawn_text(void);                /* what the last picture said (tests) */

/* draw/cursor.c */
float menu_x(void);                 /* screens/menu.c: where the menu's words start (share of the width) */
void diamond(unsigned char *rgba, float *gray, int W, int H, float cx, float cy, float r, RGB c);
void cursor_follow(void);                    /* glide the lamp towards the chosen thing */

/* draw/plain.c */
bool plain_init(void);
void plain_upload(const unsigned char *picture);
void plain_render(void);
void plain_shot(const char *path);

/* draw/sand.c */
bool sand_init(void);
void sand_upload(const unsigned char *picture);
void sand_render(void);
void sand_shot(const char *path);            /* save the screen as a .ppm (tests) */
void homes(const float *img, int w, int h, int n, float *out);
void scattered(float *out, int n, float wide);
void load_grains(const float *from, const float *to, double length, float slow, float layer0);

/* screens/menu.c */
void menu_layout(float *y0, float *step);
float menu_px(void);
void menu_load_sand(double length, float slow, bool gather);
void show_menu(const char *name, bool gather, int sel);
void menu_choose(void);
void show_continue(void);
int open_programs(void);
void leave(const char *then);
unsigned char *menu_picture(void);

/* screens/panel.c */
void load(void);                             /* read lantern.conf and build the tabs */
bool changed(void);                          /* has lantern.conf changed on disk? */
Tab *cur_tab(void);
Page *cur_page(void);
Live *live(Row *r);
Row *row_by_idx(int idx);
void setstr(char **p, const char *v);
void read_row(Row *r);
void load_live_page(Page *p);
void got_rows(int code, bool ok, char *out);
void got_value(Row *r, bool ok, char *out);
void applied(Row *r, bool ok, char *out);
void apply_row(Row *r);
void page_change(bool first, bool tab);      /* tab: the tab changed (sand flies for "tabs" too) */
bool row_selectable(const Row *r);           /* sections, notes and tables are only there to read */
int next_row(Page *p, int from, int dir);    /* the next row you can stand on (dir +1 / -1; 0: FROM or after) */
int next_page(int from, int dir);            /* the next page in the left list (sub-pages aren't there) */
void panel_up(void);                         /* from a sub-page back to its parent */
void focus_first_row(void);                  /* into the rows (if there's one to stand on) */
void details_tick(void);                     /* run the chosen row's details command when it's due */
void got_details(Row *r, bool ok, char *out);
void open_panel(const char *target);
int page_index(Tab *t, const char *name);    /* a page of T by name, or -1 */
int root_page(Tab *t, int i);                /* the page in the left list that page I belongs to */
void value_out(Row *r, Live *lv, char *buf, int n);   /* a row's picked value, as shown */

/* screens/panel_draw.c */
unsigned char *panel_picture(void);

/* screens/info.c */
void open_info(const char *dir);
void info_list(void);
void info_load(void);
void read_key(SDL_Keycode k, bool back);
unsigned char *read_picture(void);

/* screens/picture.c */
void make_picture(void);                     /* (again) after the look changes */
void picture_refresh(void);                  /* run the picture's script again (in the background) */
void picture_done(bool ok, const char *out);
void paint_picture(unsigned char *rgba);     /* onto a sharp picture, when there's no sand */

/* screens/alert.c */
unsigned char *alert_picture(void);
void toast_paint(unsigned char *rgba);       /* the notification, on top of whatever screen is painted */
#endif
