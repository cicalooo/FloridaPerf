/* menu_preview.cpp - run the in-game menu's console code (menu_draw.h) on a PC: one frame in the display buffers'
 * layout (3840 x 2176, 64KB_R_X tiles) through md_render + md_convert + md_copy_frame, as show() does on the console.
 * menu_preview.py builds and drives it (PNG in, PNG out, SDR and HDR).
 *   menu_preview <sel> <hdr 0|1> <values, one digit an item in IT_* order> <frame-in.raw> <frame-out.raw> [page 0-5]
 *                [output the game runs at: 0 1440p, 1 4K; default: the Output row's value]
 *                [the render the game launched with: 0 1440p, 1 1080p, -1 no Render resolution row; default 0]
 *                (the output first, then the launch render)
 * Pages: 0 main, 1 tuning, 2 game patches, 4 upscaling. The Preset row lists the five built-in presets and
 * CUSTOM past them.
 * The raw frames are linear (row-major) 3840 x 2176 texels of 4 bytes, in the display format. */
#include <chrono>
#include <stdlib.h>

#include "menu_draw.h"

#define FW 3840u
#define FH 2176u

/* pages 0-2 and 4 as menu.inc's menu_refresh builds them */
static void page_samples(const int *v, bool hdr, int render_top)
{
    md_state s = {};
    for (int id = 0; id < IT_COUNT; id++)
        s.v[id] = v[id];
    s.hdr = hdr;
    static const char *const NAMES[] = {
        "40→80 PERF", "30→60 SMOOTH", "30→60 QUALITY", "40→120 3X", "30→120 4X", "CUSTOM"};
    s.npresets = 5;
    for (int k = 0; k < 6; k++)
        s.preset_names[k] = NAMES[k];
    static const char *const HELP[] = {
        "Default for Base PS5 · 120 Hz HDR: balanced 40→80 VRR\nSets 40→80 · FSR3 · 1080P · blur OFF",
        "Locked 30→60 smoothness (each frame held 2 vblanks):\nSets 30→60 · FSR3 · 1080P · blur OFF",
        "Native 1440p picture quality at locked 30→60:\nSets 30→60 · FSR3 · 1440P · blur OFF",
        "Bonus 3x (opt-in): 40 real + 2 generated frames:\nSets 40→120 (3X) · FSR3 · 1080P · blur OFF",
        "Bonus 4x (opt-in): 30 real + 3 generated (needs FSR4):\nSets 30→120 (4X) · FSR3 · 1080P · blur OFF",
        "Your own mix. Left / right picks a preset (presets\nkeep your overlay and FOV choices untouched)."};
    const int p = v[IT_PRESET] >= 0 && v[IT_PRESET] <= 5 ? v[IT_PRESET] : 5;
    s.preset_help = HELP[p];
    s.save_help = "Saves these settings as a .txt file in /data/ps5-fg-\npresets/: it joins the Preset row. Share it with others.";
    s.render_top = render_top;
    s.render_off = !(v[IT_UPSCALER] == UPS_TAA || v[IT_UPSCALER] == UPS_FSR4 || v[IT_UPSCALER] == UPS_FSR4FULL);
    s.ups_stuck = false;
    if (v[IT_UPSCALER] == UPS_TAA || v[IT_UPSCALER] == UPS_FSR4 || v[IT_UPSCALER] == UPS_FSR4FULL)
    {
        static const char *const RENDER[3] = {"2560x1440", "1920x1080", "1280x720"};
        static char ups[128], ren[128];
        const char *r = RENDER[v[IT_RENDER] >= 0 && v[IT_RENDER] <= 2 ? v[IT_RENDER] : 1];
        snprintf(ups, sizeof(ups), "The game’s own TAA upscales from the render below.\nNow: %s → 2560x1440.", r);
        snprintf(ren, sizeof(ren), "Below the output: more fps, a softer picture.\nNow: %s → 2560x1440.", r);
        s.ups_help = ups;
        s.render_help = ren;
    }
    else if (v[IT_UPSCALER] == UPS_OFF)
    {
        s.ups_help = "The game’s upscaler as shipped, nothing changed in it.\nNow: 2560x1440, no upscaling.";
        s.render_help = "Below the output: more fps, a softer picture.\nNow: 2560x1440, no upscaling.";
    }
    static char env_help[256];
    if (const char *e = getenv("MD_UPS_HELP"))
    {
        snprintf(env_help, sizeof(env_help), "%s", e);
        for (char *c = env_help; *c; c++)
            if (*c == '|')
                *c = '\n';
        s.ups_help = env_help;
        s.ups_greyed = getenv("MD_UPS_GREYED") != nullptr;
    }
    s.f4fg_now = getenv("MD_F4FG_NOW") != nullptr;
    s.f5_x3 = s.f4fg_now && getenv("MD_F5_X3") != nullptr;
    s.f5_x4 = s.f4fg_now && getenv("MD_F5_X4") != nullptr;
    s.rcas_f4 = v[IT_UPSCALER] == UPS_FSR4 || v[IT_UPSCALER] == UPS_FSR4FULL;
    s.f4s_gen = getenv("MD_F4S_GEN") ? atoi(getenv("MD_F4S_GEN")) : 0;
    md_build_pages(s);
}

