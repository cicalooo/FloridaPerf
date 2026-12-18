/* f5_pick_test.cpp - host test of f5_pick.h:
 *   bash native/m3b3/fsr4/tests/run_f5_test.sh
 * (1) f5_tier is F4q's rule to the byte (f4q_diet_decide as it stood at F4z2, copied below), on the 12-10 run's
 *     numbers, at every edge and on 200 000 random kernels; FSR4 not picked at launch (it reserves nothing);
 * (2) the pool's placing (f5_fg_pool) is f4fg_size's of F5c to the byte for the diet and ring-3 stores, and a
 *     driver-like table gives the console's own pool (178.0);
 * (3) copy first, flip after - f5p_on / f5p_job_ok / f5p_take / f5p_next / f5p_slice_us / f5p_copy_wait (the present
 *     thread's bounded wait for the copier), and a model of VideoOut (one queued flip shown a vblank), the copier thread
 *     and the present thread's loop (cf_present's, on the same helpers) against the old path (take_buffer, copy, pace,
 *     flip, image by image): no buffer is ever written while on screen, queued or pinned, every image is flipped in
 *     order after its copy, g_present_copied comes after the job's last copy and never after the old path's
 *     g_present_done, the flips keep their gaps and come no later than the old path's;
 * (4) the generated frames a mode carries. */
#include "../f5_pick.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <vector>

static int g_checks = 0, g_failed = 0;
#define CHECK(c, what)                                                                                                 \
    do                                                                                                                 \
    {                                                                                                                  \
        g_checks++;                                                                                                    \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            g_failed++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, what);                                                            \
        }                                                                                                              \
    } while (0)

static uint64_t g_seed = 0x9e3779b97f4a7c15ull;
static uint64_t rnd(void)
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 7;
    g_seed ^= g_seed << 17;
    return g_seed;
}

#define MIB(x) ((uint64_t)((x) * 1048576.0))

/* F4z2's f4q_diet_decide, its decision only (fsr4_f4.inc at 704f045): 0 F4n, 1 BOTH, 2 BOTH (margin 8); *take as there */
static int f4z2_rule(uint64_t sum, uint64_t big, uint64_t all, uint64_t pool, bool off, uint64_t *take)
{
    const uint64_t m8 = 8ull << 20;
    const int64_t keep = (int64_t)sum - (int64_t)all - (int64_t)pool;
    *take = all;
    if (off)
        return 0;
    else if (!pool)
        return 0;
    else if (keep >= (int64_t)(80ull << 20) && big >= all && big >= pool)
        return 1;
    else if (keep + (int64_t)m8 >= (int64_t)(80ull << 20) && all > m8 && big >= all - m8 && big >= pool)
    {
        *take = all - m8;
        return 2;
    }
    return 0;
}

/* F5c's f4fg_size (fsr4_f4.inc at 3df6b11), its placing copied over the same requirements: frames, outputs, MOTION's
 * buffers and dilated image, then the levels, pyramid by pyramid within a level */
static uint64_t f5c_size(const f5_fg_reqs &q, uint64_t gran, bool diet, uint64_t *store, uint64_t *motion)
{
    auto align = [](uint64_t v, uint64_t a) { return a > 1u ? (v + a - 1u) / a * a : v; };
    auto place = [&](const f5_req &r, uint64_t *at) { *at = align(*at, r.align > gran ? r.align : gran) + r.size; };
    uint64_t at = 0;
    for (int i = 0; i < (diet ? 1 : 3); i++)
        place(q.frame, &at);
    for (int i = 0; i < (diet ? 1 : 2); i++)
        place(q.out, &at);
    const uint64_t s = at;
    place(q.snap, &at);
    place(q.keys, &at);
    place(q.tags, &at);
    place(q.masks, &at);
    place(q.dil, &at);
    for (uint32_t l = 0; l < q.nlvl; l++)
        for (int h = 0; h < (diet ? 1 : 2); h++)
            place(q.lvl[l], &at);
    *store = s;
    *motion = at - s;
    return align(at + (4ull << 20), 2ull << 20);
}

