/* menu_modes.h - FloridaPerf's Mode row and the /data/ps5-fg-* switches it maps to (Base PS5 · 120 Hz HDR).
 * Plain C, shared across menu.inc, loop_label_inline.inc, f5_pick.h, and native/one/tests/profiles_test.c. */
#ifndef MENU_MODES_H
#define MENU_MODES_H
#include <stdbool.h>

enum
{
    MODE_40_80 = 0, /* DEFAULT: 40 LOCK + 1 generated = ~80 shown in 120 Hz VRR */
    MODE_30_60,     /* 30 real + 1 generated = 60 shown in 120 Hz (each image held 2 vblanks) */
    MODE_40_120,    /* Bonus 3x: 40 LOCK + 2 generated = 120 shown in 120 Hz (FSR3, 1440p) */
    MODE_30_120,    /* Bonus 4x: 30 real + 3 generated = 120 shown in 120 Hz (FSR3, 1440p) */
    MODE_OFF,       /* Game as shipped: 30 fps, no frame generation */
    MODE_OTHER      /* Manual switches left untouched by the menu */
};

enum
{
    MM_GENS0 = 0,
    MM_GENS1,
    MM_FPS30, /* Keep the game's 30 fps step at 120 Hz (30->60 or bonus 30->120) */
    MM_F4_X3, /* Bonus 3x layout switch (/data/ps5-fg-f4-x3) */
    MM_F4_X4, /* Bonus 4x layout switch (/data/ps5-fg-f4-x4) */
    MM_FPS_40,
    MM_FPS_UNLOCK,
    MM_FPS_FULL,
    MM_120HZ,
    MM_N
};

static const char *const MM_SW[MM_N] = {"gens0",     "gens1",           "fps30",          "f4-x3",          "f4-x4",
                                        "patch-fps-40", "patch-fps-unlock", "patch-fps-full", "patch-120hz"};

static inline bool mm_is_bonus(int mode)
{
    return mode == MODE_40_120 || mode == MODE_30_120;
}

static inline bool mm_wants_40fps(int mode)
{
    return mode == MODE_40_80 || mode == MODE_40_120;
}

static inline bool mm_wants_30fps(int mode)
{
    return mode == MODE_30_60 || mode == MODE_30_120 || mode == MODE_OFF;
}

static inline unsigned mm_target_gens(int mode)
{
    switch (mode)
    {
    case MODE_40_80:
    case MODE_30_60:
        return 1u;
    case MODE_40_120:
        return 2u;
    case MODE_30_120:
        return 3u;
    default:
        return 0u;
    }
}

/* Switches written by a mode (menu.inc / profiles_test.c). */
static inline bool mm_on(int mode, int sw)
{
    switch (sw)
    {
    case MM_GENS0:
        return mode == MODE_OFF;
    case MM_GENS1:
        return mode == MODE_40_80 || mode == MODE_30_60;
    case MM_FPS30:
        return mode == MODE_30_60 || mode == MODE_30_120;
    case MM_F4_X3:
        return mode == MODE_40_120;
    case MM_F4_X4:
        return mode == MODE_30_120;
    case MM_FPS_40:
        return mode == MODE_40_80 || mode == MODE_40_120;
    case MM_120HZ:
        return mode == MODE_40_80 || mode == MODE_30_60 || mode == MODE_40_120 || mode == MODE_30_120;
    default:
        return false;
    }
}

/* Mode represented by a set of switches. */
static inline int mm_mode(const bool on[MM_N])
{
    const bool g0 = on[MM_GENS0], g1 = on[MM_GENS1], hz = on[MM_120HZ], fps30 = on[MM_FPS30];
    const bool x3 = on[MM_F4_X3], x4 = on[MM_F4_X4], fps40 = on[MM_FPS_40];
    if (on[MM_FPS_UNLOCK] || on[MM_FPS_FULL])
        return MODE_OTHER;
    if (g0 && !g1 && !hz && !fps40 && !fps30 && !x3 && !x4)
        return MODE_OFF;
    if (x4 && !g0 && !g1 && hz && fps30 && !fps40 && !x3)
        return MODE_30_120;
    if (x3 && !g0 && !g1 && hz && fps40 && !fps30 && !x4)
        return MODE_40_120;
    if (g1 && !g0 && hz && fps40 && !fps30 && !x3 && !x4)
        return MODE_40_80;
    if (!g0 && !fps40 && !x3 && !x4 && (fps30 || !hz))
        return MODE_30_60;
    return MODE_OTHER;
}
#endif
