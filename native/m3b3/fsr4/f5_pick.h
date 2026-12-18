/* f5_pick.h - the pure decisions of Frame gen's memory layout beside FSR4 and of how many generated frames a real one
 * carries, and copy first (F5d S5). No Vulkan, no globals: fsr4_f4.inc feeds it the console's numbers, the host test
 * (tests/f5_pick_test.cpp) the numbers of the 12-10 run.
 *
 * The layouts, decided once at module start, before FSR4's reservation:
 *   F5_TIER_F4N      Frame gen takes the ring-3 store (F4n: 4K by giving the store)
 *   F5_TIER_BOTH     FSR4's reservation + the diet store (F4q)
 *   F5_TIER_BOTH_M8  the same, 8 MiB taken from FSR4's 16 MiB margin */
#pragma once
#include <stdint.h>

#include "f4v_pick.h" /* F5d S5: take_buffer's round robin (f4v_next_buf) */
#include "../menu_modes.h" /* FloridaPerf unified mode table */

enum
{
    F5_TIER_F4N = 0,
    F5_TIER_BOTH = 1,
    F5_TIER_BOTH_M8 = 2
};
#define F5_HEADROOM (80ull << 20) /* left free for the game after both pools (fsr4_f4.inc F4FG_HEADROOM) */
#define F5_M8 (8ull << 20)

/* sum / big: the kernel's free direct memory, summed and its largest block. need: FSR4's reservation (0: FSR4 was not
 * picked at launch). pool1: the diet store's pool (P + one output, one pyramid; 0: the driver refused it, or it is
 * switched off). *take: what FSR4 reserves in a BOTH tier (need in F4N: the caller sizes that layout itself). */
static inline int f5_tier(uint64_t sum, uint64_t big, uint64_t need, uint64_t pool1, uint64_t *take)
{
    *take = need;
    if (pool1 == 0)
        return F5_TIER_F4N;
    const int64_t keep = (int64_t)sum - (int64_t)need - (int64_t)pool1;
    if (keep >= (int64_t)F5_HEADROOM && big >= need && big >= pool1)
        return F5_TIER_BOTH;
    if (keep + (int64_t)F5_M8 >= (int64_t)F5_HEADROOM && need > F5_M8 && big >= need - F5_M8 && big >= pool1)
    {
        *take = need - F5_M8;
        return F5_TIER_BOTH_M8;
    }
    return F5_TIER_F4N;
}

/* ---- F5d S1: the Frame gen pool, placed as fsr4_f4.inc f4fg_build makes it ----
 * The store (the frame ring, or the diet store's P, then the outputs) and MOTION (mvfg.inc mvfg_init: snapshot, keys,
 * tags, masks, the dilated image, then the pyramids level by level, pyramid by pyramid within a level), each at the
 * next free byte its alignment (and the buffer-image granularity) allows, + margin, rounded up to 2 MiB. f4fg_size asks
 * the driver for each one's size and alignment (throw-away images and buffers) and hands them here; the host test hands
 * a table that gives the console's own numbers */
struct f5_req
{
    uint64_t size, align;
};
#define F5_FG_LEVELS_MAX 16
struct f5_fg_reqs
{
    f5_req frame;                  /* a frame-ring image (the diet store: P) */
    f5_req out;                    /* an output image */
    f5_req snap, keys, tags, masks; /* MOTION's buffers */
    f5_req dil;                    /* its dilated image */
    f5_req lvl[F5_FG_LEVELS_MAX];  /* a pyramid's levels 0..nlvl-1 */
    uint32_t nlvl;
};
/* the layout: frames 3 = F4i's ring-3 store, 1 = the diet store (P) */
struct f5_layout
{
    uint32_t frames, outs, pyramids;
};
static inline f5_layout f5_fg_layout(bool diet)
{
    if (!diet)
        return f5_layout{3u, 2u, 2u}; /* F4i: ring 3, outputs [0][0] + [1][0], two pyramids */
    return f5_layout{1u, 1u, 1u}; /* F4q C0: P + one output, one pyramid */
}
static inline uint64_t f5_align(uint64_t v, uint64_t a)
{
    return a > 1u ? (v + a - 1u) / a * a : v;
}
static inline void f5_place(const f5_req &r, uint64_t gran, uint64_t *at)
{
    *at = f5_align(*at, r.align > gran ? r.align : gran) + r.size;
}
/* the pool's bytes; *store / *motion: the placed end of the store, the rest (MOTION) */
static inline uint64_t f5_fg_pool(const f5_fg_reqs *r, uint64_t gran, f5_layout lay, uint64_t margin, uint64_t *store,
                                  uint64_t *motion)
{
    uint64_t at = 0;
    for (uint32_t i = 0; i < lay.frames; i++)
        f5_place(r->frame, gran, &at);
    for (uint32_t i = 0; i < lay.outs; i++)
        f5_place(r->out, gran, &at);
    const uint64_t s = at;
    f5_place(r->snap, gran, &at);
    f5_place(r->keys, gran, &at);
    f5_place(r->tags, gran, &at);
    f5_place(r->masks, gran, &at);
    f5_place(r->dil, gran, &at);
    for (uint32_t l = 0; l < r->nlvl && l < F5_FG_LEVELS_MAX; l++)
        for (uint32_t h = 0; h < lay.pyramids; h++)
            f5_place(r->lvl[l], gran, &at);
    *store = s;
    *motion = at - s;
    return f5_align(at + margin, 2ull << 20);
}

