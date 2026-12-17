/* Host test of the FloridaPerf Stats card & top-right status banner (native/m3b3/menu_draw.h). Build with
 * -fsanitize=address,undefined to verify bounds across missing, typical, and worst-case telemetry & sparklines. */
#include <stdio.h>
#include <stdlib.h>

#include "../menu_draw.h"

static uint16_t g_cv[(size_t)SO_W * SO_H * 4u];
static uint16_t g_bcv[(size_t)MS_W * MS_H * 4u];
static int g_fail = 0;
static long g_checks = 0;

static void check(bool ok, const char *what, int tag)
{
    g_checks++;
    if (!ok)
    {
        if (g_fail < 20)
            printf("FAIL: %s (case %d)\n", what, tag);
        g_fail++;
    }
}

static uint16_t px_alpha(const uint16_t *cv, int w, int x, int y)
{
    return cv[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u];
}

int main(void)
{
    /* 1. Geometry bounds on 4K tile grid (30 x 17 tiles = 3840 x 2176) */
    check(SO_TX0 == 0u && SO_TY0 == 2u, "overlay anchored under GTA VI top-left status bars at minimap left edge", 1);
    check(SO_TX0 + SO_TW <= MD_TX0, "overlay left of right-aligned menu", 1);
    check(SO_TY0 + SO_TH <= 17u, "overlay fits inside 4K display buffer height", 1);
    check(MS_BTX0 + MS_TW == MD_BUF_TPR, "banner flush top-right", 1);

    /* 2. Empty / warming-up telemetry (all sensors absent, 0/1 frametime samples) */
    {
        md_stats_view v = {};
        v.real_fps = v.total_fps = v.low1_fps = v.ft_x10 = -1;
        v.cpu_c = v.gpu_c = v.cpu_pct = v.gpu_pct = v.gpu_mhz = v.fan_pct = v.power_w = v.ups = -1;
        md_render_stats_card(g_cv, v);
        check(px_alpha(g_cv, SO_W, 350, 128) > 0, "translucent card alpha non-zero inside panel", 2);
        check(px_alpha(g_cv, SO_W, 70, 128) > 0, "minimap-aligned left edge inside panel", 2);
        check(px_alpha(g_cv, SO_W, 10, 128) == 0, "transparent outside left margin", 2);
        check(px_alpha(g_cv, SO_W, 0, 0) == 0, "transparent outside panel corner", 2);
        check(px_alpha(g_cv, SO_W, SO_W - 1, SO_H - 1) == 0, "transparent outside bottom-right margin", 2);
        v.ft_count = 1;
        v.ft_hist[0] = 250;
        md_render_stats_card(g_cv, v);
        check(px_alpha(g_cv, SO_W, 350, 223) > 0, "single-sample flat baseline rendered", 2);
    }

    /* 3. Typical 40->80 Base PS5 1080p->1440p FSR4.1 LITE + spiky frametime waveform */
    {
        md_stats_view v = {};
        v.real_fps = 40, v.total_fps = 80, v.low1_fps = 36, v.ft_x10 = 250;
        v.cpu_c = 65, v.cpu_pct = 54, v.gpu_c = 70, v.gpu_pct = 92, v.gpu_mhz = 2230;
        v.fan_pct = 45, v.power_w = 192, v.ups = UPS_FSR4, v.fg_on = true;
        v.rin_w = 1920, v.rin_h = 1080, v.rout_w = 2560, v.rout_h = 1440;
        v.ft_count = SO_FT_N;
        for (int i = 0; i < SO_FT_N; i++)
            v.ft_hist[i] = (uint16_t)(i == 40 ? 600 : (i % 6 == 0 ? 333 : 248));
        md_render_stats_card(g_cv, v);
        check(px_alpha(g_cv, SO_W, 88, 21) > 0, "header text drawn inside card", 3);
    }

    /* 4. Worst-case widths across every upscaler and clamped huge/zero frametimes */
    for (int u = -1; u < UPS_COUNT; u++)
    {
        md_stats_view v = {};
        v.real_fps = 120, v.total_fps = 120, v.low1_fps = 99, v.ft_x10 = 166;
        v.cpu_c = 95, v.cpu_pct = 100, v.gpu_c = 95, v.gpu_pct = 100, v.gpu_mhz = 2230;
        v.fan_pct = 100, v.power_w = 250, v.ups = u, v.fg_on = (u % 2) == 0;
        v.rin_w = 1920, v.rin_h = 1080, v.rout_w = 3840, v.rout_h = 2160;
        v.ft_count = SO_FT_N;
        for (int i = 0; i < SO_FT_N; i++)
            v.ft_hist[i] = (uint16_t)(i % 2 ? 0 : 1200);
        md_render_stats_card(g_cv, v);
        check(px_alpha(g_cv, SO_W, SO_W - 1, 100) == 0, "no text bleed past right canvas edge", 10 + u);
    }

    /* 5. Status banner rendering */
    md_render_banner(g_bcv, "FLORIDAPERF ON", "40 REAL  80 TOTAL");
    check(px_alpha(g_bcv, MS_W, MS_W - 30, 30) > 0, "banner text drawn on right edge", 5);

    /* 6. Verify every MF_STAT character needed by the card exists */
    static const char *const k_req = "FLORIDAPERF STATS FPS FG 1%L FT MS CPU GPU UPS SOC FAN OFF TAA FSR4.1 LITE FULL PSSR 0123456789°C→px.-";
    for (const char *p = k_req; *p;)
    {
        const uint32_t cp = md_utf8(p);
        check(md_glyph(MF_STAT, cp) != nullptr, "required MF_STAT glyph present", (int)cp);
    }

    if (g_fail)
    {
        printf("statbar_test: FAIL (%d of %ld checks)\n", g_fail, g_checks);
        return 1;
    }
    printf("statbar_test: PASS (%ld checks)\n", g_checks);
    return 0;
}
