/* lantern-admin: lets the rows marked `admin` in lantern.conf run as the system without asking for a password,
 * and lets nothing else do so.
 *
 *   lantern-admin --approve CONF USER   (as root: typed once with your password) copy CONF's admin commands to
 *                                       /etc/lantern-menu/admin.conf and let USER run `lantern-admin run ...`
 *                                       through sudo with no password
 *   lantern-admin run HASH              (as root, through sudo) run the approved command with that HASH; the row's
 *                                       value comes on stdin, and is put into the command the same safe way as always
 *   lantern-admin run --forget          ask for a password again (removes the approval)
 *   lantern-admin --status [CONF]       on | off | changed (an admin row in CONF differs from what was approved)
 *   lantern-admin --pending CONF        the commands an approval would allow now (shown before you type your password)
 *
 * Why it's safe: the commands that may run are a root-owned copy, made only when you type your password, after
 * the panel has shown you every one of them (--pending); changing lantern.conf afterwards (you, or any program you
 * run) adds nothing until you approve again. The helper must sit in folders only root can change. A row's value
 * never enters the command: it's handed over as $FATE_VALUE. */
#define _GNU_SOURCE
#include "conf.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DIR_ "/etc/lantern-menu"
#define LIST DIR_ "/admin.conf"
#define RULE "/etc/sudoers.d/lantern-menu"

/* ------------------------------------------------------------------ small helpers */
static int fail(const char *m) { fprintf(stderr, "%s\n", m); return 1; }

/* a file only root can change: root's, and not writable by group or others */
static bool root_only(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && st.st_uid == 0 && !(st.st_mode & (S_IWGRP | S_IWOTH));
}

/* ... and so is every folder above it (or anyone could rename it away and put something else in its place) */
static bool root_only_path(const char *path) {
    char p[512]; snprintf(p, sizeof p, "%s", path);
    if (!root_only(p)) return false;
    for (char *sl = strrchr(p, '/'); sl; sl = strrchr(p, '/')) {
        if (sl == p) { p[1] = 0; return root_only(p); }
        *sl = 0;
        if (!root_only(p)) return false;
    }
    return true;
}

/* the commands CONF's admin rows may run: read, set, run and details (calls F for each) */
static int admin_commands(const char *conf_path, void (*f)(const char *cmd, bool secret, void *arg), void *arg) {
    Conf *c = conf_load(conf_path); int n = 0;
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
        Row *r = &c->tabs[t].pages[p].rows[i];
        if (!r->admin) continue;
        const char *cmds[4] = { r->set, r->run, r->admin_read ? r->read : NULL, r->admin_read ? r->details : NULL };
        for (int k = 0; k < 4; k++) if (cmds[k] && *cmds[k] && !strchr(cmds[k], '\n')) { f(cmds[k], r->secret, arg); n++; }
    }
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) {   /* admin live pages' `do` */
        Page *pg = &c->tabs[t].pages[p];
        if (pg->admin && pg->do_cmd) { char *d = do_as_admin(pg->do_cmd); f(d, false, arg); free(d); n++; }
    }
    conf_free(c);
    return n;
}
static void write_one(const char *cmd, bool secret, void *f) { fprintf(f, "%016llx %d %s\n", cmd_hash(cmd), secret ? 1 : 0, cmd); }
static void print_one(const char *cmd, bool secret, void *arg) { (void) secret; (void) arg; printf("%s\n", cmd); }

/* ------------------------------------------------------------------ what each command does */
/* --approve CONF USER (as root, with the password): copy the admin commands and add the sudo rule */
static int approve(const char *conf_path, const char *user) {
    if (geteuid() != 0) return fail("--approve must run as root (with your password)");
    for (const char *c = user; *c; c++) if (!(isalnum((unsigned char) *c) || *c == '_' || *c == '-' || *c == '.')) return fail("that isn't a user name");
    char self[512]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) return fail("can't tell where lantern-admin is");
    self[n] = 0;
    if (!root_only_path(self)) return fail("lantern-admin must be installed by root in a root-only folder first (sudo make install), so no one else can change it");
    mkdir(DIR_, 0755);
    char tmp[] = LIST ".new";
    FILE *f = fopen(tmp, "w"); if (!f) return fail("can't write " LIST);
    fprintf(f, "# helper %s\n# The commands lantern.conf's admin rows may run without a password. Made by lantern-admin --approve.\n", self);
    int count = admin_commands(conf_path, write_one, f);
    fclose(f); chmod(tmp, 0644);
    /* the sudo rule: this user, this helper, only `run ...`; checked by visudo, and only then is anything replaced */
    char rtmp[] = "/etc/sudoers.d/.lantern-menu.new";
    f = fopen(rtmp, "w"); if (!f) return fail("can't write the sudo rule");
    fprintf(f, "# lantern-menu: rows marked admin run without a password (lantern-admin run --forget undoes this)\n%s ALL=(root) NOPASSWD: %s run *\n", user, self);
    fclose(f); chmod(rtmp, 0440);
    char check[300]; snprintf(check, sizeof check, "visudo -cqf %s", rtmp);
    if (system(check) != 0) { unlink(rtmp); unlink(tmp); return fail("the sudo rule didn't pass visudo's check, so nothing changed"); }
    if (rename(tmp, LIST)) { unlink(rtmp); unlink(tmp); return fail("can't write " LIST); }
    if (rename(rtmp, RULE)) return fail("can't put the sudo rule in place");
    printf("approved %d admin command%s: they run without a password now\n", count, count == 1 ? "" : "s");
    return 0;
}

