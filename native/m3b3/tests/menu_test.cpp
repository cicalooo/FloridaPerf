/* Host test of the FloridaPerf in-game menu (native/m3b3/menu_draw.h): page structure, 2-mode Graphics row,
 * help widths, labels, pill glyphs, md_render of every page in HDR, and the Fan row, under ASan + UBSan.
 * Built twice: default build and FSR4 build (-DG6_FSR4_F4=1).
 *   bash native/m3b3/tests/run_menu_test.sh */
#include <stdio.h>
#include <stdlib.h>

#include "../menu_draw.h"

static int g_fail = 0;
static long g_checks = 0;
#define CHECK(c, ...)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        g_checks++;                                                                                                    \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            if (g_fail < 60)                                                                                           \
            {                                                                                                          \
                printf("FAIL (line %d): ", __LINE__);                                                                  \
                printf(__VA_ARGS__);                                                                                   \
                printf("\n");                                                                                          \
            }                                                                                                          \
            g_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static const float HELP_W = (float)(MD_W - 2 * MD_L); /* 848 */
static float g_help_max = 0.f;
static char g_help_max_s[248] = "";

/* a help: exactly two lines, each within 848 px */
static void check_help(const char *h, const char *where)
{
    CHECK(h && *h, "%s: no help", where);
    if (!h)
        return;
    int nl = 0;
    for (const char *p = h; *p; p++)
        nl += *p == '\n';
    CHECK(nl == 1, "%s: %d line breaks in \"%s\"", where, nl, h);
    char line[240];
    for (const char *p = h; *p;)
    {
        const char *e = strchr(p, '\n');
        const size_t n = e ? (size_t)(e - p) : strlen(p);
        snprintf(line, sizeof(line), "%.*s", (int)n, p);
        const float w = md_text_w(MF_HELP, line, 0.f);
        CHECK(w <= HELP_W, "%s: %.1f px > 848: \"%s\"", where, w, line);
        if (w > g_help_max)
            g_help_max = w, snprintf(g_help_max_s, sizeof(g_help_max_s), "%s", line);
        p += n + (e ? 1 : 0);
    }
}

static void build_main(void)
{
    md_state s = {};
    s.render_top = 0;
    s.npresets = 1;
    s.preset_names[0] = "AUTO";
    s.preset_names[1] = "CUSTOM";
    md_build_pages(s);
}

