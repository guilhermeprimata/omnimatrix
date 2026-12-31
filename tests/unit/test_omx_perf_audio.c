#undef NDEBUG
/* OMNIMATRIX v2.0.0 Unit Tests — 10-Minute Full-Load Stress:
 * 4 Tracks + Hybrid/Vintage ROM + 128 Wavetables + 12 Vocal Stabs + Analog Textures + CHOP + All 5 Visual Themes! */
#include "omx/engine.h"
#include "omx/ui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <time.h>

int main(void)
{
    printf("=== test_omx_perf_audio (v2.0.0 Full ROM + 5-Theme Demoscene Stress) ===\n");
    static omx_engine_t eng;
    static omx_ui_t ui;
    static float out[OMX_MAX_BLOCK * 2u];

    omx_engine_init(&eng, 44118u);
    omx_ui_init(&ui, omx_hal_display_framebuffer());
    omx_gen_song_full(&eng.live, false, &eng.rng);
    eng.live.metro_mode = 2u;
    eng.live.tex_mode = 1u;
    eng.live.tex_lvl  = 28u;
    ui.screen = OMX_SCR_VISUAL;
    assert(omx_engine_post_play(&eng, true));

    const uint32_t total_blocks = 103400u; /* 10 minutes @ 44.118 kHz */
    float max_peak = 0.0f;
    uint32_t clips = 0u;
    double sq_sum = 0.0;
    clock_t t0 = clock();

    for (uint32_t b = 0u; b < total_blocks; ++b) {
        if ((b % 900u) == 0u && b > 0u) {
            omx_gen_song_full(&eng.live, true, &eng.rng);
            assert(omx_engine_post_speaker(&eng, (uint8_t)((b / 900u) & 1u)));
            assert(omx_engine_post_trig_stab(&eng, (uint8_t)((b / 900u) % OMX_VC_COUNT), 0));
            omx_chop_set_keys(&eng.chop, ((b & 1024u) ? (1u << 4) : 0u), ((b & 1024u) ? 2u : 255u), 255u);
        }
        /* Render ALL 5 Demoscene/Vaporwave visual themes & all UI screens continuously at ~25 FPS cadence! */
        if ((b % 7u) == 0u) {
            if ((b % 280u) == 0u) {
                uint32_t slot = (b / 280u) % 9u;
                if (slot < 5u) {
                    ui.screen = OMX_SCR_VISUAL;
                    eng.live.vis_mode = (uint8_t)(1u + slot);
                } else {
                    ui.screen = (omx_screen_t)(OMX_SCR_LOOPER + (slot - 5u));
                }
            }
            omx_ui_service(&ui, &eng, 40u);
            omx_ui_render(&ui, &eng);
            omx_gfx_clear_dirty(&ui.gfx);
        }
        omx_engine_process(&eng, out, OMX_MAX_BLOCK);
        for (uint32_t i = 0u; i < OMX_MAX_BLOCK * 2u; ++i) {
            float s = out[i];
            assert(isfinite(s));
            float a = fabsf(s);
            if (a > max_peak) max_peak = a;
            if (a >= 0.995f) clips++;
            sq_sum += (double)s * (double)s;
        }
    }
    clock_t t1 = clock();
    double elapsed_ms = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;
    double rms_db = 20.0 * log10(sqrt(sq_sum / ((double)total_blocks * (double)OMX_MAX_BLOCK * 2.0)) + 1e-12);
    printf("  10-min Full ROM + 5-Theme Visual Stress: %.1f ms (%.2f us/blk), clips=%u, peak=%.4f, rms=%.2f dBFS\n",
           elapsed_ms, (elapsed_ms * 1000.0) / (double)total_blocks, (unsigned)clips, max_peak, rms_db);
    fflush(stdout);
    assert(clips == 0u);
    assert(max_peak <= 0.985f);
    assert(rms_db >= -14.0 && rms_db <= -5.0);
    printf("  [PASS] 10-min full-load audio + 5-theme visual stress: 0.000%% clipping & 0 NaNs!\n");
    return 0;
}
