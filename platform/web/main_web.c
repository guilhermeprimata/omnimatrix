/* OMNIMATRIX Emscripten WebAssembly Bridge for Browser Simulator (FM-1_756) */
#include "omx/engine.h"
#include "omx/ui.h"
#include <stdint.h>
#include <string.h>

static omx_engine_t g_eng;
static omx_ui_t     g_ui;
static uint16_t     g_fb565[OMX_UI_W * OMX_UI_H] __attribute__((aligned(4)));
static uint8_t      g_fb_rgba[OMX_UI_W * OMX_UI_H * 4u];

static void convert_fb565_to_rgba(void)
{
    for (uint32_t i = 0u; i < OMX_UI_W * OMX_UI_H; ++i) {
        uint16_t c = g_fb565[i];
        uint8_t r = (uint8_t)(((c >> 11) & 0x1Fu) * 255u / 31u);
        uint8_t g = (uint8_t)(((c >> 5)  & 0x3Fu) * 255u / 63u);
        uint8_t b = (uint8_t)(( c        & 0x1Fu) * 255u / 31u);
        g_fb_rgba[i * 4u + 0u] = r;
        g_fb_rgba[i * 4u + 1u] = g;
        g_fb_rgba[i * 4u + 2u] = b;
        g_fb_rgba[i * 4u + 3u] = 255u;
    }
}

void omx_web_init(uint32_t sample_rate)
{
    omx_engine_init(&g_eng, sample_rate ? sample_rate : 44100u);
    omx_ui_init(&g_ui, g_fb565);
    omx_ui_render(&g_ui, &g_eng);
    convert_fb565_to_rgba();
    omx_gfx_clear_dirty(&g_ui.gfx);
}

void omx_web_process(float *out_lr, uint32_t frames)
{
    omx_engine_process(&g_eng, out_lr, frames);
}

void omx_web_service(uint32_t dt_ms)
{
    omx_ui_service(&g_ui, &g_eng, dt_ms);
}

void omx_web_render(void)
{
    omx_ui_render(&g_ui, &g_eng);
    if (g_ui.gfx.dirty) {
        convert_fb565_to_rgba();
        omx_gfx_clear_dirty(&g_ui.gfx);
    }
}

uint8_t *omx_web_fb_rgba(void) { return g_fb_rgba; }
void omx_web_button(uint32_t btn, uint32_t pressed) { omx_ui_on_button(&g_ui, &g_eng, (uint16_t)btn, pressed != 0u); }
void omx_web_key(uint32_t key, uint32_t pressed) { omx_ui_on_key(&g_ui, &g_eng, (uint16_t)key, pressed != 0u); }
void omx_web_encoder(uint32_t enc, int32_t delta) { omx_ui_on_encoder(&g_ui, &g_eng, (uint16_t)enc, (int16_t)delta); }
uint32_t omx_web_btn_led(uint32_t btn) { return omx_ui_btn_led(&g_ui, &g_eng, (uint16_t)btn); }
uint32_t omx_web_key_led(uint32_t key) { return omx_ui_key_led(&g_ui, &g_eng, (uint16_t)key); }

int main(void) { return 0; }