static void test_structure(void)
{
    CHECK(MD_PAGES == 5, "MD_PAGES %d", MD_PAGES);
    build_main();
    for (int p = 0; p < MD_PAGES; p++)
        CHECK(g_md_rcount[p] <= MD_MAX_ITEMS, "page %d has %d rows", p, g_md_rcount[p]);

    /* Upscaling page: Upscaler, Render resolution, Texture detail, Graphics (PS5 MODE / PERFORMANCE), Keep, FSR4 TAA */
    const int lodbias = md_row_of(4, IT_LODBIAS), gfxm = md_row_of(4, IT_GFXMODE), ulk = md_row_of(4, IT_ULKEEP);
    CHECK(lodbias >= 0 && gfxm == lodbias + 1 && ulk == gfxm + 1, "Upscaling order: lodbias %d gfxmode %d keep %d",
          lodbias, gfxm, ulk);
    CHECK(MD_IT[IT_GFXMODE].nvals == 2 && strcmp(MD_IT[IT_GFXMODE].vals[0], "PS5 MODE") == 0 &&
              strcmp(MD_IT[IT_GFXMODE].vals[1], "PERFORMANCE") == 0,
          "Graphics mode values: PS5 MODE / PERFORMANCE");
    check_help(MD_IT[IT_GFXMODE].help, "IT_GFXMODE");
    check_help(MD_IT[IT_UPSCALE].help, "IT_UPSCALE");
    check_help(MD_IT[IT_PATCHES].help, "IT_PATCHES");
    CHECK(md_row_of(4, IT_F4TAA) == (G6_FSR4_F4 ? ulk + 1 : -1), "Upscaling: Game TAA under FSR4 at %d",
          md_row_of(4, IT_F4TAA));
    check_help(MD_IT[IT_F4TAA].help, "IT_F4TAA");
    CHECK(md_row_of(1, IT_ADAPT) >= 0 && md_row_of(1, IT_MENUFPS) >= 0, "Tuning has Adaptive & Menus FPS");
    CHECK(md_row_of(2, IT_OVERLAY) == 0, "Patches starts with Overlay");
    CHECK(g_md_rcount[0] <= MD_MAX_ITEMS, "main has %d rows", g_md_rcount[0]);
    CHECK(MD_TX0 + MD_TW == MD_BUF_TPR, "menu flush right-aligned to display buffer (%u + %u == %u)",
          MD_TX0, MD_TW, MD_BUF_TPR);
    CHECK(SO_TX0 == 0u && SO_TY0 == 2u && SO_TX0 + SO_TW <= MD_TX0,
          "stats overlay anchored under top-left HUD at minimap left edge and left of menu");
    CHECK(MD_IT[IT_OVERLAY].nvals == 2 && strcmp(MD_IT[IT_OVERLAY].vals[0], "OFF") == 0 &&
              strcmp(MD_IT[IT_OVERLAY].vals[1], "ON") == 0,
          "single FloridaPerf Stats overlay toggle (OFF / ON)");
    CHECK(strcmp(MD_UPS_NAMES[UPS_FSR4], "FSR4.1 LITE") == 0, "clean FSR4.1 LITE upscaler label");
    CHECK(strcmp(MD_UPS_NAMES[UPS_FSR4FULL], "FSR4.1 FULL") == 0, "clean FSR4.1 FULL upscaler label");
    static const char *const k_stat_ups[] = {"FSR4.1 LITE", "FSR4.1 FULL", "GAME TAA", "NATIVE", "PSSR"};
    for (int i = 0; i < 5; i++)
    {
        const char *p = k_stat_ups[i];
        while (*p)
            CHECK(md_glyph(MF_STAT, md_utf8(p)) != nullptr, "stat upscaler \"%s\" missing MF_STAT glyph", k_stat_ups[i]);
    }
    for (int id = 0; id < IT_COUNT; id++)
    {
        char caps[128];
        const char *l = md_caps(MD_IT[id].label, caps, sizeof(caps));
        CHECK(md_text_w(MF_ROW, l, 0.f) <= 520.f, "item %d label \"%s\" over 520 px", id, l);
        for (int vi = 0; vi < MD_IT[id].nvals; vi++)
        {
            const char *p = (id == IT_UPSCALER) ? MD_UPS_NAMES[vi] : MD_IT[id].vals[vi];
            CHECK(p != nullptr, "MD_IT[%d].vals[%d] non-null", id, vi);
            while (p && *p)
                CHECK(md_glyph(MF_PILL, md_utf8(p)) != nullptr, "MD_IT[%d].vals[%d] missing MF_PILL glyph", id, vi);
        }
    }
    CHECK(MD_IT[IT_MODE].nvals == 5 && strcmp(MD_IT[IT_MODE].vals[0], "40→80") == 0 &&
              strcmp(MD_IT[IT_MODE].vals[1], "30→60") == 0 &&
              strcmp(MD_IT[IT_MODE].vals[2], "40→120 3X") == 0 &&
              strcmp(MD_IT[IT_MODE].vals[3], "30→120 4X") == 0 &&
              strcmp(MD_IT[IT_MODE].vals[4], "OFF") == 0,
          "FloridaPerf Mode row values");
    CHECK(MD_IT[IT_GEN].nvals == 2 && strcmp(MD_IT[IT_GEN].vals[0], "FSR3") == 0 &&
              strcmp(MD_IT[IT_GEN].vals[1], "MOTION") == 0,
          "FloridaPerf Generator row: FSR3 / MOTION");
}

static uint16_t g_cv[(size_t)MD_W * MD_H * 4u];

