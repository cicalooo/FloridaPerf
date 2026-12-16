/* cave.inc (included by ps5fg.c after patches.inc) - where frame generation's code goes in the game's text padding at
 * this launch (v0.6, 2026-12-01; the rules are cave_layout.h's). Three pieces: m2inj's reghook blob (usually 0x8f6a000),
 * m3b3c's threadblob (usually 0x8f6b000) and the two world-wait counting stubs (usually 0x8f6af80). Decided once a
 * game process, when m2inj is about to hook it - after the built-in and the players' XML patches are written - so our
 * code goes around everything already there. Before v0.6 any byte in 0x8f6a000..0x8f6c000 made frame generation
 * refuse ("code cave NOT EMPTY"): game packages with VI-Patch fixes baked in (Blossy's 13.60 Pro: the Weather fix at
 * 0x8f6a400) could not use it at all. */
#include "cave_layout.h"

unsigned one_reghook_len(void);    /* part_m2inj.c */
unsigned one_threadblob_len(void); /* part_m3b3c.c */
#define CL_STUBS_LEN (VA_STUB_PSSR - VA_STUB + STUB_LEN) /* both stubs, one after the other */

static int g_cl_pid = -1, g_cl_ok = 0;
static uint8_t g_cl_pad = 0; /* the padding byte of this game process (cl_pad_byte) */
static struct cl_piece g_cl[3];
/* the Graphics settings tab's code (gfxtab.inc, V0.10 TEST 5V): a fourth piece, wanted only with its switch. It is
 * placed after ours and around them, so where ours go never depends on it; no room for it = no tab (g_gt_va 0). Its
 * usual place is clear of our pieces' usual places, of the built-in patches' code and of every VI-Patch piece.
 * GT_LEN / GT_PREF: gfxtab_build.h (the tab's copy and the text lookup's instructions, one piece). */
#include "gfxtab_build.h"
static uint32_t g_gt_va;
/* F4z: the graphics settings probe's code (gfxprobe.inc, 36 bytes): a fifth piece, placed after the tab's, around
 * all the others; no room = no probe (g_gpb_va 0) */
#include "gfxprobe_build.h"
static uint32_t g_gpb_va;
/* F4z2: the Series S settings piece (seriess.inc): a sixth, placed after the probe's, around all the others - the tab's
 * and the probe's places count only when their switches are on at this launch (on the owner's base PS5 the room left
 * beside them is 190 bytes for 181, F4z2 critique 2 M3); with no room clear of every line of the PS Patch System's
 * file, tried again clear of only the ones it writes at this launch; no room = no Series S settings (g_ss_va 0) */
#include "seriess_build.h"
static uint32_t g_ss_va;
/* F4z3: the Series X key's net (seriess.inc, 51 bytes, ssk_build.h): placed after the Series S piece, around all the
 * others, only when /data/ps5-fg-test-preset-key-x is wanted at this launch; no room = no key swap (g_ssk_va 0) */
#include "ssk_build.h"
static uint32_t g_ssk_va;

/* 1 = every piece has a place in this game process (computed once a pid); 0 = no room, or the code is not readable
 * yet (then not remembered: asked again at the next try) */