/* the generated frames a real one carries: one in 60FPS+ and 60FPS while Frame gen is built, else none */
static inline uint32_t f5_gens_for_mode(bool fg_on, int mode)
{
    return fg_on && mode != MODE_OFF ? 1u : 0u;
}

/* ---- F5d S5 (THIET-KE-F5D-X4.md 6): copy first, flip after ----
 * On the diet store block n writes the outputs and P that present n - 1 reads, so block n's copy flag waits until
 * present n - 1 reads them no more. In F5c that is g_present_done, set after the job's LAST FLIP: with its images one
 * gap apart, a job can take longer than the game's GPU time for the next frame, and the GPU stands waiting. Copy first:
 * the job's images (its generated frames in order, then the real one) are copied into free display buffers as early as VideoOut lets the buffers go - by a copier thread, one at a time, in flip order - g_present_copied
 * = n once the last of them is copied, and the present thread flips them at the same gaps as before. The copy flag
 * waits for g_present_copied (loop_label_inline.inc present_released).
 * A buffer is FREE as take_buffer has it: its last flip is older than the flip on screen - neither shown nor queued.
 * Copy first adds RESERVED: copied, or being copied, for an image of this job that is not flipped yet (a reserved
 * buffer's old flips are long gone, so take_buffer's test alone would hand it out again). The buffer asked for next
 * is always take_buffer's own (f4v_next_buf over the same round robin: a buffer a screenshot pins is skipped); one that
 * is not free yet is waited for, never passed over, so the buffers are filled in the order they are flipped. With a
 * pin the ring is 3 buffers and fewer images go ahead. */
#define F5P_BUFS 4u   /* our display buffers */
#define F5P_IMAGES 4u /* a job's images at the most: three generated frames and the real one */

/* copy first runs only with /data/ps5-fg-f5-copyfirst; /data/ps5-fg-f5-copyfirst-off wins over it (the way back, live) */
static inline bool f5p_on(bool sw_copyfirst, bool sw_off)
{
    return !sw_off && sw_copyfirst;
}

/* this present job goes the copy-first way: on, the copier thread up, presented by the present thread (not the worker
 * showing frames itself), with 1..3 generated frames (a real-only job has nothing to copy ahead), and no capture of
 * the frame set or of the UI's real frames running (they read the job's images after each flip: the old path keeps
 * them) */
static inline bool f5p_job_ok(bool on, bool copier_ok, bool present_thread, uint32_t gens, bool capture)
{
    return on && copier_ok && present_thread && gens >= 1u && gens <= F5P_IMAGES - 1u && !capture;
}

/* take_buffer's test: with `pending` flips queued, the one on screen is flip vo_flips - pending - 1; buffer b is free
 * once its last flip (last_b) is older than that. pending < 0: VideoOut's status failed - not free */
static inline bool f5p_free(int64_t last_b, int64_t vo_flips, int64_t pending)
{
    return pending >= 0 && last_b < vo_flips - pending - 1;
}

/* the buffer for the next copy, or -1 (not now). The candidate is take_buffer's (f4v_next_buf over *rr: the pinned
 * buffer, pin 0..3, skipped); it is given only when free and not reserved (bit b of `reserved`). *rr and *skips move
 * only when a buffer is given, so a refused candidate stays the next one asked for */
