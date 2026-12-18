/* Host test of FloridaPerf start-up switch handling (cleanup.inc + profiles.inc + menu_modes.h).
 *   bash native/one/tests/run_profiles_test.sh */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define FG_PROFILE_ROOT "t-data"
#define FG_PROFILE_MARK "t-data/ps5-framegen-logs/ps5-fg-profile.txt"
#define FG_CLEANUP_ROOT "t-data"
enum { GP_MODEL_UNKNOWN, GP_MODEL_BASE, GP_MODEL_PRO };
static char g_out[1 << 14];
static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void out(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char line[1024];
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fputs(line, stdout);
    if (strlen(g_out) + strlen(line) < sizeof(g_out))
        strcat(g_out, line);
}
#include "../profiles.inc"
#include "../cleanup.inc"
#include "../../m3b3/menu_modes.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, what)                                                                                              \
    do {                                                                                                               \
        g_checks++;                                                                                                    \
        if (!(cond)) {                                                                                                 \
            g_fail++;                                                                                                  \
            printf("FAIL line %d: %s\n", __LINE__, what);                                                              \
        }                                                                                                              \
    } while (0)

static int has(const char *name) {
    char p[256];
    struct stat st;
    snprintf(p, sizeof(p), "t-data/%s", name);
    return stat(p, &st) == 0;
}
static void mk(const char *name) {
    char p[256];
    snprintf(p, sizeof(p), "t-data/%s", name);
    if (mkdir(p, 0777) != 0) {
        perror(p);
        exit(2);
    }
}
static void mkfile(const char *name, const char *text) {
    char p[256];
    snprintf(p, sizeof(p), "t-data/%s", name);
    FILE *f = fopen(p, "w");
    if (!f) {
        perror(p);
        exit(2);
    }
    fputs(text, f);
    fclose(f);
}
static const char *mark(void) {
    static char b[64];
    b[0] = 0;
    FILE *f = fopen(FG_PROFILE_MARK, "r");
    if (f) {
        size_t n = fread(b, 1, sizeof(b) - 1, f);
        b[n] = 0;
        fclose(f);
    }
    return b;
}
static void fresh(const char *title) {
    printf("\n== %s\n", title);
    if (system("rm -rf t-data") != 0)
        exit(2);
    mk("");
    mk("ps5-framegen-logs");
    g_out[0] = 0;
}
static int current_mm_mode(void) {
    bool on[MM_N];
    for (int i = 0; i < MM_N; i++) {
        char sw[64];
        snprintf(sw, sizeof(sw), "ps5-fg-%s", MM_SW[i]);
        on[i] = has(sw);
    }
    return mm_mode(on);
}
#define BASE_1270 GP_MODEL_BASE, 0x12700000u

