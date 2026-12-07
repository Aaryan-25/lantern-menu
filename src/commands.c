/* commands.c: the only place that runs other programs.
 * A row's command runs in its own thread with a time limit, so the screen never freezes;
 * when it finishes, its result waits in a queue until the next frame picks it up (take_events). */
#include "state.h"
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static Ev *evq;

static void post(int kind, int idx, bool ok, char *out) {
    Ev *e = calloc(1, sizeof *e); e->kind = kind; e->idx = idx; e->ok = ok; e->out = out;
    pthread_mutex_lock(&S.lock);
    Ev **p = &evq; while (*p) p = &(*p)->next; *p = e;
    pthread_mutex_unlock(&S.lock);
    SDL_Event wake = { .type = SDL_EVENT_USER }; SDL_PushEvent(&wake);
}

void post_command(char *words) { post(E_CMD, 0, true, words); }

Ev *take_events(void) {
    pthread_mutex_lock(&S.lock); Ev *q = evq; evq = NULL; pthread_mutex_unlock(&S.lock);
    return q;
}

/* Admin commands: when they've been approved (lantern-admin --approve), they go through lantern-admin, which runs
   only approved commands, with no password. Otherwise through sudo -n / doas -n, which works only where no
   password is asked. Returns the helper's path, or NULL when nothing is approved. */
static const char *admin_helper(void) {
    static char helper[512];
    FILE *f = fopen("/etc/lantern-menu/admin.conf", "r"); if (!f) return NULL;
    char line[600] = ""; bool ok = fgets(line, sizeof line, f) && sscanf(line, "# helper %511s", helper) == 1;
    fclose(f);
    return ok ? helper : NULL;
}
static bool approved(unsigned long long h) {
    FILE *f = fopen("/etc/lantern-menu/admin.conf", "r"); if (!f) return false;
    char line[4096], want[20]; snprintf(want, sizeof want, "%016llx ", h);
    bool yes = false;
    while (!yes && fgets(line, sizeof line, f)) if (!strncmp(line, want, 17)) yes = true;
    fclose(f);
    return yes;
}

/* run sh -c CMD, with VALUE put in place of {value} (quoted, or as "$FATE_VALUE" when secret), with a time limit;
   as the system when admin (see above). Returns what it printed. */
bool run_cmd(const char *cmd, bool admin, bool secret, int timeout, const char *value, char **out) {
    const char *helper = admin && geteuid() != 0 ? admin_helper() : NULL;
    unsigned long long h = cmd_hash(cmd);
    if (helper && !approved(h)) { *out = strdup("this admin row changed since it was approved: approve again in MIMIC → Starting"); return false; }
    char *full = fill(cmd, value ? value : "", secret);
    int fd[2], in[2];
    if (pipe(fd) < 0 || pipe(in) < 0) { free(full); *out = strdup("can't start it"); return false; }
    pid_t p = fork();
    if (p == 0) {
        dup2(fd[1], 1); dup2(fd[1], 2); close(fd[0]); close(fd[1]);
        dup2(in[0], 0); close(in[0]); close(in[1]);
        setenv("FATE_VALUE", value ? value : "", 1); setenv("LANTERN_VALUE", value ? value : "", 1);
        signal(SIGPIPE, SIG_DFL);
        if (helper) {
            char hs[20]; snprintf(hs, sizeof hs, "%016llx", h);
            execlp("sudo", "sudo", "-n", helper, "run", hs, (char *) NULL);
        } else if (admin && geteuid() != 0) {
            if (access("/usr/bin/doas", X_OK) == 0 || access("/usr/local/bin/doas", X_OK) == 0)
                execlp("doas", "doas", "-n", "sh", "-c", full, (char *) NULL);
            execlp("sudo", "sudo", "-n", "--preserve-env=FATE_VALUE,LANTERN_VALUE", "sh", "-c", full, (char *) NULL);
        }
        execl("/bin/sh", "sh", "-c", full, (char *) NULL);
        _exit(127);
    }
    free(full);
    close(fd[1]); close(in[0]);
    if (helper && value) { ssize_t w = write(in[1], value, strlen(value)); (void) w; }   /* the helper reads the value here */
    close(in[1]);
    size_t cap = 4096, len = 0; char *buf = malloc(cap);
    double end = now() + timeout; bool timed = false;
    for (;;) {
        struct pollfd pf = { fd[0], POLLIN, 0 };
        int left = (int) ((end - now()) * 1000);
        if (left <= 0) { timed = true; break; }
        if (poll(&pf, 1, left) <= 0) continue;
        if (len + 1024 > cap) buf = realloc(buf, cap *= 2);
        ssize_t n = read(fd[0], buf + len, 1024);
        if (n <= 0) break;
        len += n;
        if (len > 1 << 20) break;
    }
    close(fd[0]);
    buf[len] = 0;
    int st = 0;
    if (timed) { kill(p, SIGKILL); waitpid(p, &st, 0); free(buf); char m[96]; snprintf(m, sizeof m, "it took longer than %d seconds, so it was stopped", timeout); *out = strdup(m); return false; }
    waitpid(p, &st, 0);
    bool ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
    if (!ok) {                                  /* the last line of what it said */
        char *e = buf + len; while (e > buf && (e[-1] == '\n' || e[-1] == ' ')) *--e = 0;
        char *l = strrchr(buf, '\n');
        char m[300]; snprintf(m, sizeof m, "%s", l ? l + 1 : (*buf ? buf : "it didn't work"));
        free(buf); *out = strdup(m); return false;
    }
    *out = buf;
    return true;
}

typedef struct { int idx, kind; char *cmd; bool admin, secret; int timeout; char *value; } Job;
static void *job_main(void *a) {
    Job *j = a; char *out = NULL;
    bool ok = run_cmd(j->cmd, j->admin, j->secret, j->timeout, j->value, &out);
    post(j->kind, j->idx, ok, out);
    free(j->cmd); free(j->value); free(j);
    return NULL;
}

void job(int kind, int idx, const char *cmd, bool admin, bool secret, int timeout, const char *value) {
    Job *j = calloc(1, sizeof *j);
    j->kind = kind; j->idx = idx; j->cmd = strdup(cmd); j->admin = admin; j->secret = secret; j->timeout = timeout; j->value = value ? strdup(value) : NULL;
    pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, job_main, j)) { free(j->cmd); free(j->value); free(j); }
    pthread_attr_destroy(&at);
}

/* start it and forget it. Two forks: the middle one exits at once and is collected here, so the program that
   runs belongs to the system, not to us, and never lingers as a "zombie" when it ends */
void launch(const char *cmd) {
    pid_t p = fork();
    if (p == 0) {
        if (fork() == 0) { setsid(); signal(SIGPIPE, SIG_DFL); execl("/bin/sh", "sh", "-c", cmd, (char *) NULL); _exit(127); }
        _exit(0);
    }
    if (p > 0) waitpid(p, NULL, 0);
}