static inline int f5p_take(uint32_t *rr, int pin, uint64_t *skips, uint32_t reserved, const int64_t last[F5P_BUFS],
                           int64_t vo_flips, int64_t pending)
{
    uint32_t r = *rr;
    uint64_t sk = 0;
    const uint32_t b = f4v_next_buf(&r, pin, &sk);
    if ((reserved >> b) & 1u)
        return -1;
    if (!f5p_free(last[b], vo_flips, pending))
        return -1;
    *rr = r;
    if (skips)
        *skips += sk;
    return (int)b;
}

/* the job's next step. n images; posted: handed to the copier (each into its own reserved buffer); copied: done by the
 * copier (in order: copied <= posted); flipped (flipped <= copied); buf: f5p_take gave a buffer just now */
enum
{
    F5P_POST = 0,  /* hand the next image to the copier, into that buffer */
    F5P_FLIP,      /* flip the next image once its time comes: the first of a block at once (show()'s pace: the even-
                    * pacing grid), each other one gap after the one before */
    F5P_WAIT_BUF,  /* nothing of the job in flight and no buffer free: take_buffer's own wait, a vblank at a time */
    F5P_WAIT_COPY, /* the copier is still on the next image to flip */
    F5P_DONE
};
static inline int f5p_next(uint32_t n, uint32_t posted, uint32_t flipped, uint32_t copied, bool buf)
{
    if (flipped >= n)
        return F5P_DONE;
    if (posted < n && buf)
        return F5P_POST;
    if (flipped < copied)
        return F5P_FLIP;
    if (posted == flipped)
        return F5P_WAIT_BUF;
    return F5P_WAIT_COPY;
}

/* F5P_FLIP's wait (the flip's time, as pace_before_flip has it: due = the previous flip + gap; a flip already late, or a
 * due more than a gap away - a clock step - goes at once). While an image still waits for a buffer (poll) the wait is
 * cut into slices of at most F5P_SLICE_US, so the buffer is taken soon after VideoOut lets it go; the last
 * F5P_TAIL_US are waited as pace_before_flip waits them. Returns the microseconds to sleep now, or 0: wait the rest
 * whole (pace_before_flip) and flip */
#define F5P_SLICE_US 500ull
#define F5P_TAIL_US 1500ull
static inline uint64_t f5p_slice_us(bool poll, bool first, uint64_t left_us, uint64_t gap_us)
{
    if (!poll || first || gap_us == 0u || left_us == 0u || left_us > gap_us || left_us <= F5P_TAIL_US)
        return 0u;
    const uint64_t us = left_us - 1000u; /* wake 1 ms before it is due at the latest (pace_before_flip's own margin) */
    return us < F5P_SLICE_US ? us : F5P_SLICE_US;
}

/* the present thread's wait for the copier (F5P_WAIT_COPY, and the job's start - F5d review): bounded. A copy takes
 * ~4.9 ms. A wait for one copy that has lasted F5P_LATE_US and F5P_LATE_POLLS polls is LATE: counted (the run file's
 * "early blocks:" line) and the first one logged. One that has lasted F5P_DEAD_US and F5P_DEAD_POLLS polls is DEAD: the
 * copier is taken as not running - the job stops waiting and copy first is off for the rest of the session (every job
 * then takes the old path). A time AND a count: a suspended console stops the present thread as well, and its one long
 * sleep is one poll, so a resume is never taken for a starved copier; and the present thread must have been running,
 * polling, while the copier did not copy */
#define F5P_LATE_US 50000ull
#define F5P_LATE_POLLS 200u
#define F5P_DEAD_US 2000000ull
#define F5P_DEAD_POLLS 4000u
enum
{
    F5P_COPY_WAIT = 0, /* keep waiting */
    F5P_COPY_LATE,     /* keep waiting; the wait is counted as late */
    F5P_COPY_DEAD      /* stop waiting: the copier is not running */
};
static inline int f5p_copy_wait(uint64_t waited_us, uint32_t polls)
{
    if (waited_us >= F5P_DEAD_US && polls >= F5P_DEAD_POLLS)
        return F5P_COPY_DEAD;
    if (waited_us >= F5P_LATE_US && polls >= F5P_LATE_POLLS)
        return F5P_COPY_LATE;
    return F5P_COPY_WAIT;
}
