/* OMNIMATRIX v2.0.0 - XIP Flash ROM Audio Sample, Chop/Stab, Texture & 128-Wavetable Bank
 * 100% const .rodata in XIP Flash -> ZERO KB static SRAM tables! */
#ifndef OMX_ROM_H
#define OMX_ROM_H

#include <stdint.h>

#define OMX_ROM_SR      22050.0f
#define OMX_TR_COUNT    16u
#define OMX_OS_COUNT    10u
#define OMX_VC_COUNT    12u
#define OMX_TX_COUNT    3u

#define OMX_WT_BANKS    8u
#define OMX_WT_FRAMES   16u
#define OMX_WT_HI_FR    8u
#define OMX_WT_LEN      256u

typedef enum {
    OMX_ROM_HYBRID  = 0, /* D-50 / M1 Style: Real ROM Transient + Synth DSP Body */
    OMX_ROM_VINTAGE = 1, /* Vintage ROM Sampler: Classic Linn/DMX/SP-1200/M1 ROM + Filter */
    OMX_ROM_SYNTH   = 2, /* 100% Pure Procedural DSP Synthesis */
    OMX_ROM_MODE_COUNT
} omx_rom_mode_t;

typedef struct {
    const uint8_t *data;
    uint32_t       len;
    float          base_hz;
    const char    *name;
} omx_rom_sample_t;

extern float                  omx_ulaw_lut[256]; /* 1 KiB in SRAM for 1-cycle u-law decode! */
extern const omx_rom_sample_t omx_rom_transients[OMX_TR_COUNT];
extern const omx_rom_sample_t omx_rom_oneshots[OMX_OS_COUNT];
extern const omx_rom_sample_t omx_rom_chops[OMX_VC_COUNT];
extern const omx_rom_sample_t omx_rom_textures[OMX_TX_COUNT];
extern const int8_t           omx_wt_rom[OMX_WT_BANKS][OMX_WT_FRAMES][OMX_WT_LEN];
extern const int8_t           omx_wt_rom_hi[OMX_WT_BANKS][OMX_WT_HI_FR][OMX_WT_LEN];

const char *omx_rom_mode_name(uint8_t mode);
const char *omx_wt_bank_name(uint8_t bank);
const char *omx_tex_mode_name(uint8_t tex_mode);

/* Linear-interpolated u-law sample fetch (returns 0.0f when pos >= len - 1) */
static inline __attribute__((always_inline)) float omx_rom_sample_at(const omx_rom_sample_t *s, float pos)
{
    if (!s || pos < 0.0f) return 0.0f;
    uint32_t idx = (uint32_t)pos;
    if (idx + 1u >= s->len) return 0.0f;
    float frac = pos - (float)idx;
    float a = omx_ulaw_lut[s->data[idx]];
    float b = omx_ulaw_lut[s->data[idx + 1u]];
    return a + (b - a) * frac;
}

/* 2D bilinear-interpolated Wavetable oscillator with automatic high-octave bandlimiting */
float omx_wt_eval(uint8_t bank, float morph_0_1, float phase_0_1, float freq_hz);

#endif
