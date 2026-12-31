#undef NDEBUG
/* OMNIMATRIX v1.0.0 Unit Tests — All 6 Open Engines Simultaneously, Engine Stacking & 27-Key CHOP */
#include "omx/engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void test_all_6_engines_and_stacking(void)
{
    static omx_engine_t eng;
    static float out[512];
    omx_engine_init(&eng, 44118u);
    assert(omx_engine_post_play(&eng, true));

    /* Test default band (BEAT+SUB+KEY+LEAD) + stacking 4x PAD + WOOD+BEAT+PAD+SUB! */
    static const uint8_t combos[3][4] = {
        { OMX_ENG_BEAT, OMX_ENG_SUB,  OMX_ENG_KEY,  OMX_ENG_LEAD },
        { OMX_ENG_WOOD, OMX_ENG_PAD,  OMX_ENG_KEY,  OMX_ENG_SUB  },
        { OMX_ENG_PAD,  OMX_ENG_PAD,  OMX_ENG_LEAD, OMX_ENG_BEAT }
    };
    for (int c = 0; c < 3; ++c) {
        for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
            eng.live.trk[k].engine = combos[c][k];
            omx_voice_reset(&eng.voices[k]);
            omx_gen_track(&eng.live, k, &eng.rng);
        }
        double pk = 0.0;
        for (int b = 0; b < 90; ++b) {
            omx_engine_process(&eng, out, 256u);
            for (uint32_t i = 0u; i < 512u; ++i) {
                assert(isfinite(out[i]));
                assert(fabsf(out[i]) <= 0.985f);
                if (fabs(out[i]) > pk) pk = fabs(out[i]);
            }
        }
        assert(pk > 0.10);
    }
    printf("  [PASS] All 6 open engines & duplicate stacking finite and punchy\n");
}

static void test_chop_all_27_keys(void)
{
    static omx_engine_t eng;
    static float out[512];
    omx_engine_init(&eng, 44118u);
    assert(omx_engine_post_play(&eng, true));
    for (int b = 0; b < 120; ++b) omx_engine_process(&eng, out, 256u);

    for (uint16_t k = 0u; k < 27u; ++k) {
        int8_t wi = omx_key_to_white_idx(k), bi = omx_key_to_black_idx(k);
        assert(wi >= 0 || bi >= 0);
        omx_chop_set_keys(&eng.chop, (1u << k), (wi >= 0) ? (uint8_t)wi : 255u, (bi >= 0) ? (uint8_t)bi : 255u);
        for (int b = 0; b < 25; ++b) {
            omx_engine_process(&eng, out, 256u);
            for (uint32_t i = 0u; i < 512u; ++i) { assert(isfinite(out[i])); assert(fabsf(out[i]) <= 0.985f); }
        }
    }
    printf("  [PASS] All 27 Master CHOP keys finite & peak <= 0.985\n");
}

int main(void)
{
    printf("=== test_omx_dsp_synth (v1.0.0 4-Track Open-Engine Groovebox) ===\n");
    test_all_6_engines_and_stacking();
    test_chop_all_27_keys();
    printf("ALL OMNIMATRIX DSP TESTS PASSED!\n");
    return 0;
}
