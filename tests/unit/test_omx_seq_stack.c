#undef NDEBUG
/* OMNIMATRIX v3.0.0 Unit Tests — Play-First Live Looper (Felucca x KidFM), SELECT=Track, 18 Presets, Overdub, Step-Seq, INSPIRE, Undo & 16-Song Flash A/B */
#include "omx/engine.h"
#include "omx/ui.h"
#include "omx/storage.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    printf("=== test_omx_seq_stack (v3.0.0 Play-First Live Looper) ===\n");
    static omx_engine_t eng, eng2;
    static omx_ui_t ui;
    static float out[512];

    omx_engine_init(&eng, 44118u);
    omx_ui_init(&ui, omx_hal_display_framebuffer());
    ui.screen = OMX_SCR_LOOPER;

    /* 1. Play-First boot: keyboard is LIVE playable immediately on T3 (DX7 Rhodes) */
    assert(eng.kbd_mode == OMX_KBD_PLAY && eng.active_trk == 2u);

    /* 2. SELECT encoder picks tracks directly (T3 -> T4 -> T1 -> T2) */
    omx_ui_on_encoder(&ui, &eng, OMX_ENC_SELECT, -1);
    assert(eng.active_trk == 1u); /* T2: SUB */

    /* 3. PRESETS encoder swaps sound patch without erasing loop */
    omx_ui_on_encoder(&ui, &eng, OMX_ENC_PRESETS, 1);
    omx_engine_process(&eng, out, 256u);
    assert(eng.trk_preset[1] == 7u);

    /* 4. Tap REC auto-starts PLAY & arms Live Loop Overdub; pressing keys records directly into T2! */
    omx_ui_on_button(&ui, &eng, OMX_BTN_REC, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_REC, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.rec_arm && eng.playing);
    omx_ui_on_key(&ui, &eng, 0u, true);  omx_engine_process(&eng, out, 256u); omx_ui_on_key(&ui, &eng, 0u, false);
    omx_ui_on_key(&ui, &eng, 7u, true);  omx_engine_process(&eng, out, 256u); omx_ui_on_key(&ui, &eng, 7u, false);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_USER && eng.has_user_seed[1]);

    /* 5. 1-Tap GLO runs INSPIRE/POLISH -> Hold SEQ undoes cleanly back to pristine [USER]! */
    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_INSPIRED || eng.pending_cmd == OMX_CMD_GEN_INSPIRE);

    /* Stop transport via PLAY button, test immediate 1-Tap GLO INSPIRE + UNDO + Hold GLO Clock */
    omx_ui_on_button(&ui, &eng, OMX_BTN_PLAY, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_PLAY, false);
    omx_engine_process(&eng, out, 256u);
    assert(!eng.playing);

    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_INSPIRED);

    omx_ui_on_button(&ui, &eng, OMX_BTN_SEQ, true);
    omx_ui_service(&ui, &eng, 650u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_SEQ, false);
    omx_engine_process(&eng, out, 256u);
    assert(eng.live.trk[1].origin == OMX_ORIGIN_USER);

    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, true);
    omx_ui_service(&ui, &eng, 600u);
    omx_ui_on_button(&ui, &eng, OMX_BTN_GLO, false);
    assert(ui.screen == OMX_SCR_GLOBAL);

    /* 6. HOME toggles LOOPER <-> VISUAL STAGE; OCT+/OCT- shifts keyboard octave */
    ui.screen = OMX_SCR_LOOPER;
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_HOME, false);
    assert(ui.screen == OMX_SCR_VISUAL);
    omx_ui_on_button(&ui, &eng, OMX_BTN_OCT_PLUS, true);
    omx_ui_on_button(&ui, &eng, OMX_BTN_OCT_PLUS, false);
    assert(eng.rec_oct == 1);

    /* 7. Render every v3.0 screen & persist 16-song bank to Flash A/B */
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

    printf("  [PASS] Play-First Looper, SELECT=Track, 18 Presets, Live Overdub, INSPIRE, Undo & Flash A/B\n");
    return 0;
}
