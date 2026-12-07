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
 *
 * Why it's safe: the commands that may run are a root-owned copy, so changing your lantern.conf (or any program
 * you run doing so) can't add new ones; a value can only fill the {value} of an approved command, quoted.
 * After you change an admin row, approve again. */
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

static int fail(const char *m) { fprintf(stderr, "%s\n", m); return 1; }

/* a file only root can change: root's, and not writable by group or others */
static bool root_only(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && st.st_uid == 0 && !(st.st_mode & (S_IWGRP | S_IWOTH));
}

static int approve(const char *conf_path, const char *user) {
    if (geteuid() != 0) return fail("--approve must run as root (with your password)");
    for (const char *c = user; *c; c++) if (!(isalnum((unsigned char) *c) || *c == '_' || *c == '-' || *c == '.')) return fail("that isn't a user name");
    char self[512]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) return fail("can't tell where lantern-admin is");
    self[n] = 0;
    if (!root_only(self)) return fail("lantern-admin must be installed by root first (sudo make install), so no one else can change it");
    Conf *c = conf_load(conf_path);
    mkdir(DIR_, 0755);
    char tmp[] = LIST ".new";
    FILE *f = fopen(tmp, "w"); if (!f) return fail("can't write " LIST);
    fprintf(f, "# helper %s\n# The commands lantern.conf's admin rows may run without a password. Made by lantern-admin --approve.\n", self);
    int count = 0;
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
        Row *r = &c->tabs[t].pages[p].rows[i];
        if (!r->admin) continue;
        const char *cmds[3] = { r->read, r->set, r->run };
        for (int k = 0; k < 3; k++) if (cmds[k] && *cmds[k] && !strchr(cmds[k], '\n')) {
            fprintf(f, "%016llx %d %s\n", cmd_hash(cmds[k]), r->secret ? 1 : 0, cmds[k]); count++;
        }
    }
    fclose(f); chmod(tmp, 0644);
    if (rename(tmp, LIST)) return fail("can't write " LIST);
    /* the sudo rule: this user, this helper, only `run ...`; checked by visudo before it's put in place */
    char rtmp[] = "/etc/sudoers.d/.lantern-menu.new";
    f = fopen(rtmp, "w"); if (!f) return fail("can't write the sudo rule");
    fprintf(f, "# lantern-menu: rows marked admin run without a password (lantern-admin run --forget undoes this)\n%s ALL=(root) NOPASSWD: %s run *\n", user, self);
    fclose(f); chmod(rtmp, 0440);
    char check[300]; snprintf(check, sizeof check, "visudo -cqf %s", rtmp);
    if (system(check) != 0) { unlink(rtmp); return fail("the sudo rule didn't pass visudo's check, so nothing changed"); }
    if (rename(rtmp, RULE)) return fail("can't put the sudo rule in place");
    printf("approved %d admin command%s: they run without a password now\n", count, count == 1 ? "" : "s");
    return 0;
}

static int forget(void) {
    if (geteuid() != 0) return fail("run it through sudo");
    unlink(RULE); unlink(LIST);
    printf("admin rows ask for a password again\n");
    return 0;
}

static int run(const char *hash) {
    if (geteuid() != 0) return fail("run it through sudo");
    if (!root_only(LIST)) return fail("no approved commands (approve them in MIMIC → Starting)");
    FILE *f = fopen(LIST, "r"); if (!f) return fail("no approved commands");
    char line[4096], *cmd = NULL; int secret = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        line[strcspn(line, "\n")] = 0;
        char h[20]; int sec, off = 0;
        if (sscanf(line, "%19s %d %n", h, &sec, &off) >= 2 && off && !strcmp(h, hash)) { cmd = strdup(line + off); secret = sec; break; }
    }
    fclose(f);
    if (!cmd) return fail("that isn't an approved command (if you changed an admin row, approve again in MIMIC → Starting)");
    char value[1024] = ""; size_t k = fread(value, 1, sizeof value - 1, stdin); value[k] = 0;   /* the row's value */
    char *full = fill(cmd, value, secret);
    clearenv();
    setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
    setenv("FATE_VALUE", value, 1); setenv("LANTERN_VALUE", value, 1);
    execl("/bin/sh", "sh", "-c", full, (char *) NULL);
    return fail("can't start /bin/sh");
}

static int status(const char *conf_path) {
    FILE *f = fopen(LIST, "r");
    if (!f) { puts("off"); return 0; }
    char approved[256][17]; int na = 0; char line[4096];
    while (fgets(line, sizeof line, f) && na < 256) if (line[0] != '#') sscanf(line, "%16s", approved[na++]);
    fclose(f);
    if (conf_path) {
        Conf *c = conf_load(conf_path);
        for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
            Row *r = &c->tabs[t].pages[p].rows[i];
            if (!r->admin) continue;
            const char *cmds[3] = { r->read, r->set, r->run };
            for (int k = 0; k < 3; k++) if (cmds[k] && *cmds[k]) {
                char h[17]; snprintf(h, sizeof h, "%016llx", cmd_hash(cmds[k]));
                bool found = false; for (int a = 0; a < na; a++) if (!strcmp(approved[a], h)) found = true;
                if (!found) { puts("changed: approve again"); return 0; }
            }
        }
    }
    puts("on");
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 3 && !strcmp(argv[1], "--approve")) return approve(argv[2], argv[3]);
    if (argc > 2 && !strcmp(argv[1], "run")) return !strcmp(argv[2], "--forget") ? forget() : run(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "--status")) return status(argc > 2 ? argv[2] : NULL);
    fprintf(stderr, "lantern-admin --approve CONF USER | run HASH | run --forget | --status [CONF]\n");
    return 2;
}
