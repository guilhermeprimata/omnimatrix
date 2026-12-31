#undef NDEBUG
/* OMNIMATRIX v1.0.0 Unit Tests — 10-Minute 4-Track Simultaneous Stress + Auto-Mix + CHOP + UI Benchmark */
#include "omx/engine.h"
#include "omx/ui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <time.h>

int main(void)
{
    printf("=== test_omx_perf_audio (v1.0.0 4-Track Groovebox Stress) ===\n");
    static omx_engine_t eng;
    static omx_ui_t ui;
    static float out[OMX_MAX_BLOCK * 2u];

    omx_engine_init(&eng, 44118u);
    omx_ui_init(&ui, omx_hal_display_framebuffer());
    eng.live.automix = 1u;
    assert(omx_engine_post_play(&eng, true));

    const uint32_t total_blocks = 103400u; /* 10 minutes @ 44.118 kHz */
    float max_peak = 0.0f;
    double sq_sum = 0.0;
    clock_t t0 = clock();

    for (uint32_t b = 0u; b < total_blocks; ++b) {
        if ((b % 900u) == 0u && b > 0u) {
            omx_gen_song_full(&eng.live, true, &eng.rng);
            omx_chop_set_keys(&eng.chop, ((b & 1024u) ? (1u << 4) : 0u), ((b & 1024u) ? 2u : 255u), 255u);
        }
        if ((b % 500u) == 0u) {
            ui.screen = (omx_screen_t)(1u + ((b / 500u) % (OMX_SCR_COUNT - 1u)));
            ui.needs_redraw = true;
            omx_ui_render(&ui, &eng);
        }
        omx_engine_process(&eng, out, OMX_MAX_BLOCK);
        for (uint32_t i = 0u; i < OMX_MAX_BLOCK * 2u; ++i) {
            float s = out[i];
            assert(isfinite(s));
            float a = fabsf(s);
            if (a > max_peak) max_peak = a;
            sq_sum += (double)s * (double)s;
        }
    }
    clock_t t1 = clock();
    double elapsed_ms = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;
    double rms_db = 20.0 * log10(sqrt(sq_sum / ((double)total_blocks * (double)OMX_MAX_BLOCK * 2.0)) + 1e-12);
    printf("  10-min 4-Track Stress: %.1f ms (%.2f us/blk), peak=%.4f, rms=%.2f dBFS\n",
           elapsed_ms, (elapsed_ms * 1000.0) / (double)total_blocks, max_peak, rms_db);
    fflush(stdout);
    assert(max_peak <= 0.985f);
    assert(rms_db >= -14.0 && rms_db <= -5.0);
    printf("  [PASS] 10-min 4-track stress test 0 NaNs & speaker-safe ceiling!\n");
    return 0;
}
