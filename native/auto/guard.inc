/* guard.inc - the launcher's crash fallback: when GUARD is made and when it goes. Included by ps5fg_auto.c; the host
 * test (native/auto/tests/guard_test.c) runs this very code. The includer defines GUARD, LOADER_LOG, RUN_LOG,
 * HEALTHY_GEN, GENS0 and logf_. */
static int exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}
static void touch(const char *path) {
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0)
        close(fd);
}
/* the first `cap` bytes of a small text file, NUL-terminated; 0 = not readable */
static int read_text(const char *path, char *buf, size_t cap) {
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    const ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0;
}
static int file_has(const char *path, const char *needle) {
    static char buf[65536];
    return read_text(path, buf, sizeof(buf)) && strstr(buf, needle) != NULL;
}
/* real frames the module handled so far ("flips=N" starts the run log's first line); -1 = not there yet */
static long run_flips(void) {
    char buf[1024];
    if (!read_text(RUN_LOG, buf, sizeof(buf)) || strncmp(buf, "flips=", 6) != 0)
        return -1;
    return strtol(buf + 6, NULL, 10);
}
/* generated frames so far, from the module's run log ("... gen=N ..." on its first line); -1 = not there yet */
static long run_generated(void) {
    char buf[1024];
    if (!read_text(RUN_LOG, buf, sizeof(buf)))
        return -1;
    const char *g = strstr(buf, " gen=");
    return g ? strtol(g + 5, NULL, 10) : -1;
}

struct fg_session {
    int loading; /* the payload began to load the module: GUARD is there from now on */
    int failed;  /* the module did not start and the game went on: nothing to guard against */
    int loaded;
    int healthy;
    int off; /* healthy with generation switched off */
};
/* one look at a running session, every 2 s. alive: is this session's game still running? */
static void session_step(struct fg_session *s, unsigned cycle, int (*alive)(void)) {
    if (!s->loading && file_has(LOADER_LOG, "-> loading frame generation")) {
        s->loading = 1;
        touch(GUARD); /* before the load: a game that dies in it leaves the guard */
        logf_("cycle %u: frame generation is loading\n", cycle);
    }
    if (s->loading && !s->loaded && !s->failed) {
        if (file_has(LOADER_LOG, "module loader returned 0")) {
            s->loaded = 1;
            logf_("cycle %u: frame generation loaded\n", cycle);
        } else if (file_has(LOADER_LOG, "module loader returned") && alive()) {
            /* the log is read before the game is looked for: a game that died in the load is gone by now */
            s->failed = 1;
            (void)unlink(GUARD);
            logf_("cycle %u: frame generation did not start, the game goes on without it\n", cycle);
        }
    }
    if (s->loaded && !s->healthy) {
        /* generation switched off in the menu (gens0): no generated frames is expected, so judge the session
         * by real frames - the module still counts them, and a bring-up crash still leaves the guard */
        const int gen_off = exists(GENS0);
        const long n = gen_off ? run_flips() : run_generated();
        if (n >= HEALTHY_GEN) {
            s->healthy = 1;
            s->off = gen_off;
            (void)unlink(GUARD);
            logf_("cycle %u: frame generation running (%ld %s)\n", cycle, n,
                  gen_off ? "real frames, generation switched off" : "generated frames");
        }
    }
}
