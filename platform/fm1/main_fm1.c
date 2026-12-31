/* OMNIMATRIX v2.0.0 FM-1 Main Entry Point (FM-1_756) */
#include "omx_hal.h"
#include "omx/engine.h"
#include "omx/ui.h"
#include "omx/storage.h"

extern void omx_fm1_bsp_boot_init(void);
extern void omx_fm1_start_irqs(void);
extern void omx_fm1_show_audio_err(void);
extern void omx_fm1_housekeeping(void);
extern void omx_fm1_wait_tick(void);
extern bool omx_fm1_midi_consume_panic(void);

static omx_engine_t g_engine;
static omx_ui_t     g_ui;

static void fm1_audio_cb(float *out_lr, uint32_t frames, void *user)
{
    omx_engine_process((omx_engine_t *)user, out_lr, frames);
}

static void update_leds(const omx_ui_t *ui, const omx_engine_t *eng)
{
    for (uint16_t b = 0u; b < OMX_BTN_COUNT; ++b) {
        omx_hal_led_set_level(b, omx_ui_btn_led(ui, eng, b));
    }
    for (uint16_t k = 0u; k < 27u; ++k) {
        omx_hal_led_set_level((uint16_t)(14u + k), omx_ui_key_led(ui, eng, k));
    }
}