/* a driver-like table (64 KiB pages; the 4K images 32 MiB on 2 MiB; level 1 padded to 1024 x 576) that gives the
 * console's own numbers: store 64.0, MOTION 108.1, pool 178.0 (run-f4z2-1210b f4:4) */
static f5_fg_reqs console_reqs(void)
{
    const uint64_t P = 65536u;
    auto pg = [&](uint64_t b) { return f5_req{(b + P - 1u) / P * P, P}; };
    f5_fg_reqs q = {};
    q.frame = f5_req{32ull << 20, 2ull << 20};
    q.out = f5_req{32ull << 20, 2ull << 20};
    const uint64_t rn = 1920ull * 1080ull;
    q.snap = pg(rn * 8u * 3u);
    q.keys = pg(rn * 4u * 2u);
    q.tags = pg(256u * 4u);
    q.masks = pg((size_t)(3840u / 32u) * 2160u * 4u * 2u * 3u + 4096u * 4u * 3u + 120u * 68u * (2u + 3u * 8u) * 4u);
    q.dil = pg(rn * 8u);
    q.nlvl = 10;
    q.lvl[0] = pg(rn * 8u);
    q.lvl[1] = pg(1024ull * 576u * 8u);
    uint32_t w = 960, h = 540;
    for (uint32_t l = 2; l < q.nlvl; l++)
    {
        w = (w + 1u) / 2u, h = (h + 1u) / 2u;
        q.lvl[l] = pg((uint64_t)w * h * 8u);
    }
    return q;
}

/* ---- (9) F5d S5: a model of VideoOut, the copier thread and the present thread ----
 * Time in microseconds. VideoOut: a vblank every vb; at each one the next queued flip goes on screen (flip rate 0, a
 * flip a vblank); pending = the flips queued - what take_buffer's test reads. The copier: one copy at a time, in the
 * order handed over, each its own duration. Our counters as loop_label_inline.inc keeps them (g_vo_flips, g_buf_last,
 * g_rr, the F4v pin). Every vblank checks that the buffer it puts on screen is not reserved (copied or being copied
 * for an image not flipped yet) and is not being written. */
struct p5_req
{
    int b;
    int64_t start, end;
};
struct p5_world
{
    int64_t vb = 8342, next_vb = 0;
    std::deque<int64_t> q;   /* the flips queued (flip numbers) */
    int64_t cur = -1;        /* the flip on screen (-1: none of ours) */
    std::vector<int> flip_buf;
    int64_t vo_flips = 0;
    int64_t last[4] = {-1000, -1000, -1000, -1000};
    uint32_t rr = 0;
    int pin = -1;
    int64_t pin_until = 0;
    uint64_t skips = 0;
    std::vector<p5_req> reqs; /* every copy, in the copier's order */
    size_t live = 0;          /* reqs before this one are over */
    int64_t copier_free = 0;
    uint32_t reserved = 0;
    uint64_t guard_timeouts = 0;
    bool bad = false;
    int on_screen(void) const
    {
        return cur >= 0 ? flip_buf[(size_t)cur] : -1;
    }
    bool queued(int b) const
    {
        for (const int64_t f : q)
            if (flip_buf[(size_t)f] == b)
                return true;
        return false;
    }
    bool writing(int b, int64_t t) const
    {
        for (size_t i = live; i < reqs.size(); i++)
            if (reqs[i].b == b && reqs[i].start <= t && t < reqs[i].end)
                return true;
        return false;
    }
    void advance(int64_t t)
    {
        while (next_vb <= t)
        {
            if (!q.empty())
            {
                cur = q.front();
                q.pop_front();
            }
            while (live < reqs.size() && reqs[live].end <= next_vb)
                live++;
            const int s = on_screen();
            if (s >= 0 && (((reserved >> s) & 1u) || writing(s, next_vb)))
                bad = true; /* scanned out while reserved or written */
            next_vb += vb;
        }
        if (pin >= 0 && pin_until <= t)
            pin = -1;
    }
};
/* take_buffer: the candidate (f4v_next_buf, the pin skipped), then a vblank at a time until it is free, 16 at the most */
static int p5_take_buffer(p5_world &w, int64_t *t)
{
    w.advance(*t);
    const int b = (int)f4v_next_buf(&w.rr, w.pin, &w.skips);
    for (int i = 0; i < 16; i++)
    {
        w.advance(*t);
        if (f5p_free(w.last[b], w.vo_flips, (int64_t)w.q.size()))
            return b;
        *t = w.next_vb; /* sceVideoOutWaitVblank */
    }
    w.advance(*t);
    w.guard_timeouts++;
    return b;
}
/* a copy into b handed over at t (the copier starts it when it is free); b must be off screen, unqueued, unpinned and
 * unreserved right now */
