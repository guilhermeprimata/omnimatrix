#undef NDEBUG
/* OMNIMATRIX v1.0.0 Unit Tests — 4-Track Mixer, Engine Swap, Keyb Rec, [USER] Lock, INSPIRE, Auto-Mix & Flash */
#include "omx/engine.h"
#include "omx/storage.h"
#include "omx/ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("=== test_omx_seq_stack (v1.0.0) ===\n");
    static omx_engine_t eng, eng2;
    static omx_ui_t ui;
    static float out[512];

    omx_engine_init(&eng, 44118u);
    omx_ui_init(&ui, omx_hal_display_framebuffer());
    ui.screen = OMX_SCR_MIXER;

    /* Direct 1-to-1 Mixer Volume on K1 & Mute on SAVE */
    uint8_t v0 = eng.live.trk[0].vol;
    omx_ui_on_encoder(&ui, &eng, OMX_ENC_K1, -2);
    assert(eng.live.trk[0].vol < v0);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SAVE, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SAVE, false);
    assert(eng.live.trk[0].mute == 1u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SAVE, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SAVE, false);
    assert(eng.live.trk[0].mute == 0u);

    /* Swap Track 4 engine via PRESETS knob (LEAD -> KEY -> BEAT -> WOOD) */
    eng.active_trk = 3u;
    uint8_t e0 = eng.live.trk[3].engine;
    omx_ui_on_encoder(&ui, &eng, OMX_ENC_PRESETS, 1);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[3].engine == (uint8_t)((e0 + 1u) % OMX_ENG_COUNT));

    /* Hold EDIT 0.75s -> KEYB mode -> Step-Seq record on Track 2 -> [USER] lock -> INSPIRE -> Undo! */
    /* SELECT encoder selects active track directly (T1 -> T2)! */
    eng.active_trk = 0u;
    omx_ui_on_encoder(&ui, &eng, OMX_ENC_SELECT, 1);
    assert(eng.active_trk == 1u);

    omx_ui_on_button(&ui, &eng, OMX_BTN_EDIT, true);
    omx_ui_service(&ui, &eng, 750u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_EDIT, false);
    assert(eng.kbd_mode == OMX_KBD_PLAY && ui.screen == OMX_SCR_KEYB);

    omx_ui_on_encoder(&ui, &eng, OMX_ENC_K1, 1); /* STEP mode */
    omx_ui_on_key(&ui, &eng, 0u, true); omx_engine_process(&eng, out, 256u); omx_ui_on_key(&ui, &eng, 0u, false);
    omx_ui_on_key(&ui, &eng, 7u, true); omx_engine_process(&eng, out, 256u); omx_ui_on_key(&ui, &eng, 7u, false);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_USER && eng.has_user_seed[1]);

    /* Exit KEYB -> tap REC runs INSPIRE on Track 2 -> SEQ hold undoes back to [USER]! */
    omx_ui_on_button(&ui, &eng, OMX_BTN_EDIT, true);
    omx_ui_service(&ui, &eng, 750u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_EDIT, false);
    omx_ui_on_button(&ui, &eng, OMX_BTN_REC, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_REC, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_INSPIRED);

    omx_ui_on_button(&ui, &eng, OMX_BTN_SEQ, true);
    omx_ui_service(&ui, &eng, 750u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SEQ, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_USER);

    /* HOME tap cycles pages (MIXER -> VISUAL); HOME hold jumps straight back to MIXER! */
    ui.screen = OMX_SCR_MIXER;
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, false);
    assert(ui.screen == OMX_SCR_VISUAL);
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, true);
    omx_ui_service(&ui, &eng, 700u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, false);
    assert(ui.screen == OMX_SCR_MIXER);

    /* Render every OMNIMATRIX screen & persist 16-song bank to Flash A/B */
    for (uint8_t s = 0u; s < OMX_SCR_COUNT; ++s) {
        ui.screen = (omx_screen_t)s; ui.needs_redraw = true;
        omx_ui_render(&ui, &eng);
        assert(ui.gfx.dirty);
        omx_gfx_clear_dirty(&ui.gfx);
    }
    omx_engine_save_to_slot(&eng, 2u);
    omx_storage_io_t sio = {
        .read = omx_hal_storage_read, .erase_slot = omx_hal_storage_erase_slot,
        .write = omx_hal_storage_write, .slot_count = (uint32_t)omx_hal_storage_slot_count()
    };
    assert(omx_storage_save(&sio, &eng.bank, true) == OMX_STORE_OK);
    assert(omx_storage_load(&sio, &eng2.bank, NULL));
    assert(eng2.bank.slots[2].used == 1u);

    printf("  [PASS] 4-Track Mixer, Engine Swap, KEYB Rec, [USER] Lock, INSPIRE, Undo & 16-Song Flash A/B\n");
    return 0;
}
