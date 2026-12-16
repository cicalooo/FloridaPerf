/* menu_fps.h - the pause and map menus' frame rate (the Tuning page's Menus row): when the game is in a menu, and how
 * many vblanks a frame takes there. Pure logic, no console code (host test: tests/run_menu_fps_test.sh); the module's
 * side is menu_fps_poll in loop_label_inline.inc.
 *
 * In a pause or map menu the game draws no 3D frame: its upscaler is not called while its flips go on. Seen from the
 * MENU_POLL_MS (100 ms) poll: a menu after MENU_STILL_POLLS polls in a row with at least MENU_MIN_FLIPS flips and no
 * 3D frame (~200 ms: a cut or single missed frame is not one), back at the first poll with MENU_BACK_CALLS 3D frames. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MENU_POLL_MS 100u
#define MENU_STILL_POLLS 2
#define MENU_MIN_FLIPS 2 /* in a 100 ms poll: the game is flipping (~3-4 flips at 30-40 fps), not stopped */
#define MENU_BACK_CALLS 2
#define MENU_FPS_REFRESH 0xffffffffu /* match console refresh Hz (1 vblank when game_vb allows) */

struct menu_fps_state {
    bool fast; /* in a menu, at the row's rate */
    int still; /* polls in a row that looked like a menu */
};

/* one poll: on = the row is on and frame generation runs; d3d, dflips = 3D frames (upscaler calls) and flips since the
 * last poll. Returns the new state's fast. */
static inline bool menu_fps_step(struct menu_fps_state *st, bool on, uint64_t d3d, uint64_t dflips)
{
    if (!on)
        st->fast = false, st->still = 0;
    else if (!st->fast)
    {
        st->still = d3d == 0 && dflips >= MENU_MIN_FLIPS ? st->still + 1 : 0;
        st->fast = st->still >= MENU_STILL_POLLS;
    }
    else if (d3d >= MENU_BACK_CALLS)
        st->fast = false, st->still = 0;
    return st->fast;
}

/* vblanks a frame in a menu: MENU_FPS_REFRESH -> 1 (screen refresh Hz), else rounded to whole vblanks of `hz`,
 * at least 1, and never fewer than game_vb (stock 1/30 s step keeps gameplay pace). */
static inline uint64_t menu_fps_vblanks(double hz, uint32_t fps, uint64_t game_vb)
{
    uint64_t k = (fps == MENU_FPS_REFRESH) ? 1u : (hz > 0.0 && fps ? (uint64_t)(hz / (double)fps + 0.5) : 1u);
    if (k < 1u)
        k = 1u;
    return k > game_vb ? k : game_vb;
}

/* true when a menu can run natively faster than gameplay (no stock 1/30 s lock holding it to game_vb): drop generated
 * frames and 2-vblank holds so the menu hits the screen's native refresh without FG flip queuing. */
static inline bool menu_fps_bypass_fg(bool fast, uint64_t menu_vb, uint64_t game_vb)
{
    return fast && (game_vb == 0u || menu_vb < game_vb);
}