int main(void)
{
    omx_fm1_bsp_boot_init();

    uint32_t sr = omx_hal_audio_sample_rate();
    omx_engine_init(&g_engine, sr);

    omx_storage_io_t sio = {
        .read       = omx_hal_storage_read,
        .erase_slot = omx_hal_storage_erase_slot,
        .write      = omx_hal_storage_write,
        .slot_count = (uint32_t)omx_hal_storage_slot_count()
    };
    if (omx_storage_load(&sio, &g_engine.bank, NULL)) {
        g_engine.flash_ok = true;
        omx_engine_load_from_slot(&g_engine, g_engine.bank.active_slot);
    }

    omx_ui_init(&g_ui, omx_hal_display_framebuffer());
    omx_ui_render(&g_ui, &g_engine);
    if (g_ui.gfx.dirty) {
        omx_hal_display_flush_rect(g_ui.gfx.dx0, g_ui.gfx.dy0,
                                   (uint16_t)(g_ui.gfx.dx1 - g_ui.gfx.dx0),
                                   (uint16_t)(g_ui.gfx.dy1 - g_ui.gfx.dy0));
        omx_gfx_clear_dirty(&g_ui.gfx);
    }

    /* Audio init MUST run with global IRQs disabled and BEFORE fm1_guard_lock_top() */
    bool audio_ok = omx_hal_audio_start(fm1_audio_cb, sr, 256u, &g_engine);
    omx_fm1_start_irqs();
    if (!audio_ok) {
        omx_fm1_show_audio_err();
        g_ui.needs_redraw = true;
    }

    uint32_t last_us = omx_hal_time_us();
    uint32_t last_led_us = last_us;
    uint32_t last_draw_us = last_us;

    for (;;) {
        omx_fm1_housekeeping();

        if (omx_fm1_midi_consume_panic()) {
            (void)omx_engine_post_panic(&g_engine);
        }
        {
            uint8_t mbuf[32];
            size_t nu = omx_hal_midi_recv(OMX_MIDI_USB, mbuf, sizeof(mbuf));
            for (size_t i = 0u; i < nu; ++i) (void)omx_engine_post_midi_byte(&g_engine, mbuf[i]);
            size_t nt = omx_hal_midi_recv(OMX_MIDI_TRS, mbuf, sizeof(mbuf));
            for (size_t i = 0u; i < nt; ++i) (void)omx_engine_post_midi_byte(&g_engine, mbuf[i]);
            size_t tx = omx_engine_pop_midi_tx(&g_engine, mbuf, sizeof(mbuf));
            for (size_t i = 0u; i < tx; ++i) (void)omx_hal_midi_send(OMX_MIDI_USB, &mbuf[i], 1u);
        }

        uint32_t now_us = omx_hal_time_us();
        uint32_t dt_ms = (now_us - last_us) / 1000u;
        if (dt_ms >= 20u) {
            last_us = now_us;
            if (dt_ms > 100u) dt_ms = 100u; /* Clamp dt after Flash/LCD work to prevent false holds */
            omx_ui_service(&g_ui, &g_engine, dt_ms);
        }

        omx_input_event_t evt;
        for (unsigned budget = 0u; budget < 24u && omx_hal_input_poll(&evt); ++budget) {
            if (evt.type == OMX_EVT_KEY_DOWN)       omx_ui_on_key(&g_ui, &g_engine, evt.code, true);
            else if (evt.type == OMX_EVT_KEY_UP)    omx_ui_on_key(&g_ui, &g_engine, evt.code, false);
            else if (evt.type == OMX_EVT_BTN_DOWN)  omx_ui_on_button(&g_ui, &g_engine, evt.code, true);
            else if (evt.type == OMX_EVT_BTN_UP)    omx_ui_on_button(&g_ui, &g_engine, evt.code, false);
            else if (evt.type == OMX_EVT_ENC_DELTA) omx_ui_on_encoder(&g_ui, &g_engine, evt.code, evt.value);
        }

        if (g_ui.flash_save_req) {
            g_ui.flash_save_req = false;
            omx_storage_result_t res = omx_storage_save(&sio, &g_engine.bank, true);
            if (res == OMX_STORE_OK) {
                g_engine.flash_ok = true;
                g_engine.flash_saves++;
                omx_ui_toast(&g_ui, "FLASH A/B SAVED!");
            } else {
                omx_ui_toast(&g_ui, "FLASH SAVE ERR");
            }
            g_ui.needs_redraw = true;
        }

        if (now_us - last_led_us >= 50000u) {
            last_led_us = now_us;
            update_leds(&g_ui, &g_engine);
        }

        /* Adaptive Blocking-SPI LCD Cadence: keeps buttons/audio 100% fluid & zero-freeze on FM-1! */
        uint8_t cpu = omx_hal_cpu_load_pct();
        uint32_t draw_period = (g_ui.screen == OMX_SCR_VISUAL) ? 90000u : 80000u;
        if (cpu > 68u)      draw_period = 220000u;
        else if (cpu > 50u) draw_period = 130000u;
        if (now_us - last_draw_us < draw_period) {
            omx_fm1_wait_tick();
            continue;
        }
        last_draw_us = now_us;
        omx_ui_render(&g_ui, &g_engine);
        if (g_ui.gfx.dirty) {
            omx_hal_display_flush_rect(g_ui.gfx.dx0, g_ui.gfx.dy0,
                                       (uint16_t)(g_ui.gfx.dx1 - g_ui.gfx.dx0),
                                       (uint16_t)(g_ui.gfx.dy1 - g_ui.gfx.dy0));
            omx_gfx_clear_dirty(&g_ui.gfx);
            /* Drain any input/housekeeping immediately after blocking SPI transfer */
            omx_fm1_housekeeping();
            for (unsigned budget = 0u; budget < 16u && omx_hal_input_poll(&evt); ++budget) {
                if (evt.type == OMX_EVT_KEY_DOWN)       omx_ui_on_key(&g_ui, &g_engine, evt.code, true);
                else if (evt.type == OMX_EVT_KEY_UP)    omx_ui_on_key(&g_ui, &g_engine, evt.code, false);
                else if (evt.type == OMX_EVT_BTN_DOWN)  omx_ui_on_button(&g_ui, &g_engine, evt.code, true);
                else if (evt.type == OMX_EVT_BTN_UP)    omx_ui_on_button(&g_ui, &g_engine, evt.code, false);
                else if (evt.type == OMX_EVT_ENC_DELTA) omx_ui_on_encoder(&g_ui, &g_engine, evt.code, evt.value);
            }
        }
        omx_fm1_wait_tick();
    }
    return 0;
}