static const md_item *row_item(int id)
{
    for (int p = 0; p < MD_PAGES; p++)
    {
        const int r = md_row_of(p, id);
        if (r >= 0)
            return &g_md_rows[p][r];
    }
    return nullptr;
}
static void test_floridaperf_modes(void)
{
    for (int i = 0; i < 6; i++)
    {
        char where[32];
        snprintf(where, sizeof(where), "Mode help %d", i);
        check_help(MD_MODE_HELP[i], where);
    }
    for (int i = 0; i < 2; i++)
        check_help(MD_GEN_HELP[i], "Generator help");
    for (int i = 0; i < 4; i++)
        check_help(MD_HUD_HELP[i], "HUD help");
    check_help(MD_IT[IT_ADAPT].help, "IT_ADAPT");
    check_help(MD_IT[IT_MENUFPS].help, "IT_MENUFPS");
    check_help(MD_IT[IT_GFXMODE].help, "IT_GFXMODE");
    check_help(MD_IT[IT_OVERLAY].help, "IT_OVERLAY");
    md_state s = {};
    s.render_top = 0;
    s.hdr = true;
    s.npresets = 5;
    s.preset_names[0] = "40→80 PERF";
    s.preset_names[1] = "30→60 SMOOTH";
    s.preset_names[2] = "30→60 QUALITY";
    s.preset_names[3] = "40→120 3X";
    s.preset_names[4] = "30→120 4X";
    s.preset_names[5] = "CUSTOM";
    s.f4fg_now = true;
    s.f5_x3 = true;
    s.f5_x4 = true;
    s.v[IT_MODE] = MODE_40_80;
    s.v[IT_GEN] = GEN_FSR3;
    s.v[IT_HUD] = HUD_ALWAYS;
    s.v[IT_GFXMODE] = GFX_PERF;
    md_build_pages(s);
    const md_item *m = row_item(IT_MODE);
    CHECK(m && strcmp(m->vals[MODE_40_80], "40→80") == 0 && m->help == MD_MODE_HELP[MODE_40_80], "default mode 40->80");
    CHECK(md_row_of(0, IT_PRESET) == 0 && md_row_of(0, IT_MODE) == 1 && md_row_of(0, IT_GEN) == 2, "main page order");
    for (int p = 0; p < MD_PAGES; p++)
        for (int sel = 0; sel < g_md_rcount[p]; sel++)
        {
            if (p == 3)
                continue;
            md_view v = {};
            v.page = p, v.sel = sel, v.real_fps = 40, v.gen_fps = 40, v.hdr = true;
            v.ups = UPS_FSR4, v.ups_live = true;
            for (int i = 0; i < g_md_rcount[p]; i++)
                v.vals[i] = s.v[g_md_rowid[p][i]];
            md_render(g_cv, v);
        }
    CHECK(true, "rendered FloridaPerf HDR pages");
    build_main();
}

/* F5f: the Fan row (Tuning, before Save as preset, in every Tuning state), its switches (fan_switch.h: the lowest
 * threshold there wins, none = AUTO), the clamp, and the rewrite loop's plan (every 2 s while picked, 77 once back at
 * AUTO, nothing at all without a switch, a failure logged once) */
