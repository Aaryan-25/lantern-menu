/* conf.h: lantern.conf, read into menus, corners, tabs, pages and rows (conf.c). The format: docs/lantern-conf.md. */
#ifndef LANTERN_CONF_H
#define LANTERN_CONF_H
#include <stdbool.h>

enum kind { K_ACTION, K_TOGGLE, K_SLIDER, K_CHOICE, K_TEXT, K_SHOW, K_LINK,
            K_SECTION, K_NOTE, K_METER, K_TABLE,        /* a heading, a paragraph, a bar, columns from a command */
            K_ERROR };
#define NKINDS K_ERROR                                   /* the kinds a file can write */
#define MAXCH 24

typedef struct {
    int kind;
    char label[96], where[64];
    char *read, *set, *run, *help, *to;
    char *details;                        /* details COMMAND: more about the row, in the pane on the right */
    double lo, hi, step;
    int nch; char choices[MAXCH][48]; int nmarks; char marks[MAXCH][48];
    bool bars, admin, secret;
    bool confirm;                         /* confirm: Enter twice (for things hard to undo) */
    bool admin_read;                      /* admin all: its read and details run as the system too (plain admin: only set/run) */
    int timeout;                          /* timeout SECONDS: how long its commands may take (0: 8 to read, 60 to apply) */
    double every;
    const char *look_key;                 /* APPEARANCE rows: the look setting they change */
    int idx;                              /* this row's live state (lantern-menu) */
    char action[128];                     /* a live page's row: what `do` gets as {action} */
    char *value0;                         /* a live page's row: the value it printed */
} Row;

typedef struct { char name[64], about[256], where[64]; Row *rows; int nrows; char *rows_cmd, *do_cmd; double every; bool loaded;
                 char parent[64]; bool loading;
                 bool admin, confirm; } Page;           /* a live page's `do`: as the system; only after Enter twice */   /* rows_cmd: a live page (its rows come from a command); parent: a sub-page's */
typedef struct { char name[48], where[64]; Page *pages; int npages; bool builtin; } Tab;
typedef struct { char word[48], action[512]; } Word;
typedef struct { char name[48]; Word *words; int nwords; } Menu;
typedef struct { int corner; double every; char cmd[512]; } Corner;
typedef struct { char combo[64], cmd[512]; } Bind;           /* keys: bind COMBO WHAT (the Lantern desktop reads these) */
typedef struct {                                             /* events: when something happens, do WHAT (effects.c) */
    int kind;                                                /* EV_ON: on EVENT; EV_EVERY: every N seconds; EV_WATCH: when CMD's output changes */
    char event[32]; double every; char cmd[512], what[512];
} Hook;
enum { EV_ON, EV_EVERY, EV_WATCH };   /* corner: 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right */

typedef struct { const char *key; const char *choices[12]; const char *label, *help; } LookDef;
extern const LookDef LOOK[];
extern const int NLOOK;

typedef struct {
    char look[48][128];                   /* by LOOK index */
    Menu *menus; int nmenus;
    Corner *corners; int ncorners;
    Bind *binds; int nbinds;              /* keys */
    char (*starts)[512]; int nstarts;     /* start: run CMD, once, when the Lantern desktop starts */
    Hook *hooks; int nhooks;              /* events */
    Tab *tabs; int ntabs;
    char errors[64][256]; int nerrors;
    char files[16][512]; int nfiles;
} Conf;

const char *conf_path(void);
Conf *conf_load(const char *path);
void conf_free(Conf *c);
int look_index(const char *key);
const char *conf_look(Conf *c, const char *key);
bool look_free(const char *key);
int conf_check_look(const char *key, const char *value, char *why, int n);
int conf_write_look(const char *path, const char *key, const char *value);
Menu *conf_menu(Conf *c, const char *name);
bool is_on(const char *s);
bool number(const char *s, double *out);
char *fill(const char *cmd, const char *value, bool secret);   /* malloc'd: {value} as plain text (or "$FATE_VALUE") */
char *fill_action(const char *cmd, const char *action);       /* malloc'd: {action}, for a live page's `do` */
char *do_as_admin(const char *do_cmd);                         /* malloc'd: an admin page's `do`, {action} as {value} */
char *shell_quote(const char *s);                              /* malloc'd: S in '...' */
const char *runtime_dir(void);                                 /* sockets and scratch files; NULL if none is safe */
unsigned long long cmd_hash(const char *cmd);                  /* names an admin command (lantern-admin) */
#endif
