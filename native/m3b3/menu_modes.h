/* menu_modes.h - FloridaPerf's Mode row and the /data/ps5-fg-* switches it maps to (Base PS5 · 120 Hz HDR).
 * Plain C, shared across menu.inc, loop_label_inline.inc, f5_pick.h, and native/one/tests/profiles_test.c. */
#ifndef MENU_MODES_H
#define MENU_MODES_H
#include <stdbool.h>

enum
{
    MODE_60PLUS = 0, /* DEFAULT: uncapped/VRR base + 1 generated (60fps+ on 120 Hz HDR) */
    MODE_60,         /* Locked 30 real + 1 generated = 60 shown in 120 Hz HDR (each image held 2 vblanks) */
    MODE_OFF,        /* No frame generation: game's own 30 fps at 120 Hz HDR (native pacing) */
    MODE_OTHER       /* Manual switches left untouched by the menu */
};

enum
{
    MM_GENS0 = 0,
    MM_GENS1,
    MM_FPS30, /* Keep the game's 30 fps step at 120 Hz */
    MM_F4_X3, /* Legacy switch cleaned up by menu/profiles */
    MM_F4_X4,
    MM_FPS_40,
    MM_FPS_UNLOCK,
    MM_FPS_FULL,
    MM_120HZ,
    MM_N
};

static const char *const MM_SW[MM_N] = {"gens0",     "gens1",           "fps30",          "f4-x3",          "f4-x4",
                                        "patch-fps-40", "patch-fps-unlock", "patch-fps-full", "patch-120hz"};

static inline bool mm_wants_unlocked(int mode)
{
    return mode == MODE_60PLUS;
}

static inline bool mm_wants_30fps(int mode)
{
    return mode == MODE_60 || mode == MODE_OFF;
}

static inline unsigned mm_target_gens(int mode)
{
    return (mode == MODE_60PLUS || mode == MODE_60) ? 1u : 0u;
}

/* Switches written by a mode (menu.inc / profiles_test.c). */
static inline bool mm_on(int mode, int sw)
{
    switch (sw)
    {
    case MM_GENS0:
        return mode == MODE_OFF;
    case MM_GENS1:
        return mode == MODE_60PLUS || mode == MODE_60;
    case MM_FPS30:
        return mode == MODE_60 || mode == MODE_OFF;
    case MM_FPS_UNLOCK:
        return mode == MODE_60PLUS;
    case MM_120HZ:
        return mode == MODE_60PLUS || mode == MODE_60 || mode == MODE_OFF;
    default:
        return false;
    }
}

/* Mode represented by a set of switches. */
static inline int mm_mode(const bool on[MM_N])
{
    const bool g0 = on[MM_GENS0], g1 = on[MM_GENS1], fps30 = on[MM_FPS30];
    const bool x3 = on[MM_F4_X3], x4 = on[MM_F4_X4], fps40 = on[MM_FPS_40];
    const bool fps_unlock = on[MM_FPS_UNLOCK], fps_full = on[MM_FPS_FULL];
    if (x3 || x4 || fps_full)
        return MODE_OTHER;
    if (g0 && !g1 && !fps_unlock && !fps40)
        return MODE_OFF;
    if (g1 && !g0 && (fps_unlock || fps40) && !fps30)
        return MODE_60PLUS;
    if (!g0 && !fps_unlock && !fps40 && (fps30 || g1))
        return MODE_60;
    return MODE_OTHER;
}
#endif