static void p5_post(p5_world &w, int b, int64_t t, int64_t dur)
{
    w.advance(t);
    if (w.on_screen() == b || w.queued(b) || w.pin == b || ((w.reserved >> b) & 1u) || w.writing(b, t))
        w.bad = true;
    const int64_t s = t > w.copier_free ? t : w.copier_free;
    w.reqs.push_back(p5_req{b, s, s + dur});
    w.copier_free = s + dur;
    w.reserved |= 1u << b;
}
static void p5_flip(p5_world &w, int b, int64_t t, bool pins)
{
    w.advance(t);
    w.reserved &= ~(1u << b);
    w.flip_buf.push_back(b);
    w.q.push_back(w.vo_flips);
    w.last[b] = w.vo_flips;
    w.vo_flips++;
    /* F4v: a shot pins the buffer just flipped, for a while (the writer thread lets it go) */
    if (pins && w.pin < 0 && rnd() % 3u == 0u)
    {
        if (((w.reserved >> b) & 1u) || w.writing(b, t))
            w.bad = true;
        w.pin = b;
        w.pin_until = t + 1000 + (int64_t)(rnd() % 40000u);
    }
}
struct p5_out
{
    int64_t end, pub;
    int64_t flip[F5P_IMAGES];
    int64_t copy_end[F5P_IMAGES];
    bool stuck;
};
/* cf_present's loop (loop_label_inline.inc), the same helpers; poll: its usleep(50) while the copier works */
static p5_out p5_cf(p5_world &w, int64_t t, uint32_t n, const int64_t *dur, int64_t gap, int64_t poll, bool pins)
{
    p5_out o = {};
    const size_t base = w.reqs.size();
    uint32_t bufs[F5P_IMAGES] = {}, posted = 0, flipped = 0;
    int64_t prev = -1;
    for (int it = 0; it < 200000; it++)
    {
        w.advance(t);
        int b = -1;
        if (posted < n)
            b = f5p_take(&w.rr, w.pin, &w.skips, w.reserved, w.last, w.vo_flips, (int64_t)w.q.size());
        uint32_t copied = 0;
        while (copied < posted && w.reqs[base + copied].end <= t)
            copied++;
        const int act = f5p_next(n, posted, flipped, copied, b >= 0);
        if (act == F5P_DONE)
        {
            o.end = t;
            return o;
        }
        if (act == F5P_WAIT_BUF)
            b = p5_take_buffer(w, &t);
        if (act == F5P_POST || act == F5P_WAIT_BUF)
        {
            p5_post(w, b, t, dur[posted]);
            o.copy_end[posted] = w.reqs.back().end;
            if (posted + 1u == n)
                o.pub = w.reqs.back().end; /* the copier publishes g_present_copied after this copy */
            bufs[posted++] = (uint32_t)b;
            continue;
        }
        if (act == F5P_WAIT_COPY)
        {
            t += poll;
            continue;
        }
        /* F5P_FLIP: the first at once (vblank spacing: no grid), the others one gap after the one before */
        if (prev >= 0 && gap > 0 && t < prev + gap)
        {
            const uint64_t us = f5p_slice_us(posted < n, false, (uint64_t)(prev + gap - t), (uint64_t)gap);
            if (us != 0u)
            {
                t += (int64_t)us;
                continue;
            }
            t = prev + gap; /* pace_before_flip */
        }
        const uint32_t k = flipped++;
        if (w.reqs[base + k].end > t)
            w.bad = true; /* flipped before its copy was done */
        p5_flip(w, (int)bufs[k], t, pins);
        o.flip[k] = t;
        prev = t;
    }
    o.stuck = true;
    return o;
}
/* the old path (present_now before S5): take_buffer, the copy on the present thread, pace, flip - image by image;
 * g_present_done after the last flip */
