/* profiles.inc - FloridaPerf settings profiles: named sets of /data/ps5-fg-* switches (Base PS5 · 120 Hz HDR).
 *
 * Clean install applies perf-40-80 (40->80 2x FG, FSR3, HDR-safe HUD ALWAYS, LATE timing, 1080p -> 1440p).
 * Consoles with existing menu settings are left untouched. Requests via /data/ps5-fg-profile-<id> apply on demand.
 * Included by ps5fg.c after patches.inc. */
#ifndef FG_PROFILE_ROOT
#define FG_PROFILE_ROOT "/data"
#endif
#ifndef FG_PROFILE_MARK
#define FG_PROFILE_MARK "/data/ps5-framegen-logs/ps5-fg-profile.txt"
#endif
#define FG_PROFILE_MAX_ON 24
struct fg_profile {
    const char *id;    /* /data/ps5-fg-profile-<id> */
    const char *title; /* for the log */
    int model;
    uint32_t fw;
    const char *on[FG_PROFILE_MAX_ON];
};

static const char *const FG_SETTINGS[] = {
    "mvfg", "fsr3", "gens0", "gens1", "fps30", "f4-fg", "f4-x3", "f4-x4", "huddetect", "hudalways",
    "nohudmask", "nostale", "nocut", "noguard", "nouimask", "uimaskdebug", "antilag", "nosuspend",
    "late", "noadapt", "menufps-60", "menufps-120", "stats",
    "rcas-low", "rcas-med", "rcas-high", "color-subtle", "color-vivid", "color-cinema",
    "upscaler-taa", "upscaler-fsr4", "upscaler-fsr4full", "fsr4-skip-taa", "render-1080", "render-720", "upscale-keep", "lodbias-auto",
    "noauto",
    "profile-balanced", "profile-fast", "profile-perf", "profile-1080", "profile-720", "launch-upscale",
    "patch-fps-unlock", "patch-fps-40", "patch-fps-full", "patch-120hz", "patch-noblur", "patch-fpscounter",
    "patch-gpumem", "patch-skipintro", "patch-closefix", "patch-weather", "patch-fov-110", "patch-fov-120",
    "patch-fov-130", "patch-fov-140", "patch-weather-story", "patch-gfxtab", "patch-lightgfx", "patch-lightgfx-off",
    "patch-noblur-off", "patch-seriess", "patch-seriess-low", "patch-seriess-off", "patch-gamegfx",
    "patch-seriesx", "patch-gamegfx-full",
    "fan-70", "fan-65", "fan-60", "fan-55", "fan-50"};

static const struct fg_profile FG_PROFILES[] = {
    {"perf-40-80", "40->80 Performance (default, Base PS5 120 Hz HDR)", GP_MODEL_UNKNOWN, 0u,
     {"fsr3", "gens1", "f4-fg", "patch-fps-40", "patch-120hz", "hudalways", "antilag", "late", "noadapt",
      "upscaler-fsr4", "fsr4-skip-taa", "render-1080", "upscale-keep", "lodbias-auto", "menufps-120", "patch-noblur",
      "patch-seriess", "patch-lightgfx", "patch-skipintro", "patch-closefix", NULL}},
    {"smooth-30-60", "30->60 Smooth (1080p, steady 30->60 in heavy areas)", GP_MODEL_UNKNOWN, 0u,
     {"fsr3", "gens1", "f4-fg", "fps30", "patch-120hz", "hudalways", "antilag", "late",
      "upscaler-fsr4", "fsr4-skip-taa", "render-1080", "upscale-keep", "lodbias-auto", "menufps-120", "patch-noblur",
      "patch-seriess", "patch-lightgfx", "patch-skipintro", "patch-closefix", NULL}},
    {"quality-30-60", "30->60 Quality (native 1440p, PS5 Mode graphics)", GP_MODEL_UNKNOWN, 0u,
     {"fsr3", "gens1", "f4-fg", "fps30", "patch-120hz", "hudalways", "antilag", "late",
      "menufps-120", "patch-noblur", "patch-lightgfx-off", "patch-skipintro", "patch-closefix", NULL}},
    {"bonus-40-120", "40->120 Bonus 3x (FSR3, 1080p -> 1440p)", GP_MODEL_UNKNOWN, 0u,
     {"fsr3", "f4-fg", "f4-x3", "patch-fps-40", "patch-120hz", "hudalways", "antilag", "late",
      "upscaler-fsr4", "fsr4-skip-taa", "render-1080", "upscale-keep", "lodbias-auto", "menufps-120", "patch-noblur",
      "patch-seriess", "patch-lightgfx", "patch-skipintro", "patch-closefix", NULL}},
    {"bonus-30-120", "30->120 Bonus 4x (FSR3, 1080p -> 1440p)", GP_MODEL_UNKNOWN, 0u,
     {"fsr3", "f4-fg", "f4-x4", "fps30", "patch-120hz", "hudalways", "antilag", "late",
      "upscaler-fsr4", "fsr4-skip-taa", "render-1080", "upscale-keep", "lodbias-auto", "menufps-120", "patch-noblur",
      "patch-seriess", "patch-lightgfx", "patch-skipintro", "patch-closefix", NULL}},
};
#define FG_PROFILE_N (sizeof(FG_PROFILES) / sizeof(FG_PROFILES[0]))