int main(void) {
    fresh("clean install defaults to 60FPS+ Performance (HDR ON, FSR3 + GAME TAA, 120 Hz)");
    fg_cleanup();
    CHECK(!strstr(g_out, "cleanup:"), "no cleanup line when nothing was left");
    fg_profiles(BASE_1270);
    CHECK(!strcmp(mark(), "perf-60plus\n"), "default mark is perf-60plus");
    CHECK(current_mm_mode() == MODE_60PLUS, "default profile maps to MODE_60PLUS");
    CHECK(has("ps5-fg-fsr3") && has("ps5-fg-hudalways") && has("ps5-fg-patch-120hz") &&
              has("ps5-fg-patch-fps-unlock") && has("ps5-fg-late") && has("ps5-fg-noadapt") &&
              has("ps5-fg-upscaler-taa") && !has("ps5-fg-upscaler-fsr4") && has("ps5-fg-render-1080") &&
              has("ps5-fg-patch-seriess") && has("ps5-fg-patch-lightgfx") && has("ps5-fg-patch-skipintro") &&
              has("ps5-fg-fan-70") && has("ps5-fg-patch-weather-story") && has("ps5-fg-stats"),
          "perf-60plus switches set (including fan-70, patch-weather-story, stats)");
    g_out[0] = 0;
    fg_profiles(BASE_1270);
    CHECK(g_out[0] == 0, "next start leaves existing settings untouched");

    fresh("user settings already present: left untouched");
    mk("ps5-fg-mvfg");
    mk("ps5-fg-hudalways");
    fg_profiles(BASE_1270);
    CHECK(!has("ps5-fg-patch-noblur"), "no auto-profile over existing settings");
    CHECK(!strcmp(mark(), "own settings\n"), "marked as own settings");

    fresh("settings.txt edit leaving all switches off: respected");
    fg_edit_applied = 1;
    fg_profiles(BASE_1270);
    fg_edit_applied = 0;
    CHECK(!has("ps5-fg-patch-noblur") && !has("ps5-fg-fsr3"), "settings.txt edit not overwritten");

    fresh("every built-in profile maps to its expected mode and enforces HDR+120Hz+FSR3");
    static const struct {
        const char *id;
        int mode;
    } want_modes[] = {
        {"perf-60plus", MODE_60PLUS},
        {"smooth-60", MODE_60},
        {"ps5-60", MODE_60},
    };
    for (size_t i = 0; i < sizeof(want_modes) / sizeof(want_modes[0]); i++) {
        char req[64];
        snprintf(req, sizeof(req), "ps5-fg-profile-%s", want_modes[i].id);
        mk(req);
        fg_profiles(BASE_1270);
        CHECK(!has(req), "profile request folder removed");
        CHECK(current_mm_mode() == want_modes[i].mode, "profile maps to expected MODE_*");
        CHECK(has("ps5-fg-fsr3") && has("ps5-fg-hudalways") && has("ps5-fg-patch-120hz"),
              "profile sets fsr3, hudalways, 120hz");
        if (strcmp(want_modes[i].id, "ps5-60") == 0)
            CHECK(has("ps5-fg-patch-lightgfx-off") && !has("ps5-fg-patch-seriess") && !has("ps5-fg-patch-lightgfx"),
                  "ps5-60 uses PS5 Mode stock graphics");
        else
            CHECK(has("ps5-fg-patch-seriess") && has("ps5-fg-patch-lightgfx") && !has("ps5-fg-patch-lightgfx-off") &&
                      has("ps5-fg-upscaler-taa") && !has("ps5-fg-upscaler-fsr4"),
                  "perf-60plus/smooth-60 use Performance graphics + GAME TAA 1080p");
    }

    fresh("mode round-trip across mm_on -> mm_mode");
    static const int modes[] = {MODE_60PLUS, MODE_60, MODE_OFF};
    for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
        bool on[MM_N];
        for (int s = 0; s < MM_N; s++)
            on[s] = mm_on(modes[m], s);
        CHECK(mm_mode(on) == modes[m], "mm_mode round-trip");
    }

    fresh("a leftover f4-x3 / f4-x4 switch (removed layouts) does not change the mode");
    fg_profiles(BASE_1270);
    mk("ps5-fg-f4-x3");
    mk("ps5-fg-f4-x4");
    CHECK(current_mm_mode() == MODE_60PLUS, "mode still 60FPS+ with the old switches left on");

    fresh("requested profile clears stale menu settings while keeping presets");
    mk("ps5-fg-profile-perf-60plus");
    mk("ps5-fg-rcas-med");
    mk("ps5-fg-color-cinema");
    mk("ps5-fg-render-720");
    mk("ps5-fg-presets");
    mkfile("ps5-fg-presets/mine.txt", "x\n");
    fg_profiles(BASE_1270);
    CHECK(!has("ps5-fg-rcas-med") && !has("ps5-fg-color-cinema") && !has("ps5-fg-render-720"),
          "old menu settings cleared");
    CHECK(has("ps5-fg-presets/mine.txt"), "user presets kept");

    fresh("cleanup removes test/debug switches and keeps user settings");
    mk("ps5-fg-off");
    mk("ps5-fg-hidegens");
    mk("ps5-fg-x2");
    mk("ps5-fg-hudalways");
    mk("ps5-fg-fsr3");
    fg_cleanup();
    CHECK(!has("ps5-fg-off") && !has("ps5-fg-hidegens") && !has("ps5-fg-x2"), "debug switches removed");
    CHECK(has("ps5-fg-hudalways") && has("ps5-fg-fsr3"), "user settings kept");

    printf("\nprofiles_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