static double ms_since(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
static size_t buf_offset(uint32_t x, uint32_t y)
{
    return ((size_t)(y >> 7) * MD_BUF_TPR + (x >> 7)) * 65536u + (g_md_dx[x & 127] ^ g_md_dy[y & 127]);
}

int main(int argc, char **argv)
{
    if (argc < 6)
    {
        fprintf(stderr, "usage: %s <sel> <hdr> <values> <in.raw> <out.raw>\n", argv[0]);
        return 2;
    }
    md_init_tiling();
    md_view v = {};
    v.sel = atoi(argv[1]);
    v.hdr = atoi(argv[2]) != 0;
    v.page = argc > 6 ? atoi(argv[6]) : 0;
    if (v.page == 5)
        v.page = 4;
    int ival[IT_COUNT] = {};
    for (int i = 0; i < IT_COUNT && argv[3][i]; i++)
        ival[i] = argv[3][i] - '0';
    page_samples(ival, v.hdr, argc > 8 ? atoi(argv[8]) : 0);
    int count = 0;
    (void)md_page_items(v.page, &count);
    for (int i = 0; i < count; i++)
        v.vals[i] = ival[g_md_rowid[v.page][i]];
    v.real_fps = 40, v.gen_fps = 40;

    /* the help lines must fit between the panel's margins: every item's, every value's */
    auto check = [](const char *what, int i, const char *h) {
        while (h && *h)
        {
            const float w = md_text_w(MF_HELP, h, 0.f);
            if (w > MD_W - 2 * MD_L)
                printf("WARN: %s %d help line is %.0f px wide (room: %d): %.40s...\n", what, i, w, MD_W - 2 * MD_L, h);
            while (*h && *h != '\n')
                h++;
            if (*h)
                h++;
        }
    };
    for (int i = 0; i < IT_COUNT; i++)
        check("item", i, MD_IT[i].help);
    for (int i = 0; i < 6; i++)
        check("mode", i, MD_MODE_HELP[i]);
    for (int i = 0; i < 4; i++)
    {
        if (i < 2)
            check("generator", i, MD_GEN_HELP[i]);
        check("hud", i, MD_HUD_HELP[i]);
    }
    for (int i = 0; i < UPS_COUNT; i++)
        check("upscaler", i, MD_UPS_HELP[i]);
    check("upscaler stuck", 0, MD_UPS_STUCK_HELP);
    check("render off", 0, MD_RENDER_OFF_HELP);
#if G6_FSR4_F4
    check("sharpness fsr4", 0, MD_RCAS_F4_HELP);
    check("sharpness greyed", 0, MD_RCAS_F4_OFF_HELP);
    check("color fsr4", 0, MD_COLOR_F4_HELP);
    check("color greyed", 0, MD_COLOR_F4_OFF_HELP);
    for (int i = 0; i < F4S_MS_COUNT; i++)
        check("generator fsr3 f4", i, MD_GEN_F4_FSR3_HELP[i]);
    check("generator motion f4", 0, MD_GEN_F4_MOTION_HELP);
    check("generator off f4", 0, MD_GEN_F4_OFF_HELP);
#endif
    for (int page = 0; page < MD_PAGES; page++)
    {
        int n = 0;
        const md_item *items = md_page_items(page, &n);
        for (int i = 0; i < n; i++)
            check("row", i, items[i].help);
    }

    const size_t bytes = (size_t)FW * FH * 4u;
    uint8_t *lin = (uint8_t *)malloc(bytes);
    uint8_t *src = (uint8_t *)aligned_alloc(64, bytes), *dst = (uint8_t *)aligned_alloc(64, bytes);
    uint16_t *cv = (uint16_t *)aligned_alloc(64, (size_t)MD_W * MD_H * 8u);
    uint32_t *col = (uint32_t *)aligned_alloc(64, (size_t)MD_TILES * MD_TILE_TEXELS * 4u);
    uint8_t *alpha = (uint8_t *)aligned_alloc(64, (size_t)MD_TILES * MD_TILE_TEXELS);
    FILE *f = fopen(argv[4], "rb");
    if (!f || fread(lin, 1, bytes, f) != bytes)
    {
        fprintf(stderr, "cannot read %s\n", argv[4]);
        return 1;
    }
    fclose(f);
    for (uint32_t y = 0; y < FH; y++)
        for (uint32_t x = 0; x < FW; x++)
            memcpy(src + buf_offset(x, y), lin + ((size_t)y * FW + x) * 4u, 4);

    auto t0 = std::chrono::steady_clock::now();
    md_render(cv, v);
    const double t_render = ms_since(t0);
    t0 = std::chrono::steady_clock::now();
    md_convert(cv, col, alpha, v.hdr);
    const double t_convert = ms_since(t0);
    /* the stats overlay, with sample readings. F4z: MD_BAR=1 / MD_BAR=2 draw the OnionHEN-look bar at the top / bottom
     * centre instead of the corner overlay (THIET-KE-F4Z 7.2's sample; MD_BAR_WORST=1: the widest values) */
    const int bar = getenv("MD_BAR") ? atoi(getenv("MD_BAR")) : 0;
    uint16_t *scv = (uint16_t *)aligned_alloc(64, (size_t)MB_W * MB_H * 8u);
    uint32_t *scol = (uint32_t *)aligned_alloc(64, (size_t)MB_TW * MD_TILE_TEXELS * 4u);
    uint8_t *salpha = (uint8_t *)aligned_alloc(64, (size_t)MB_TW * MD_TILE_TEXELS);
    md_stats_view sv = {40, 120, 63, 71, 47, 2230, 38, 186};
    t0 = std::chrono::steady_clock::now();
    md_layer sly = {MS_TX0, MS_TY0, MS_TW, MS_TH, scol, salpha, v.hdr};
    if (bar)
    {
        const bool worst = getenv("MD_BAR_WORST") != nullptr;
        sv.real_fps = 35, sv.total_fps = 50, sv.cpu_c = 66, sv.cpu_pct = 26, sv.gpu_c = 48, sv.gpu_mhz = 2230;
        sv.fan_pct = 55, sv.power_w = 222;
        sv.f4 = true, sv.fg_on = true, sv.real_x100 = 3460, sv.frame_x100 = 4950;
        sv.ups = 2, sv.ul = 0, sv.rin_w = 1920, sv.rin_h = 1080, sv.rout_w = 2560, sv.rout_h = 1440;
        sv.draws = 2572, sv.dapx = 0, sv.prims = 1143000, sv.papx = 0, sv.hdr = v.hdr ? 1 : 0;
        if (worst)
        {
            sv.cpu_c = sv.gpu_c = 100, sv.cpu_pct = sv.fan_pct = 100, sv.gpu_mhz = 2230, sv.power_w = 288;
            sv.real_x100 = 11994, sv.frame_x100 = 23988, sv.draws = 12572, sv.dapx = 12, sv.ul = 2;
            sv.prims = 3999995000ll, sv.papx = 12; /* "~4000.00M": rstat_pm4.h RS_PRIMS_CAP */
            sv.rin_w = 1708, sv.rin_h = 1067, sv.rout_w = 3840, sv.rout_h = 2400;
        }
        sv.bottom = bar == 2;
        const int rows = md_render_bar(scv, sv);
        md_convert(scv, scol, salpha, v.hdr, MB_W, MB_H);
        sly = md_layer{MB_TX0, bar == 2 ? MB_TY_BOTTOM : MB_TY_TOP, MB_TW, 1u, scol, salpha, v.hdr};
        printf("stats bar: %d row(s), ", rows);
    }
    else
    {
        md_render_stats(scv, sv);
        md_convert(scv, scol, salpha, v.hdr, MS_W, MS_H);
    }
    printf("stats overlay: render + convert %.1f ms\n", ms_since(t0));
    const md_layer ly[2] = {{MD_TX0, MD_TY0, MD_TW, MD_TH, col, alpha, v.hdr}, sly};
    md_copy_frame(dst, src, bytes, nullptr, 0); /* warm-up: the buffers' first touch */
    double t_copy = 1e9, t_plain = 1e9;
    for (int rep = 0; rep < 5; rep++)
    {
        t0 = std::chrono::steady_clock::now();
        md_copy_frame(dst, src, bytes, nullptr, 0); /* without the menu: every tile copied */
        const double p = ms_since(t0);
        t0 = std::chrono::steady_clock::now();
        md_copy_frame(dst, src, bytes, ly, 2);
        const double m = ms_since(t0);
        t_plain = p < t_plain ? p : t_plain;
        t_copy = m < t_copy ? m : t_copy;
    }
    printf("render %.1f ms, convert %.1f ms, frame copy with the menu %.2f ms (plain copy %.2f ms)\n", t_render,
           t_convert, t_copy, t_plain);

    for (uint32_t y = 0; y < FH; y++)
        for (uint32_t x = 0; x < FW; x++)
            memcpy(lin + ((size_t)y * FW + x) * 4u, dst + buf_offset(x, y), 4);
    f = fopen(argv[5], "wb");
    if (!f || fwrite(lin, 1, bytes, f) != bytes)
    {
        fprintf(stderr, "cannot write %s\n", argv[5]);
        return 1;
    }
    fclose(f);
    return 0;
}