static p5_out p5_old(p5_world &w, int64_t t, uint32_t n, const int64_t *dur, int64_t gap, bool pins)
{
    p5_out o = {};
    int64_t prev = -1;
    for (uint32_t k = 0; k < n; k++)
    {
        const int b = p5_take_buffer(w, &t);
        p5_post(w, b, t, dur[k]);
        t = w.reqs.back().end;
        o.copy_end[k] = t;
        if (prev >= 0 && gap > 0 && t < prev + gap)
            t = prev + gap;
        p5_flip(w, b, t, pins);
        o.flip[k] = t;
        prev = t;
    }
    o.end = o.pub = t;
    return o;
}

/* one cadence: n images a job, the flip gap, the real-frame interval, a copy's time. Warmed up on the old path, then
 * the same world twice: one job copy first, one the old way, from the same moment. Returns the job's start ->
 * g_present_copied (copy first) and -> g_present_done (old), averaged, in us; *lateness: the most a copy-first flip
 * came after the old path's */
static void p5_compare(uint32_t n, int64_t gap, int64_t ivl, int64_t copy, int trials, double *cf_avg, double *old_avg,
                       int64_t *lateness, bool *ok)
{
    double cf_sum = 0, old_sum = 0;
    int64_t late = 0;
    bool good = true;
    for (int i = 0; i < trials; i++)
    {
        p5_world w;
        w.next_vb = (int64_t)(rnd() % (uint64_t)w.vb);
        int64_t dur[F5P_IMAGES];
        for (uint32_t k = 0; k < F5P_IMAGES; k++)
            dur[k] = copy + (int64_t)(rnd() % 61u) - 30; /* +-30 us */
        int64_t start = 0;
        const int warm = 3 + (int)(rnd() % 5u);
        for (int j = 0; j < warm; j++)
        {
            const p5_out o = p5_old(w, start, n, dur, gap, false);
            start = (start + ivl > o.end ? start + ivl : o.end);
        }
        p5_world a = w, b = w;
        const int64_t poll = 50 + (int64_t)(rnd() % 101u);
        const p5_out c = p5_cf(a, start, n, dur, gap, poll, false);
        const p5_out d = p5_old(b, start, n, dur, gap, false);
        if (c.stuck || a.bad || b.bad || a.guard_timeouts || b.guard_timeouts)
            good = false;
        if (c.pub > d.pub)
            good = false; /* copied never after the old path's done */
        for (uint32_t k = 0; k < n; k++)
        {
            if (c.copy_end[k] > c.pub)
                good = false; /* published only once every copy is over */
            if (c.flip[k] - d.flip[k] > late)
                late = c.flip[k] - d.flip[k];
            if (k > 0 && gap > 0 && c.flip[k] - c.flip[k - 1] < gap)
                good = false; /* the gaps kept */
        }
        if (c.pub > c.end)
            good = false;
        cf_sum += (double)(c.pub - start);
        old_sum += (double)(d.pub - start);
    }
    *cf_avg = cf_sum / trials;
    *old_avg = old_sum / trials;
    *lateness = late;
    *ok = good;
}