/* run --forget: remove the rule and the copy */
static int forget(void) {
    if (geteuid() != 0) return fail("run it through sudo");
    unlink(RULE); unlink(LIST);
    printf("admin rows ask for a password again\n");
    return 0;
}

/* run HASH (through sudo): find that approved command and run it with the value from stdin */
static int run(const char *hash) {
    if (geteuid() != 0) return fail("run it through sudo");
    if (!root_only(LIST)) return fail("no approved commands (approve them in Settings → APPEARANCE → Startup)");
    FILE *f = fopen(LIST, "r"); if (!f) return fail("no approved commands");
    char line[4096], *cmd = NULL; int secret = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        line[strcspn(line, "\n")] = 0;
        char h[20]; int sec, off = 0;
        if (sscanf(line, "%19s %d %n", h, &sec, &off) >= 2 && off && !strcmp(h, hash)) { cmd = strdup(line + off); secret = sec; break; }
    }
    fclose(f);
    if (!cmd) return fail("that isn't an approved command (if you changed an admin row, approve again in Settings → APPEARANCE → Startup)");
    static char value[65536]; size_t k = fread(value, 1, sizeof value - 1, stdin); value[k] = 0;   /* the row's value */
    (void) secret;
    char *full = fill(cmd, value, true);                    /* the value only ever as "$FATE_VALUE" */
    char who[64] = ""; const char *su = getenv("SUDO_USER");   /* set by sudo itself: who asked (for rows like a password change) */
    if (su) snprintf(who, sizeof who, "%s", su);
    clearenv();
    if (*who) setenv("LANTERN_USER", who, 1);
    setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
    setenv("FATE_VALUE", value, 1); setenv("LANTERN_VALUE", value, 1);
    execl("/bin/sh", "sh", "-c", full, (char *) NULL);
    return fail("can't start /bin/sh");
}

/* --status [CONF]: on, off, or changed (CONF has an admin command that wasn't approved) */
static int status(const char *conf_path) {
    FILE *f = fopen(LIST, "r");
    if (!f) { puts("off"); return 0; }
    char approved[512][17]; int na = 0; char line[4096];
    while (fgets(line, sizeof line, f) && na < 512) if (line[0] != '#') sscanf(line, "%16s", approved[na++]);
    fclose(f);
    if (conf_path) {
        Conf *c = conf_load(conf_path);
        for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
            Row *r = &c->tabs[t].pages[p].rows[i];
            if (!r->admin) continue;
            const char *cmds[4] = { r->set, r->run, r->admin_read ? r->read : NULL, r->admin_read ? r->details : NULL };
            for (int k = 0; k < 4; k++) if (cmds[k] && *cmds[k]) {
                char h[17]; snprintf(h, sizeof h, "%016llx", cmd_hash(cmds[k]));
                bool found = false; for (int a = 0; a < na; a++) if (!strcmp(approved[a], h)) found = true;
                if (!found) { puts("changed: read the commands below, then approve again"); conf_free(c); return 0; }
            }
        }
        for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) {
            Page *pg = &c->tabs[t].pages[p];
            if (!pg->admin || !pg->do_cmd) continue;
            char *d = do_as_admin(pg->do_cmd), h[17]; snprintf(h, sizeof h, "%016llx", cmd_hash(d)); free(d);
            bool found = false; for (int a = 0; a < na; a++) if (!strcmp(approved[a], h)) found = true;
            if (!found) { puts("changed: read the commands below, then approve again"); conf_free(c); return 0; }
        }
        conf_free(c);
    }
    puts("on");
    return 0;
}

/* ------------------------------------------------------------------ start */
int main(int argc, char **argv) {
    if (argc > 3 && !strcmp(argv[1], "--approve")) return approve(argv[2], argv[3]);
    if (argc > 2 && !strcmp(argv[1], "run")) return !strcmp(argv[2], "--forget") ? forget() : run(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "--status")) return status(argc > 2 ? argv[2] : NULL);
    if (argc > 2 && !strcmp(argv[1], "--pending")) { if (!admin_commands(argv[2], print_one, NULL)) puts("(no rows are marked admin)"); return 0; }
    fprintf(stderr, "lantern-admin --approve CONF USER | run HASH | run --forget | --status [CONF] | --pending CONF\n");
    return 2;
}