struct fan_fs
{
    const char *on[4];
};
static int fan_fs_on(const char *name, void *ctx)
{
    const fan_fs *f = (const fan_fs *)ctx;
    for (int i = 0; i < 4 && f->on[i]; i++)
        if (strcmp(f->on[i], name) == 0)
            return 1;
    return 0;
}
static void test_fan(void)
{
    /* the row: on the Tuning page, right before Save as preset, every generator / HDR mix, page within 10 rows */
    for (int gen = 0; gen < 2; gen++)
        for (int hdr = 0; hdr < 2; hdr++)
        {
            md_state s = {};
            s.render_top = 0, s.npresets = 1, s.preset_names[0] = "AUTO", s.preset_names[1] = "CUSTOM";
            s.v[IT_GEN] = gen, s.hdr = hdr != 0;
            md_build_pages(s);
            const int f = md_row_of(1, IT_FAN), sv = md_row_of(1, IT_SAVE);
            CHECK(f >= 0 && sv == f + 1, "gen %d hdr %d: Fan at %d, Save as preset at %d", gen, hdr, f, sv);
            CHECK(g_md_rcount[1] <= MD_MAX_ITEMS, "gen %d hdr %d: Tuning has %d rows", gen, hdr, g_md_rcount[1]);
            for (int p = 0; p < MD_PAGES; p++)
                CHECK(p == 1 || md_row_of(p, IT_FAN) < 0, "Fan on page %d too", p);
            for (int sel = 0; sel < g_md_rcount[1]; sel++) /* drawn, every value of the row */
                for (int val = 0; val < FAN_NVALS; val++)
                {
                    md_view v = {};
                    v.page = 1, v.sel = sel, v.real_fps = 30, v.gen_fps = 90;
                    for (int i = 0; i < g_md_rcount[1]; i++)
                        v.vals[i] = g_md_rowid[1][i] == IT_FAN ? val : s.v[g_md_rowid[1][i]];
                    md_render(g_cv, v);
                }
        }
    build_main();
    check_help(MD_IT[IT_FAN].help, "IT_FAN");
    CHECK(MD_IT[IT_FAN].nvals == FAN_NVALS, "Fan: %d values", MD_IT[IT_FAN].nvals);
    for (int i = 0; i < FAN_NVALS; i++)
        CHECK(MD_IT[IT_FAN].vals[i] && strcmp(MD_IT[IT_FAN].vals[i], k_fan_names[i]) == 0, "Fan value %d", i);
    {
        char caps[64];
        CHECK(md_text_w(MF_ROW, md_caps(MD_IT[IT_FAN].label, caps, sizeof(caps)), 0.f) <= 520.f, "Fan label width");
    }
    /* values <-> thresholds and switches */
    CHECK(fan_celsius(0) == -1 && fan_celsius(-1) == -1 && fan_celsius(FAN_NVALS) == -1, "AUTO / out of range: none");
    static const int WANT_C[FAN_NVALS] = {-1, 70, 65, 60, 55, 50};
    char b[16];
    for (int i = 1; i < FAN_NVALS; i++)
    {
        CHECK(fan_celsius(i) == WANT_C[i], "value %d: %d C", i, fan_celsius(i));
        CHECK(fan_celsius(i) > FAN_CLAMP_MIN_C && fan_celsius(i) < FAN_AUTO_C, "value %d inside the clamp, below 77", i);
        char want[16];
        snprintf(want, sizeof(want), "fan-%d", WANT_C[i]);
        CHECK(strcmp(fan_switch(b, sizeof(b), i), want) == 0, "switch %d: %s", i, b);
        CHECK(i == 1 || fan_celsius(i) < fan_celsius(i - 1), "the louder value later (%d)", i);
    }
    CHECK(fan_switch(b, sizeof(b), 0)[0] == 0, "AUTO has no switch");
    CHECK(fan_clamp(-5) == 0 && fan_clamp(150) == 100 && fan_clamp(77) == 77 && fan_clamp(0) == 0 && fan_clamp(100) == 100,
          "OnionHEN's clamp 0..100");
    {
        fan_fs none = {{nullptr}}, one = {{"fan-60", nullptr}}, two = {{"fan-70", "fan-50", nullptr}},
               odd = {{"fan-62", "fan", "fan-77", nullptr}}, other = {{"antilag", "stats", nullptr}};
        CHECK(fan_from_switches(fan_fs_on, &none) == 0, "no switch: AUTO");
        CHECK(fan_from_switches(fan_fs_on, &one) == 3, "fan-60: 60 C");
        CHECK(fan_from_switches(fan_fs_on, &two) == 5, "fan-70 and fan-50: the lower (50 C) wins");
        CHECK(fan_from_switches(fan_fs_on, &odd) == 0, "switches the row does not offer: AUTO");
        CHECK(fan_from_switches(fan_fs_on, &other) == 0, "other switches: AUTO");
        for (int i = 0; i < FAN_NVALS; i++) /* what the menu writes reads back as the same value */
        {
            fan_fs w = {{nullptr}};
            char sw[16];
            if (i)
                w.on[0] = fan_switch(sw, sizeof(sw), i);
            CHECK(fan_from_switches(fan_fs_on, &w) == i, "round trip %d", i);
        }
    }
    /* the rewrite loop */
    {
        fan_hold h;
        fan_hold_init(&h);
        int c = 0, ev = 0, writes = 0;
        for (double t = 0.0; t < 20.0; t += 1.0) /* no switch, ever: nothing written (behaviour before F5f) */
            writes += fan_plan(&h, -1, t, &c, &ev);
        CHECK(writes == 0 && h.held == -1, "no switch: never a write (%d)", writes);
        fan_hold_init(&h);
        CHECK(fan_plan(&h, 60, 100.0, &c, &ev) == 1 && c == 60 && ev == FAN_EV_START, "picked: written at once, start");
        CHECK(fan_plan(&h, 60, 101.0, &c, &ev) == 0, "not again within 2 s");
        CHECK(fan_plan(&h, 60, 102.0, &c, &ev) == 1 && c == 60 && ev == FAN_EV_NONE, "rewritten after 2 s, quietly");
        CHECK(fan_result(&h, 0) == 1 && fan_result(&h, 0) == 0, "a failure said once");
        CHECK(fan_result(&h, 1) == 0 && fan_result(&h, 0) == 1, "again after a write that worked");
        CHECK(fan_plan(&h, 50, 104.0, &c, &ev) == 1 && c == 50 && ev == FAN_EV_CHANGE && h.fail_said == 0,
              "another threshold: change, failures said anew");
        CHECK(fan_plan(&h, -1, 105.0, &c, &ev) == 0, "AUTO within 2 s: waits for the step");
        CHECK(fan_plan(&h, -1, 106.0, &c, &ev) == 1 && c == FAN_AUTO_C && ev == FAN_EV_RESTORE && h.held == -1,
              "back to AUTO: 77 C once");
        writes = 0;
        for (double t = 108.0; t < 130.0; t += 1.0)
            writes += fan_plan(&h, -1, t, &c, &ev);
        CHECK(writes == 0, "then nothing (%d writes)", writes);
        CHECK(fan_plan(&h, 150, 130.0, &c, &ev) == 1 && c == 100, "a threshold past the range is clamped");
    }
}

int main(void)
{
    test_floridaperf_modes();
    test_fan();
    test_structure();
    printf("widest help line: %.1f px of 848 (\"%s\")\n", g_help_max, g_help_max_s);
    printf("menu_test: %s (%ld checks, %d failed)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
