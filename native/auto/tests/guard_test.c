/* guard_test.c - host test of the launcher's crash fallback (native/auto/guard.inc): when the guard file is made and
 * when it goes, from loader logs like the payload's. */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define GUARD "guard"
#define LOADER_LOG "loader.txt"
#define RUN_LOG "run.txt"
#define GENS0 "gens0"
#define HEALTHY_GEN 300
static void logf_(const char *fmt, ...) { (void)fmt; }
#include "../guard.inc"

static int g_alive, g_fail;
static int alive(void) { return g_alive; }
static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}
static struct fg_session fresh(void) {
    (void)unlink(GUARD), (void)unlink(LOADER_LOG), (void)unlink(RUN_LOG), (void)unlink(GENS0);
    g_alive = 1;
    return (struct fg_session){0};
}
#define CHECK(c, what) \
    do { if (!(c)) { printf("FAIL %s (line %d)\n", what, __LINE__); g_fail++; } } while (0)

#define WORLD "in the world (upscaler calls 90); slots restored -> loading frame generation\n"
int main(void) {
    struct fg_session s = fresh();
    put(LOADER_LOG, "armed\n");
    session_step(&s, 1, alive);
    CHECK(!exists(GUARD), "no guard before the load begins");

    put(LOADER_LOG, WORLD);
    session_step(&s, 1, alive);
    CHECK(exists(GUARD), "the guard is there while the module loads");
    /* the game dies in the load: the payload says so, the game is gone */
    put(LOADER_LOG, WORLD "module loader returned 1\n");
    g_alive = 0;
    session_step(&s, 1, alive);
    CHECK(exists(GUARD), "a crash in the load keeps the guard");

    s = fresh();
    put(LOADER_LOG, WORLD "module loader returned 4\n");
    session_step(&s, 1, alive);
    CHECK(!exists(GUARD) && s.failed, "a refused load with the game running leaves no guard");
    session_step(&s, 1, alive);
    CHECK(!exists(GUARD), "and it stays gone");

    s = fresh();
    put(LOADER_LOG, WORLD "module loader returned 0\n");
    put(RUN_LOG, "flips=900 gen=299 x\n");
    session_step(&s, 1, alive);
    CHECK(exists(GUARD) && s.loaded && !s.healthy, "loaded, too few generated frames: guarded");
    put(RUN_LOG, "flips=900 gen=300 x\n");
    session_step(&s, 1, alive);
    CHECK(!exists(GUARD) && s.healthy && !s.off, "300 generated frames: healthy");

    s = fresh();
    touch(GENS0);
    put(LOADER_LOG, WORLD "module loader returned 0\n");
    put(RUN_LOG, "flips=300 gen=0 x\n");
    session_step(&s, 1, alive);
    CHECK(!exists(GUARD) && s.healthy && s.off, "generation off: judged by real frames");

    printf(g_fail ? "guard: %d failed\n" : "guard: all passed\n", g_fail);
    return g_fail != 0;
}