static int fg_profile_has(const struct fg_profile *p, const char *sw) {
    for (int i = 0; i < FG_PROFILE_MAX_ON && p->on[i]; i++)
        if (!strcmp(p->on[i], sw))
            return 1;
    return 0;
}
static int fg_switch_on(const char *sw) {
    char path[128];
    struct stat st;
    snprintf(path, sizeof(path), FG_PROFILE_ROOT "/ps5-fg-%s", sw);
    return stat(path, &st) == 0;
}
static void fg_profile_apply(const struct fg_profile *p, const char *why) {
    char path[128], set[384], cleared[768];
    size_t ns = 0, nc = 0;
    set[0] = cleared[0] = 0;
    for (size_t i = 0; i < sizeof(FG_SETTINGS) / sizeof(FG_SETTINGS[0]); i++) {
        const char *sw = FG_SETTINGS[i];
        if (fg_profile_has(p, sw) || !fg_switch_on(sw))
            continue;
        snprintf(path, sizeof(path), FG_PROFILE_ROOT "/ps5-fg-%s", sw);
        if (rmdir(path) == 0 || unlink(path) == 0) {
            const int k = snprintf(cleared + nc, sizeof(cleared) - nc, " %s", sw);
            if (k > 0 && (size_t)k < sizeof(cleared) - nc)
                nc += (size_t)k;
        }
    }
    for (int i = 0; i < FG_PROFILE_MAX_ON && p->on[i]; i++) {
        snprintf(path, sizeof(path), FG_PROFILE_ROOT "/ps5-fg-%s", p->on[i]);
        (void)mkdir(path, 0777);
        const int k = snprintf(set + ns, sizeof(set) - ns, " %s", p->on[i]);
        if (k > 0 && (size_t)k < sizeof(set) - ns)
            ns += (size_t)k;
    }
    int fd = open(FG_PROFILE_MARK, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) {
        (void)write(fd, p->id, strlen(p->id));
        (void)write(fd, "\n", 1);
        close(fd);
    }
    out("profile: \"%s\" (%s) applied - %s. On:%s.%s%s%s Change any of it in the in-game menu.\n", p->title, p->id, why, set,
        nc ? " Switched off:" : "", nc ? cleared : "", nc ? "." : "");
}

static int fg_edit_applied = 0;
static inline void fg_auto_request_drop(const char *why) {
    const char *const p = FG_PROFILE_ROOT "/ps5-fg-preset-auto";
    struct stat st;
    if (stat(p, &st) != 0)
        return;
    if (rmdir(p) != 0)
        (void)unlink(p);
    out("profile: the AUTO preset request is dropped - %s\n", why);
}

static void fg_profiles(int model, uint32_t fw) {
    (void)model, (void)fw;
    char path[128];
    struct stat st;
    for (size_t i = 0; i < FG_PROFILE_N; i++) {
        snprintf(path, sizeof(path), FG_PROFILE_ROOT "/ps5-fg-profile-%s", FG_PROFILES[i].id);
        if (stat(path, &st) == 0) {
            (void)rmdir(path);
            fg_profile_apply(&FG_PROFILES[i], "asked for with its folder");
            return;
        }
    }
    for (size_t i = 0; i < sizeof(FG_SETTINGS) / sizeof(FG_SETTINGS[0]); i++)
        if (fg_switch_on(FG_SETTINGS[i])) {
            if (stat(FG_PROFILE_MARK, &st) == 0)
                return;
            int fd = open(FG_PROFILE_MARK, O_WRONLY | O_CREAT | O_TRUNC, 0777);
            if (fd >= 0) {
                (void)write(fd, "own settings\n", 13);
                close(fd);
            }
            out("profile: this console has settings of its own: left as they are (built-in profiles: %s..%s)\n",
                FG_PROFILES[0].id, FG_PROFILES[FG_PROFILE_N - 1].id);
            return;
        }
    if (fg_edit_applied) {
        out("profile: no settings on this console after the settings.txt edit just applied - left as the edit asks\n");
        return;
    }
    fg_profile_apply(&FG_PROFILES[0], "clean install (Base PS5 120 Hz HDR default)");
}
