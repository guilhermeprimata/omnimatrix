/* OMNIMATRIX v2.0.0 - 5-Theme Psychedelic, Demoscene & Vaporwave Visual Engine
 * Precomputed XIP Flash LUTs + RLE Sprites (0 KB SRAM LUTs) -> 25-30 FPS zero-underrun! */
#ifndef OMX_VIS_HEADER_H
#define OMX_VIS_HEADER_H

#include "omx/engine.h"
#include <stdint.h>

#define OMX_VIS_W       120u
#define OMX_VIS_H        92u
#define OMX_VIS_CELLS 11040u
#define OMX_VIS_Y0       20u /* 92 * 2 = 184 px height -> y = 20..203 */

typedef enum {
    OMX_VIS_AUTO = 0,       /* Auto-Scene: switches on drops / turnarounds */
    OMX_VIS_VAPORWAVE,      /* 1. VAPORWAVE SUNSET 84 */
    OMX_VIS_ACID_TUNNEL,    /* 2. ACID PLASMA & LIQUID TUNNEL */
    OMX_VIS_KALEIDOSCOPE,   /* 3. TRIBAL KALEIDOSCOPE / MANDALA */
    OMX_VIS_WATERFALL,      /* 4. CYBERPUNK CRT & 3D WATERFALL + LISSAJOUS */
    OMX_VIS_RAVE_STAGE,     /* 5. MATRIX RAVE STAGE (Rave Shades Mascot + Lasers) */
    OMX_VIS_MODE_COUNT
} omx_vis_mode_t;

#define OMX_BUST_W 44u
#define OMX_BUST_H 58u
#define OMX_PALM_W 28u
#define OMX_PALM_H 44u

extern const uint8_t  omx_vis_angle[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_inv_r[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_rad[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_kaleido[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_sin256[256];
extern const uint32_t omx_vis_pal2x[6][256];
extern const uint8_t  omx_vis_bust_rle[722];
extern const uint8_t  omx_vis_palm_rle[306];

/* Tiny 3D Waterfall & Interlaced Visual State (~524 bytes inside omx_ui_t) */
typedef struct {
    int8_t  wf_rows[12][40];
    uint8_t wf_head;
    uint8_t peak_hold[OMX_TRACKS];
    uint8_t auto_scene;
    uint8_t last_bar;
    uint8_t frame_cnt;
    uint8_t last_rendered_scn;
} omx_vis_state_t;

const char *omx_vis_mode_name(uint8_t mode);

#endif
