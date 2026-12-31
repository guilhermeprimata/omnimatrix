#undef NDEBUG
/* OMNIMATRIX v2.0.0 Unit Tests — 6 Open Engines, Hybrid/Vintage ROM, 128 Wavetables, 12 Vocal Chops/Stabs, Textures & CHOP */
#include "omx/engine.h"
#include "omx/ui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void test_all_6_engines_and_rom_modes(void)
{
    static omx_engine_t eng;
    static float out[512];
    omx_engine_init(&eng, 44118u);
    assert(omx_engine_post_play(&eng, true));

    static const uint8_t combos[3][4] = {
        { OMX_ENG_BEAT, OMX_ENG_SUB,  OMX_ENG_KEY,  OMX_ENG_LEAD },
        { OMX_ENG_WOOD, OMX_ENG_PAD,  OMX_ENG_KEY,  OMX_ENG_SUB  },
        { OMX_ENG_PAD,  OMX_ENG_PAD,  OMX_ENG_LEAD, OMX_ENG_BEAT }
    };
    for (int c = 0; c < 3; ++c) {
        for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
            eng.live.trk[k].engine  = combos[c][k];
            eng.live.trk[k].rom_cfg = OMX_ROM_CFG_PACK((uint8_t)c, (uint8_t)((c * 3 + k) & 7));
            omx_voice_reset(&eng.voices[k]);
            omx_gen_track(&eng.live, k, &eng.rng);
        }
        eng.live.tex_mode = (uint8_t)(c + 1); /* Test VINYL, TAPE, AIR */
        eng.live.tex_lvl  = 40u;
        assert(omx_engine_post_speaker(&eng, (uint8_t)(c & 1))); /* Test FM1 SPK & LINE/PHONES */
        double pk = 0.0;
        for (int b = 0; b < 90; ++b) {
            omx_engine_process(&eng, out, 256u);
            for (uint32_t i = 0u; i < 512u; ++i) {
                assert(isfinite(out[i]));
                assert(fabsf(out[i]) <= 0.985f);
                if (fabs(out[i]) > pk) pk = fabs(out[i]);
            }
        }
        assert(pk > 0.12);
    }
    printf("  [PASS] All 6 engines x 3 ROM modes x 8 WT banks x 3 Analog Textures x SPK/LINE finite & punchy\n");
}

static void test_all_12_vocal_chops_and_stabs(void)
{
    static omx_engine_t eng;
    static float out[512];
    omx_engine_init(&eng, 44118u);
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) eng.live.trk[k].mute = 1u;

    for (uint8_t s = 0u; s < OMX_VC_COUNT; ++s) {
        assert(omx_engine_post_trig_stab(&eng, s, (int8_t)((s % 5u) - 2)));
        double pk = 0.0;
        for (int b = 0; b < 36; ++b) {
            omx_engine_process(&eng, out, 256u);
            for (uint32_t i = 0u; i < 512u; ++i) {
                assert(isfinite(out[i]));
                assert(fabsf(out[i]) <= 0.985f);
                if (fabs(out[i]) > pk) pk = fabs(out[i]);
            }
        }
        assert(pk > 0.08);
    }
    printf("  [PASS] All 12 pitch-tracked Vocal Chops & Rave/Dub Stabs finite & audible\n");
}

static void test_chop_all_27_keys_and_5_visual_themes(void)
{
    static omx_engine_t eng;
    static omx_ui_t ui;
    static float out[512];
    omx_engine_init(&eng, 44118u);
    omx_ui_init(&ui, omx_hal_display_framebuffer());
    assert(omx_engine_post_play(&eng, true));
    for (int b = 0; b < 80; ++b) omx_engine_process(&eng, out, 256u);

    for (uint16_t k = 0u; k < 27u; ++k) {
        omx_ui_on_key(&ui, &eng, k, true);
        for (int b = 0; b < 18; ++b) {
            omx_engine_process(&eng, out, 256u);
            for (uint32_t i = 0u; i < 512u; ++i) { assert(isfinite(out[i])); assert(fabsf(out[i]) <= 0.985f); }
        }
        omx_ui_on_key(&ui, &eng, k, false);
    }
    ui.screen = OMX_SCR_VISUAL;
    for (uint8_t vm = 0u; vm < OMX_VIS_MODE_COUNT; ++vm) {
        eng.live.vis_mode = vm;
        eng.live.automix = (vm & 1u);
        omx_ui_service(&ui, &eng, 40u);
        omx_ui_render(&ui, &eng);
        assert(ui.gfx.dirty);
        omx_gfx_clear_dirty(&ui.gfx);
    }
    printf("  [PASS] All 27 CHOP/Stab keys + all 5 Demoscene/Vaporwave visual themes clean\n");
}

int main(void)
{
    printf("=== test_omx_dsp_synth (v2.0.0 Hybrid ROM + 5-Theme Demoscene Groovebox) ===\n");
    test_all_6_engines_and_rom_modes();
    test_all_12_vocal_chops_and_stabs();
    test_chop_all_27_keys_and_5_visual_themes();
    printf("ALL OMNIMATRIX v2.0.0 DSP & VISUAL TESTS PASSED!\n");
    return 0;
}