int main(void)
{
    /* the 12-10 run (run-f4z2-1210b): kernel 548.0 MiB free, FSR4 with its 4K pairs 286.0, the diet pool 178.0 */
    const uint64_t K = MIB(548.0), ALL = MIB(286.0), P1 = MIB(178.0);
    uint64_t take = 0;

    /* (1) the launch of 12-10 is BOTH, the game keeps 84 */
    CHECK(f5_tier(K, K, ALL, P1, &take) == F5_TIER_BOTH && take == ALL, "12-10: BOTH");
    /* 4 MiB + 1 byte less kernel: the margin-8 rung; 12 MiB + 1 less: F4n */
    CHECK(f5_tier(K - MIB(4.0) - 1, K, ALL, P1, &take) == F5_TIER_BOTH_M8 && take == ALL - F5_M8, "BOTH (margin 8)");
    CHECK(f5_tier(K - MIB(12.0) - 1, K, ALL, P1, &take) == F5_TIER_F4N && take == ALL, "F4n when short");
    CHECK(f5_tier(K, K, ALL, 0, &take) == F5_TIER_F4N && take == ALL, "F4n: no diet pool");
    CHECK(f5_tier(K, ALL - 1, ALL, P1, &take) == F5_TIER_BOTH_M8, "the largest block one byte short");
    /* the 1440p pairs only: 168 + 178 + 80 = 426 MiB fits where the 4K pairs (544) would not */
    CHECK(f5_tier(MIB(440), MIB(200), MIB(168), P1, &take) == F5_TIER_BOTH && take == MIB(168), "1440p pairs at 440 MiB");
    /* FSR4 not picked at launch: it takes nothing, and Frame gen fits from its own pool + 80 MiB on */
    CHECK(f5_tier(K, K, 0, P1, &take) == F5_TIER_BOTH && take == 0, "no FSR4: the diet store, nothing reserved");
    CHECK(f5_tier(P1 + F5_HEADROOM, P1, 0, P1, &take) == F5_TIER_BOTH && take == 0, "no FSR4: at the edge");
    CHECK(f5_tier(P1 + F5_HEADROOM - 1, P1, 0, P1, &take) == F5_TIER_F4N && take == 0, "no FSR4: one byte short");
    for (int i = 0; i < 200000; i++)
    {
        const uint64_t sum = rnd() % MIB(700.0), big = rnd() % (sum + 1u);
        const uint64_t all = (rnd() % 4u == 0u) ? rnd() % MIB(20.0) : MIB(200.0) + rnd() % MIB(200.0);
        const uint64_t pool = (rnd() % 16u == 0u) ? 0u : MIB(100.0) + rnd() % MIB(200.0);
        uint64_t t0 = 0, t1 = 0;
        const int want = f4z2_rule(sum, big, all, pool, false, &t0);
        const int got = f5_tier(sum, big, all, pool, &t1);
        if (want != got || t0 != t1)
        {
            CHECK(false, "f5_tier differs from F4z2's rule");
            printf("  sum %llu big %llu all %llu pool %llu: F4z2 %d take %llu, f5_tier %d take %llu\n",
                   (unsigned long long)sum, (unsigned long long)big, (unsigned long long)all, (unsigned long long)pool,
                   want, (unsigned long long)t0, got, (unsigned long long)t1);
            break;
        }
        g_checks++;
        /* the ring-3 switch (off): the caller hands pool1 = 0 */
        const int want_off = f4z2_rule(sum, big, all, pool, true, &t0);
        const int got_off = f5_tier(sum, big, all, 0, &t1);
        if (want_off != got_off || t0 != t1)
        {
            CHECK(false, "pool1 0: differs from F4z2's rule with the ring-3 switch");
            break;
        }
        g_checks++;
    }

    /* (2) the pool's placing */
    {
        const f5_layout d = f5_fg_layout(true), r3 = f5_fg_layout(false);
        CHECK(d.frames == 1u && d.outs == 1u && d.pyramids == 1u, "layout: diet = P + 1 output, 1 pyramid");
        CHECK(r3.frames == 3u && r3.outs == 2u && r3.pyramids == 2u, "layout: F4i ring 3 + 2, 2 pyramids");
        const f5_fg_reqs q = console_reqs();
        uint64_t s = 0, m = 0;
        const uint64_t pd = f5_fg_pool(&q, 1u, d, 4ull << 20, &s, &m);
        CHECK(pd == MIB(178.0) && s == MIB(64.0) && m == MIB(108.125), "console table: diet pool 178.0 (store 64.0, MOTION 108.1)");
        /* every random table and granularity: the diet and ring-3 stores are F5c's to the byte */
        bool same = true;
        for (int i = 0; i < 200000 && same; i++)
        {
            f5_fg_reqs r = {};
            auto rq = [&](uint64_t max) {
                const uint64_t a = 1ull << (rnd() % 23u); /* 1 B .. 4 MiB */
                return f5_req{1u + rnd() % max, a};
            };
            r.frame = rq(MIB(40.0));
            r.out = rq(MIB(40.0));
            r.snap = rq(MIB(60.0));
            r.keys = rq(MIB(20.0));
            r.tags = rq(MIB(0.1));
            r.masks = rq(MIB(8.0));
            r.dil = rq(MIB(20.0));
            r.nlvl = 1u + (uint32_t)(rnd() % F5_FG_LEVELS_MAX);
            for (uint32_t l = 0; l < r.nlvl; l++)
                r.lvl[l] = rq(MIB(20.0));
            const uint64_t grans[3] = {1u, 1024u, 65536u};
            const uint64_t gran = grans[rnd() % 3u];
            const bool diet = rnd() % 2u != 0u;
            uint64_t s0 = 0, m0 = 0, s1 = 0, m1 = 0;
            const uint64_t want = f5c_size(r, gran, diet, &s0, &m0);
            const uint64_t got = f5_fg_pool(&r, gran, f5_fg_layout(diet), 4ull << 20, &s1, &m1);
            same = want == got && s0 == s1 && m0 == m1;
        }
        CHECK(same, "200000 random tables: diet / ring-3 pools are F5c's f4fg_size to the byte");
    }

    /* (3) copy first, flip after */
    {
        CHECK(f5p_on(true, false) && !f5p_on(false, false), "f5p_on: the switch");
        CHECK(!f5p_on(true, true) && !f5p_on(false, true), "f5p_on: the off switch wins");
        /* a job: 1..3 generated frames, the copier and the present thread up, no capture */
        bool job = true;
        for (int m = 0; m < 16; m++)
            for (uint32_t g = 0; g <= 5u; g++)
            {
                const bool on = m & 1, cp = m & 2, pt = m & 4, cap = m & 8;
                job = job && f5p_job_ok(on, cp, pt, g, cap) == (on && cp && pt && !cap && g >= 1u && g <= 3u);
            }
        CHECK(job, "f5p_job_ok: on, copier, present thread, 1..3 generated frames, no capture");

        /* f5p_take: take_buffer's candidate, given only when free and unreserved; nothing moves when refused */
        bool take = true;
        for (int i = 0; i < 200000; i++)
        {
            int64_t last[4];
            const int64_t flips = 4 + (int64_t)(rnd() % 40u);
            for (int k = 0; k < 4; k++)
                last[k] = (rnd() % 5u == 0u) ? -1000 : flips - 1 - (int64_t)(rnd() % 8u);
            const int64_t pending = (rnd() % 10u == 0u) ? -1 : (int64_t)(rnd() % 5u);
            const uint32_t rr0 = (uint32_t)(rnd() % 4u), res = (uint32_t)(rnd() % 16u);
            const int pin = (int)(rnd() % 5u) - 1;
            uint32_t rr = rr0, rr_tb = rr0;
            uint64_t sk = 0, sk_tb = 0;
            const uint32_t cand = f4v_next_buf(&rr_tb, pin, &sk_tb);
            const int b = f5p_take(&rr, pin, &sk, res, last, flips, pending);
            const bool free_now = pending >= 0 && last[cand] < flips - pending - 1;
            if (b >= 0)
                take = take && (uint32_t)b == cand && free_now && !((res >> b) & 1u) && b != pin && rr == rr_tb &&
                       sk == sk_tb;
            else
                take = take && rr == rr0 && sk == 0 && (!free_now || ((res >> cand) & 1u));
        }
        CHECK(take, "f5p_take: take_buffer's candidate when free and unreserved, never the pinned one; refused - "
                    "nothing moves");

        /* f5p_next: every state */
        bool next = true;
        for (uint32_t n = 1; n <= 4u; n++)
            for (uint32_t p = 0; p <= n; p++)
                for (uint32_t c = 0; c <= p; c++)
                    for (uint32_t f = 0; f <= c; f++)
                        for (int buf = 0; buf < 2; buf++)
                        {
                            const int a = f5p_next(n, p, f, c, buf);
                            const int want = f >= n               ? F5P_DONE
                                             : (p < n && buf)     ? F5P_POST
                                             : f < c              ? F5P_FLIP
                                             : p == f             ? F5P_WAIT_BUF
                                                                  : F5P_WAIT_COPY;
                            next = next && a == want;
                            /* never a flip of an image not copied, never a post past the job */
                            next = next && !(a == F5P_FLIP && f >= c) && !(a == F5P_POST && p >= n);
                            /* waiting for a buffer only with nothing in flight (take_buffer's wait cannot stall a flip) */
                            next = next && !(a == F5P_WAIT_BUF && p != f);
                        }
        CHECK(next, "f5p_next: post, flip once copied, take_buffer's wait only with nothing in flight");

        /* f5p_slice_us: never past 1 ms before the flip is due, at most 0.5 ms, none outside the polled wait */
        bool slice = true;
        for (uint64_t gap = 0; gap <= 20000u; gap += 250u)
            for (uint64_t left = 0; left <= 22000u; left += 37u)
                for (int m = 0; m < 4; m++)
                {
                    const bool poll = m & 1, first = m & 2;
                    const uint64_t us = f5p_slice_us(poll, first, left, gap);
                    if (!poll || first || gap == 0u || left > gap || left <= F5P_TAIL_US)
                        slice = slice && us == 0u;
                    else
                        slice = slice && us > 0u && us <= F5P_SLICE_US && left - us >= 1000u;
                }
        CHECK(slice, "f5p_slice_us: slices of 0.5 ms at most, waking 1 ms before the flip is due at the latest");

        /* f5p_copy_wait (review: the present thread's wait for the copier is bounded): late and dead each need the time
         * AND the polls; dead implies late; a normal copy (4.93 ms, at 50 us polls ~100 of them) is never late; a
         * suspend (one poll, seconds) is never late or dead */
        bool cw = true;
        for (uint64_t us = 0; us <= 3000000u; us += 997u)
            for (uint32_t polls = 0; polls <= 6000u; polls += 37u)
            {
                const int s = f5p_copy_wait(us, polls);
                const bool late = us >= F5P_LATE_US && polls >= F5P_LATE_POLLS;
                const bool dead = us >= F5P_DEAD_US && polls >= F5P_DEAD_POLLS;
                cw = cw && s == (dead ? F5P_COPY_DEAD : late ? F5P_COPY_LATE : F5P_COPY_WAIT);
                cw = cw && !(dead && !late);
            }
        CHECK(cw, "f5p_copy_wait: late at 50 ms and 200 polls, dead at 2 s and 4000 polls, both needed");
        CHECK(f5p_copy_wait(4930u, 99u) == F5P_COPY_WAIT && f5p_copy_wait(49999u, 100000u) == F5P_COPY_WAIT,
              "f5p_copy_wait: a copy's own time is never late");
        CHECK(f5p_copy_wait(60000000u, 1u) == F5P_COPY_WAIT && f5p_copy_wait(60000000u, 3999u) == F5P_COPY_LATE,
              "f5p_copy_wait: a suspend (one long poll) is neither late nor dead; dead needs 4000 polls");
        CHECK(f5p_copy_wait(F5P_DEAD_US, F5P_DEAD_POLLS) == F5P_COPY_DEAD &&
                  f5p_copy_wait(F5P_DEAD_US - 1u, 1000000u) == F5P_COPY_LATE,
              "f5p_copy_wait: dead at the edge, one microsecond short is late");

        /* the model, against the old path, from the same moment */
        double cf = 0, old = 0;
        int64_t late = 0;
        bool ok = false;
        const int64_t vb = 8342, spacing = vb - vb / 16; /* pace_gap_ticks: a vblank less 1/16 */
        p5_compare(2u, spacing, 2 * vb, 4930, 2000, &cf, &old, &late, &ok);
        CHECK(ok && late <= 1000 && cf <= old, "x2 model, 60 -> 120: safe, copied no later than done");
        p5_compare(2u, 0, 2 * vb, 4930, 1000, &cf, &old, &late, &ok);
        CHECK(ok && late <= 1000 && cf <= old, "x2 model, flip spacing off: safe, copied no later than done");

        /* random: any count, gap, copy time, poll, start, and the F4v pin - many jobs a world: always safe, every job
         * over, each image flipped after its copy, the copier idle between jobs, no guard timeout */
        bool safe = true, over = true, idle = true, order = true, no_to = true;
        for (int wi = 0; wi < 400; wi++)
        {
            p5_world w;
            w.next_vb = (int64_t)(rnd() % (uint64_t)w.vb);
            const bool pins = rnd() % 2u == 0u;
            int64_t t = 0;
            for (int j = 0; j < 150; j++)
            {
                const uint32_t n = 1u + (uint32_t)(rnd() % 4u);
                const int64_t gaps[4] = {0, spacing, 9840, 2 * vb - vb / 8};
                const int64_t gap = gaps[rnd() % 4u];
                int64_t dur[F5P_IMAGES];
                for (uint32_t k = 0; k < F5P_IMAGES; k++)
                    dur[k] = 2000 + (int64_t)(rnd() % 7001u);
                const int64_t poll = 20 + (int64_t)(rnd() % 300u);
                const bool cfj = rnd() % 4u != 0u; /* now and then a job the old way (copy first switched live) */
                const size_t base = w.reqs.size();
                const p5_out o = cfj ? p5_cf(w, t, n, dur, gap, poll, pins) : p5_old(w, t, n, dur, gap, pins);
                if (o.stuck)
                    over = false;
                for (size_t i = base; i < w.reqs.size(); i++)
                    if (w.reqs[i].end > o.end)
                        idle = false;
                for (uint32_t k = 0; k < n; k++)
                    if (o.flip[k] < o.copy_end[k] || (k > 0 && o.flip[k] < o.flip[k - 1]))
                        order = false;
                if (cfj && o.pub != o.copy_end[n - 1u])
                    order = false;
                if (w.reserved != 0u)
                    idle = false;
                t = o.end + (int64_t)(rnd() % 20000u);
            }
            w.advance(t + 20 * w.vb);
            safe = safe && !w.bad;
            no_to = no_to && w.guard_timeouts == 0u;
        }
        CHECK(safe, "random: no buffer written while on screen, queued, pinned or reserved");
        CHECK(over, "random: every copy-first job ends");
        CHECK(idle, "random: every copy of a job over by its end (the copier idle between jobs), nothing reserved");
        CHECK(order, "random: images flipped in order, each after its copy; copied published after the last copy");
        CHECK(no_to, "random: no guard timeout (a free buffer always comes)");
    }

    /* (4) the generated frames a mode carries */
    CHECK(f5_gens_for_mode(false, MODE_60PLUS) == 0u, "Frame gen not built: none");
    CHECK(f5_gens_for_mode(true, MODE_OFF) == 0u, "OFF: none");
    CHECK(f5_gens_for_mode(true, MODE_60PLUS) == 1u && f5_gens_for_mode(true, MODE_60) == 1u, "60FPS+ and 60FPS: one");

    printf("f5_pick_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