static int one_cave_compute(pid_t pid, uintptr_t base) {
    if (g_cl_pid == (int)pid)
        return g_cl_ok;
    static uint8_t area[CL_HI - CL_LO];
    if (rd(pid, base + CL_LO, area, sizeof(area)) != 0)
        return 0;
    g_cl_pid = (int)pid;
    static struct cl_range extra[CL_MAX_EXTRA];
    const char *who[CL_NKNOWN];
    const uint8_t pad = cl_pad_byte(area);
    g_cl_pad = pad;
    const int nk = cl_known_present(area, pad, extra, (int)CL_NKNOWN, who);
    int ne = nk;
    {
        static uint32_t va[CL_MAX_EXTRA], len[CL_MAX_EXTRA];
        const int nx = up_written_ranges(va, len, CL_MAX_EXTRA - ne, CL_LO, CL_HI);
        for (int i = 0; i < nx; i++)
            extra[ne].va = va[i], extra[ne].len = len[i], ne++;
    }
    /* test switch /data/ps5-fg-test-cavemove: the launch hook's usual place counts as taken, so it moves as it does
     * around a baked-in mod - the moved hook can be tried on a console without one */
    {
        struct stat st;
        if (stat("/data/ps5-fg-test-cavemove", &st) == 0 && ne < CL_MAX_EXTRA) {
            extra[ne].va = 0x8f6a000u, extra[ne].len = 0x40u, ne++;
            out("code area: TEST /data/ps5-fg-test-cavemove - the launch hook's usual place counts as taken\n");
        }
    }
    g_cl[0] = (struct cl_piece){"the launch hook (m2inj)", 0x8f6a000u, one_reghook_len(), 0};
    g_cl[1] = (struct cl_piece){"the module loader (m3b3c)", 0x8f6b000u, one_threadblob_len(), 0};
    g_cl[2] = (struct cl_piece){"the world-wait counters", VA_STUB, CL_STUBS_LEN, 0};
    /* what already uses the padding: the used runs as fwprobe reports them, named when they are a known VI-Patch piece */
    uint32_t used = 0;
    for (uint32_t i = 0; i < sizeof(area); i++)
        used += area[i] != pad;
    if (used) {
        out("code area: %u bytes of the game's code padding are already in use (other patches)\n", used);
        for (int k = 0; k < nk; k++)
            out("  %#x..%#x = %s\n", extra[k].va, extra[k].va + extra[k].len, who[k]);
    }
    int bad = cl_place(area, pad, extra, ne, g_cl, 3);
    if (bad >= 0) {
        out("code area: NO ROOM for frame generation's %s (%u bytes) between the other patches in the game's code "
            "padding.\n",
            g_cl[bad].name, g_cl[bad].len);
        g_cl_ok = 0;
        return 0;
    }
    for (int k = 0; k < 3; k++)
        if (g_cl[k].va != g_cl[k].pref || used)
            out("code area: %s at %#x..%#x%s\n", g_cl[k].name, g_cl[k].va, g_cl[k].va + g_cl[k].len,
                g_cl[k].va == g_cl[k].pref ? " (its usual place)" : " (moved: its usual place is taken)");
    g_cl_ok = 1;
    g_gt_va = 0;
    {
        struct cl_piece gt = {"the Graphics settings tab", GT_PREF, GT_LEN, 0};
        if (ne + 3 <= CL_MAX_EXTRA && cl_place_one_more(area, pad, extra, ne, g_cl, 3, &gt))
            g_gt_va = gt.va;
    }
    g_gpb_va = 0;
    {
        const struct cl_piece placed[4] = {g_cl[0], g_cl[1], g_cl[2], {"the Graphics settings tab", g_gt_va, GT_LEN, g_gt_va}};
        const int npl = g_gt_va ? 4 : 3;
        struct cl_piece gp = {"the graphics settings probe", GPB_PREF, GPB_LEN, 0};
        if (ne + npl <= CL_MAX_EXTRA && cl_place_one_more(area, pad, extra, ne, placed, npl, &gp))
            g_gpb_va = gp.va;
    }
    g_ss_va = 0;
    {
        struct cl_piece placed[5] = {g_cl[0], g_cl[1], g_cl[2]};
        int npl = 3;
        if (g_gt_va && gt_wanted())
            placed[npl++] = (struct cl_piece){"the Graphics settings tab", g_gt_va, GT_LEN, g_gt_va};
        if (g_gpb_va && gpb_wanted())
            placed[npl++] = (struct cl_piece){"the graphics settings probe", g_gpb_va, GPB_LEN, g_gpb_va};
        struct cl_piece sp = {"the Series S settings", SS_PREF, SS_LEN, 0};
        if (ne + npl <= CL_MAX_EXTRA && cl_place_one_more(area, pad, extra, ne, placed, npl, &sp))
            g_ss_va = sp.va;
    }
    g_ssk_va = 0;
    {
        int64_t mib = 0;
        if (g_ss_va && ss_keyx_wanted(gp_model(&mib))) {
            struct cl_piece placed[6] = {g_cl[0], g_cl[1], g_cl[2]};
            int npl = 3;
            if (g_gt_va && gt_wanted())
                placed[npl++] = (struct cl_piece){"the Graphics settings tab", g_gt_va, GT_LEN, g_gt_va};
            if (g_gpb_va && gpb_wanted())
                placed[npl++] = (struct cl_piece){"the graphics settings probe", g_gpb_va, GPB_LEN, g_gpb_va};
            placed[npl++] = (struct cl_piece){"the Series S settings", g_ss_va, SS_LEN, g_ss_va};
            struct cl_piece kp = {"the Series X key's net", SSK_PREF, SSK_LEN, 0};
            if (ne + npl <= CL_MAX_EXTRA && cl_place_one_more(area, pad, extra, ne, placed, npl, &kp))
                g_ssk_va = kp.va;
        }
    }
    return 1;
}

/* part_m2inj.c / part_m3b3c.c (M2INJ_CAVE / M3B3C_CAVE): the runtime address, 0 = no room */
uintptr_t one_cave_reghook(int pid, uintptr_t base);
uintptr_t one_cave_reghook(int pid, uintptr_t base) {
    return one_cave_compute((pid_t)pid, base) ? base + g_cl[0].va : 0;
}
uintptr_t one_cave_thread(int pid, uintptr_t base);
uintptr_t one_cave_thread(int pid, uintptr_t base) {
    if (!one_cave_compute((pid_t)pid, base))
        return 0;
    /* written only now, at the world: make sure nothing landed there since the launch hook (still padding) */
    static uint8_t now[0x1000];
    const uint32_t n = g_cl[1].len < sizeof(now) ? g_cl[1].len : (uint32_t)sizeof(now);
    if (rd((pid_t)pid, base + g_cl[1].va, now, n) != 0)
        return 0;
    for (uint32_t i = 0; i < n; i++)
        if (now[i] != g_cl_pad) {
            out("code area: the module loader's place %#x is no longer empty (written since the launch hook)\n",
                g_cl[1].va);
            return 0;
        }
    return base + g_cl[1].va;
}
/* the world-wait counters (ps5fg.c wait_for_world): the first stub; the second follows at VA_STUB_PSSR - VA_STUB */
static uintptr_t one_cave_stubs(pid_t pid, uintptr_t base) {
    return one_cave_compute(pid, base) ? base + g_cl[2].va : 0;
}
