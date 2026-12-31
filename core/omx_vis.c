/* OMNIMATRIX v2.1.0 - XIP-Cache-Friendly 5-Theme Demoscene & Vaporwave Visual Engine
 * Direct framebuffer spans + 2-frame interlaced LUT shaders (fits inside AC79 32 KiB XIP cache!).
 * Strict power-of-2 integer arithmetic -> ZERO soft-double, ZERO mul64+ld16 hazard on pi32v2! */
#include "omx/ui.h"
#include <stdint.h>
#include <string.h>

static inline void put_px_fast(uint16_t *fb, int x, int y, uint16_t c)
{
    if ((unsigned)x < OMX_UI_W && (unsigned)y < OMX_UI_H) {
        fb[(uint32_t)y * OMX_UI_W + (uint32_t)x] = c;
    }
}

static inline void fill_row_2x(uint16_t *fb, uint32_t cy, uint32_t pal32)
{
    uint32_t py = OMX_VIS_Y0 + (cy << 1);
    if ((((uintptr_t)fb) & 3u) == 0u) {
        uint32_t *r0 = (uint32_t *)(void *)&fb[py * OMX_UI_W];
        uint32_t *r1 = r0 + (OMX_UI_W >> 1);
        for (uint32_t x = 0u; x < (OMX_UI_W >> 1); ++x) {
            r0[x] = pal32;
            r1[x] = pal32;
        }
    } else {
        uint16_t c16 = (uint16_t)(pal32 & 0xFFFFu);
        uint16_t *r0 = &fb[py * OMX_UI_W];
        uint16_t *r1 = r0 + OMX_UI_W;
        for (uint32_t x = 0u; x < OMX_UI_W; ++x) {
            r0[x] = c16;
            r1[x] = c16;
        }
    }
}

static inline void put_cell_2x2(uint16_t *fb, uint32_t cx, uint32_t cy, uint32_t pal32)
{
    uint32_t py = OMX_VIS_Y0 + (cy << 1);
    if ((((uintptr_t)fb) & 3u) == 0u) {
        uint32_t *r0 = (uint32_t *)(void *)&fb[py * OMX_UI_W];
        uint32_t *r1 = r0 + (OMX_UI_W >> 1);
        r0[cx] = pal32;
        r1[cx] = pal32;
    } else {
        uint16_t c16 = (uint16_t)(pal32 & 0xFFFFu);
        uint32_t px = cx << 1;
        fb[py * OMX_UI_W + px]            = c16;
        fb[py * OMX_UI_W + px + 1u]       = c16;
        fb[(py + 1u) * OMX_UI_W + px]     = c16;
        fb[(py + 1u) * OMX_UI_W + px + 1u]= c16;
    }
}

/* Direct framebuffer RLE sprite blitter (zero per-pixel mark_dirty overhead!) */
static void blit_rle_sprite(uint16_t *fb, const uint8_t *rle, uint32_t rle_bytes,
                            uint32_t sw, uint32_t sh, int dx, int dy,
                            const uint16_t *pal, int vhs_shift)
{
    uint32_t x = 0u, y = 0u;
    for (uint32_t i = 0u; i + 1u < rle_bytes && y < sh; i += 2u) {
        uint32_t cnt = rle[i];
        uint8_t  cid = rle[i + 1u];
        while (cnt-- > 0u) {
            if (cid != 0u) {
                int px = dx + (int)x;
                int py = dy + (int)y;
                if (vhs_shift != 0 && (y & 3u) == 0u) {
                    put_px_fast(fb, px - vhs_shift, py, AN_CYN);
                    put_px_fast(fb, px + vhs_shift, py, AN_MAG);
                }
                put_px_fast(fb, px, py, pal[cid & 7u]);
            }
            if (++x >= sw) {
                x = 0u;
                if (++y >= sh) break;
            }
        }
    }
}

uint8_t omx_vis_active_scene(const omx_vis_state_t *vs, const omx_engine_t *eng)
{
    if (eng->live.vis_mode >= 1u && eng->live.vis_mode <= 5u) {
        return eng->live.vis_mode;
    }
    uint8_t s = vs->auto_scene;
    while (s >= 5u) s = (uint8_t)(s - 5u);
    return (uint8_t)(1u + s);
}

void omx_vis_tick(omx_vis_state_t *vs, const omx_engine_t *eng)
{
    if (!vs || !eng) return;

    uint8_t h = (uint8_t)(vs->wf_head + 1u);
    if (h >= 12u) h = 0u;
    vs->wf_head = h;
    uint32_t r0 = eng->fx.scope_w;
    for (uint32_t i = 0u; i < 40u; ++i) {
        uint32_t idx = (r0 + (i * 3u)) & 127u;
        vs->wf_rows[h][i] = eng->fx.scope[idx];
    }

    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        uint32_t v = (uint32_t)(eng->voices[k].vu * 64.0f);
        if (v > 64u) v = 64u;
        if (v >= vs->peak_hold[k]) vs->peak_hold[k] = (uint8_t)v;
        else if (vs->peak_hold[k] > 0u) vs->peak_hold[k]--;
    }

    uint8_t cur_bar = (uint8_t)((eng->wraps & 0x3Fu) ^ eng->automix_scene);
    if (eng->playing && cur_bar != vs->last_bar) {
        vs->last_bar = cur_bar;
        if ((eng->wraps & 1u) == 0u || eng->stab_flash > 0.5f) {
            vs->auto_scene = (uint8_t)(vs->auto_scene + 1u);
            if (vs->auto_scene >= 5u) vs->auto_scene = 0u;
        }
    }
}

/* ============================================================================
 * THEME 1: VAPORWAVE SUNSET 84
 * ============================================================================ */
static void render_vaporwave_84(omx_gfx_t *g, const omx_engine_t *eng, uint32_t anim_ms,
                                uint32_t kick_e, uint32_t bass_e)
{
    uint16_t *fb = g->fb;
    uint32_t glow = (kick_e >> 3);
    for (uint32_t cy = 0u; cy < OMX_VIS_H; ++cy) {
        uint32_t idx;
        if (cy < 48u) {
            idx = (cy * 3u) + glow;
            if (idx > 142u) idx = 142u;
        } else {
            uint32_t d = cy - 48u;
            idx = (d < 10u) ? (42u - d * 3u) : 10u;
        }
        fill_row_2x(fb, cy, omx_vis_pal2x[0][idx]);
    }

    for (uint32_t s = 0u; s < 20u; ++s) {
        int sx = (int)(((s * 73u + 19u) & 127u) + ((s * 37u) & 63u)) + 20;
        int sy = 24 + (int)((s * 41u + 7u) & 63u);
        if (sy < 98) {
            put_px_fast(fb, sx, sy, (((anim_ms >> 7) + s) & 3u) ? AN_WHT : AN_CYN);
        }
    }

    /* Sliced Retro Vaporwave Sun */
    int sr = 33 + (int)(kick_e >> 5);
    int scy = 78;
    int slice_scroll = (int)((anim_ms >> 6) & 7u);
    for (int dy = -sr; dy <= sr; ++dy) {
        int py = scy + dy;
        if (py < 22 || py >= 116) continue;
        if (dy > 2) {
            int band = (dy + slice_scroll) & 7;
            int gap  = 1 + (dy >> 4);
            if (band < gap) continue;
        }
        uint32_t col_idx = (uint32_t)(215 - ((dy + sr) * 110 >> 6));
        uint16_t scol = (uint16_t)(omx_vis_pal2x[0][col_idx & 255u] & 0xFFFFu);
        uint16_t *row = &fb[(uint32_t)py * OMX_UI_W];
        for (int dx = -sr; dx <= sr; ++dx) {
            if (dx * dx + dy * dy <= sr * sr) row[120 + dx] = scol;
        }
    }

    static const int8_t k_mtn[17] = {
        0, 10, 22, 12, 28, 16, 8, 3, 2, 4, 11, 26, 15, 30, 18, 9, 0
    };
    for (int i = 0; i < 16; ++i) {
        int x0 = i * 15,       y0 = 116 - k_mtn[i];
        int x1 = (i + 1) * 15, y1 = 116 - k_mtn[i + 1];
        omx_gfx_draw_line(g, x0, y0, x1, y1, AN_CYN);
        omx_gfx_draw_line(g, x0, 116, (x0 + x1) >> 1, (y0 + y1) >> 1, AN_MAG);
    }

    omx_gfx_fill_rect(g, 0u, 116u, OMX_UI_W, 2u, (kick_e > 90u) ? AN_WHT : AN_CYN);
    uint32_t step_frac = (eng->step_len > 0u)
        ? ((eng->sample_in_step << 6) / eng->step_len) : ((anim_ms >> 3) & 63u);
    uint32_t scroll = (((uint32_t)(eng->step & 1u) << 6) + step_frac) & 127u;

    for (int r = -9; r <= 9; ++r) {
        int bx = 120 + r * 26;
        uint16_t lc = ((r & 1) == 0) ? AN_MAG : 0x7813u;
        omx_gfx_draw_line(g, 120 + r * 3, 117, bx, 203, lc);
    }
    for (uint32_t k = 0u; k < 10u; ++k) {
        uint32_t z = (k << 7) + (128u - scroll);
        uint32_t dy = (z * z) >> 14;
        uint32_t py = 117u + dy;
        if (py >= 118u && py < 203u) {
            omx_gfx_fill_rect(g, 0u, (uint16_t)py, OMX_UI_W, 1u, (dy > 44u) ? AN_CYN : AN_MAG);
        }
    }

    static const uint16_t k_palm_pal[8] = {
        0u, 0x0822u, AN_CYN, AN_MAG, AN_GLD, AN_WHT, AN_VIO, AN_ORG
    };
    static const uint16_t k_bust_pal[8] = {
        0u, 0x2088u, 0x5CD6u, 0xB63Cu, 0xFFFFu, AN_MAG, AN_CYN, AN_GLD
    };
    int bob = ((int)omx_vis_sin256[(anim_ms >> 4) & 255u] - 128) >> 5;
    int vhs = (kick_e > 95u || eng->stab_flash > 0.35f) ? 2 : ((bass_e > 110u) ? 1 : 0);
    blit_rle_sprite(fb, omx_vis_palm_rle, sizeof(omx_vis_palm_rle),
                    OMX_PALM_W, OMX_PALM_H, 8, 73, k_palm_pal, 0);
    blit_rle_sprite(fb, omx_vis_bust_rle, sizeof(omx_vis_bust_rle),
                    OMX_BUST_W, OMX_BUST_H, 186, 52 + bob, k_bust_pal, vhs);

    if (vhs > 0) {
        uint32_t sy = 24u + ((anim_ms >> 2) & 127u);
        if (sy < 200u) omx_gfx_fill_rect(g, 0u, (uint16_t)sy, OMX_UI_W, 1u, AN_CYN);
    }
    omx_gfx_mark_dirty(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u);
}

/* ============================================================================
 * THEME 2: ACID PLASMA & LIQUID TUNNEL (2-Frame Interlaced -> 2x Faster & XIP-Cache Friendly!)
 * ============================================================================ */
static void render_acid_tunnel(omx_gfx_t *g, const omx_engine_t *eng, uint32_t anim_ms,
                               uint32_t kick_e, uint32_t cut_v, uint32_t res_v,
                               uint32_t cy_start, uint32_t cy_step)
{
    uint16_t *fb = g->fb;
    uint32_t bpm = (uint32_t)omx_clampi(eng->live.p[AP_BPM], 65, 180);
    uint32_t t   = (anim_ms * bpm) >> 9;
    uint32_t zoom = (t * 3u) + (kick_e >> 1);
    uint32_t twist_amp = 16u + (res_v >> 1);
    uint32_t pal_shift = (t >> 1) + cut_v + ((eng->stab_flash > 0.25f) ? 64u : 0u);
    const uint32_t *pal = (res_v > 58u) ? omx_vis_pal2x[2] : omx_vis_pal2x[1];
    uint32_t petals = (res_v > 70u) ? 4u : 3u;

    for (uint32_t cy = cy_start; cy < OMX_VIS_H; cy += cy_step) {
        uint32_t idx = cy * OMX_VIS_W;
        uint32_t sy  = omx_vis_sin256[((cy * 5u) + t) & 255u];
        for (uint32_t cx = 0u; cx < OMX_VIS_W; ++cx, ++idx) {
            uint32_t ang = omx_vis_angle[idx];
            uint32_t inv = omx_vis_inv_r[idx];
            uint32_t rad = omx_vis_rad[idx];

            uint32_t tw = (omx_vis_sin256[(rad + t) & 255u] * twist_amp) >> 7;
            uint32_t u  = (ang * petals + tw + t) & 255u;
            uint32_t v  = (inv + zoom) & 255u;
            uint32_t pl = (omx_vis_sin256[((cx * 4u) + sy) & 255u] + omx_vis_sin256[u] + omx_vis_sin256[v]) >> 2;
            uint32_t ci = (pl + pal_shift) & 255u;
            if (rad < 16u) ci = (ci * rad) >> 4;
            put_cell_2x2(fb, cx, cy, pal[ci]);
        }
    }
    omx_gfx_mark_dirty(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u);
}

/* ============================================================================
 * THEME 3: TRIBAL KALEIDOSCOPE / MANDALA (2-Frame Interlaced + Crisp 8-Fold Vector Star)
 * ============================================================================ */
static void render_kaleidoscope(omx_gfx_t *g, const omx_engine_t *eng, uint32_t anim_ms,
                                uint32_t kick_e, uint32_t bass_e, uint32_t hi_e,
                                uint32_t cy_start, uint32_t cy_step)
{
    uint16_t *fb = g->fb;
    uint32_t t = anim_ms >> 4;
    uint32_t burst = (kick_e >> 1) + (hi_e >> 2) + (uint32_t)(eng->stab_flash * 96.0f);
    const uint32_t *pal = (eng->stab_flash > 0.3f) ? omx_vis_pal2x[5] : omx_vis_pal2x[3];

    for (uint32_t cy = cy_start; cy < OMX_VIS_H; cy += cy_step) {
        uint32_t idx = cy * OMX_VIS_W;
        for (uint32_t cx = 0u; cx < OMX_VIS_W; ++cx, ++idx) {
            uint8_t  kal = omx_vis_kaleido[idx];
            uint32_t ku  = (uint32_t)(kal >> 4);
            uint32_t kv  = (uint32_t)(kal & 0x0Fu);
            uint32_t rad = omx_vis_rad[idx];
            uint32_t ang = omx_vis_angle[idx];

            uint32_t sym8 = omx_vis_sin256[((ang << 3) + (t << 1)) & 255u];
            uint32_t ring = omx_vis_sin256[((rad << 1) - (t * 3u) - burst) & 255u];
            uint32_t geo  = omx_vis_sin256[(((ku * 23u) ^ (kv * 31u)) + t) & 255u];
            uint32_t ci   = ((sym8 + ring + geo + bass_e) >> 1) & 255u;
            put_cell_2x2(fb, cx, cy, pal[ci]);
        }
    }

    int r_in  = 14 + (int)(bass_e >> 4);
    int r_out = 46 + (int)(kick_e >> 3);
    for (uint32_t a = 0u; a < 8u; ++a) {
        uint32_t a0 = ((a << 5) + (t & 255u)) & 255u;
        uint32_t a1 = (a0 + 16u) & 255u;
        int x0 = 120 + (((int)omx_vis_sin256[(a0 + 64u) & 255u] - 128) * r_out >> 7);
        int y0 = 112 + (((int)omx_vis_sin256[a0] - 128) * r_out >> 7);
        int x1 = 120 + (((int)omx_vis_sin256[(a1 + 64u) & 255u] - 128) * r_in >> 7);
        int y1 = 112 + (((int)omx_vis_sin256[a1] - 128) * r_in >> 7);
        uint32_t a2 = (a0 + 32u) & 255u;
        int x2 = 120 + (((int)omx_vis_sin256[(a2 + 64u) & 255u] - 128) * r_out >> 7);
        int y2 = 112 + (((int)omx_vis_sin256[a2] - 128) * r_out >> 7);
        omx_gfx_draw_line(g, x0, y0, x1, y1, AN_GLD);
        omx_gfx_draw_line(g, x1, y1, x2, y2, AN_CYN);
    }
    omx_gfx_mark_dirty(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u);
}

/* ============================================================================
 * THEME 4: CYBERPUNK CRT & 3D WATERFALL
 * ============================================================================ */
static void render_crt_waterfall(omx_gfx_t *g, const omx_vis_state_t *vs, const omx_engine_t *eng)
{
    static const uint16_t k_tcol[OMX_ENG_COUNT] = { AN_YEL, AN_VIO, AN_MAG, AN_EMR, AN_CYN, AN_ORG };
    uint16_t *fb = g->fb;
    omx_gfx_fill_rect(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u, 0x0041u);

    for (uint16_t sy = 22u; sy < 202u; sy += 4u) {
        omx_gfx_fill_rect(g, 0u, sy, OMX_UI_W, 1u, 0x0883u);
    }

    omx_gfx_draw_rect(g, 8u, 24u, 88u, 76u, AN_EMR);
    omx_gfx_draw_text(g, 12u, 27u, "XY LISSAJOUS", AN_EMR, AN_TRANSP, 1u);
    omx_gfx_fill_rect(g, 52u, 36u, 1u, 60u, 0x1124u);
    omx_gfx_fill_rect(g, 12u, 66u, 80u, 1u, 0x1124u);
    for (uint32_t i = 0u; i < 128u; ++i) {
        int lx = (int)eng->fx.scope_l[i];
        int rx = (int)eng->fx.scope_r[i];
        int px = 52 + ((lx - rx) >> 2);
        int py = 66 - ((lx + rx) >> 3);
        if (px > 10 && px < 94 && py > 35 && py < 98) {
            put_px_fast(fb, px, py, (i > 96u) ? AN_WHT : AN_CYN);
        }
    }

    omx_gfx_draw_rect(g, 102u, 24u, 130u, 76u, AN_CYN);
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        const omx_trk_t *t = &eng->live.trk[k];
        uint16_t bx = (uint16_t)(108u + k * 31u);
        uint16_t col = t->mute ? AN_DIM : k_tcol[t->engine % OMX_ENG_COUNT];
        omx_gfx_draw_text(g, bx, 28u, omx_engine_name(t->engine), col, AN_TRANSP, 1u);
        omx_gfx_fill_rect(g, (uint16_t)(bx + 4u), 38u, 14u, 56u, 0x0842u);
        uint16_t vh = (uint16_t)((uint32_t)(eng->voices[k].vu * 56.0f));
        if (vh > 56u) vh = 56u;
        if (vh > 0u && !t->mute) {
            omx_gfx_fill_rect(g, (uint16_t)(bx + 4u), (uint16_t)(94u - vh), 14u, vh, col);
        }
        uint16_t ph = (uint16_t)(((uint32_t)vs->peak_hold[k] * 56u) >> 6);
        if (ph > 0u && ph <= 56u) {
            omx_gfx_fill_rect(g, (uint16_t)(bx + 4u), (uint16_t)(94u - ph), 14u, 2u, (ph > 46u) ? AN_RED : AN_WHT);
        }
        omx_gfx_draw_rect(g, (uint16_t)(bx + 4u), 38u, 14u, 56u, AN_GRID);
    }

    for (int d = 11; d >= 0; --d) {
        uint8_t r_tmp = (uint8_t)(vs->wf_head + 12u - (uint8_t)d);
        while (r_tmp >= 12u) r_tmp = (uint8_t)(r_tmp - 12u);
        uint8_t row_idx = r_tmp;
        int base_y = 192 - d * 6;
        int x_pad  = 8 + d * 4;
        int span_w = 224 - d * 8;
        uint16_t lc = (d == 0) ? AN_WHT : ((d < 4) ? AN_CYN : ((d < 8) ? AN_EMR : 0x0328u));
        int prev_x = x_pad, prev_y = base_y;
        for (int i = 0; i < 40; ++i) {
            int px = x_pad + ((i * span_w) >> 5) - ((i * span_w) >> 7);
            if (px > 234) px = 234;
            int amp = ((int)vs->wf_rows[row_idx][i] * (16 - d)) >> 7;
            int py = base_y - amp;
            if (py < 102) py = 102;
            if (py > 201) py = 201;
            if (i > 0) omx_gfx_draw_line(g, prev_x, prev_y, px, py, lc);
            prev_x = px;
            prev_y = py;
        }
    }
    omx_gfx_mark_dirty(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u);
}

/* ============================================================================
 * THEME 5: MATRIX RAVE STAGE
 * ============================================================================ */
static void render_rave_stage(omx_gfx_t *g, const omx_engine_t *eng, uint32_t anim_ms,
                              uint32_t kick_e, uint32_t bass_e)
{
    omx_gfx_fill_rect(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u, 0x0822u);

    omx_gfx_fill_rect(g, 0u, 158u, OMX_UI_W, 2u, AN_MAG);
    for (int r = -6; r <= 6; ++r) {
        omx_gfx_draw_line(g, 120 + r * 6, 159, 120 + r * 24, 203, 0x380Cu);
    }
    omx_gfx_fill_rect(g, 0u, 172u, OMX_UI_W, 1u, 0x380Cu);
    omx_gfx_fill_rect(g, 0u, 188u, OMX_UI_W, 1u, AN_VIO);

    static const uint16_t k_lcol[6] = { AN_GRN, AN_CYN, AN_MAG, AN_YEL, AN_EMR, AN_ORG };
    for (uint32_t l = 0u; l < 6u; ++l) {
        uint32_t ph = ((anim_ms >> 3) + l * 43u + (eng->step << 3)) & 255u;
        int tx = 24 + (int)l * 38;
        int bx = 120 + (((int)omx_vis_sin256[ph] - 128) * 110 >> 7);
        uint32_t ci = l + (eng->step & 3u);
        if (ci >= 6u) ci -= 6u;
        if (eng->playing || (l & 1u) == 0u) {
            omx_gfx_draw_line(g, tx, 21, bx, 158, k_lcol[ci]);
        }
    }

    int cone_r  = 9 + (int)(kick_e >> 5);
    int cone_r2 = 8 + (int)(bass_e >> 5);
    for (int side = 0; side < 2; ++side) {
        uint16_t sx = (side == 0) ? 8u : 198u;
        int cx = (int)sx + 17;
        omx_gfx_fill_rect(g, sx, 68u, 34u, 90u, AN_PANEL2);
        omx_gfx_draw_rect(g, sx, 68u, 34u, 90u, (kick_e > 90u) ? AN_CYN : AN_VIO);
        omx_gfx_draw_circle(g, cx, 92,  cone_r2, AN_CYN);
        omx_gfx_fill_circle(g, cx, 92,  4, AN_MAG);
        omx_gfx_draw_circle(g, cx, 132, cone_r,  AN_GLD);
        omx_gfx_fill_circle(g, cx, 132, 5, (kick_e > 90u) ? AN_WHT : AN_ORG);
    }

    const omx_trk_t *at = &eng->live.trk[eng->active_trk % OMX_TRACKS];
    float cut_n = (float)at->cutoff * 0.01f;
    float res_n = (float)at->reso * 0.01f;
    float wt    = omx_clampf((float)(kick_e + bass_e) * (1.0f / 256.0f), 0.0f, 1.0f);
    float acc_f = omx_clampf(eng->voices[eng->active_trk % OMX_TRACKS].ui_accent + eng->stab_flash, 0.0f, 1.0f);
    omx_gfx_acid_blob(g, 120, 108, 25, cut_n, res_n, acc_f, 0.25f,
                      (float)eng->live.p[AP_DIST] * 0.01f,
                      (uint8_t)omx_clampi(eng->live.p[AP_BPM], 65, 180),
                      0.65f, wt, anim_ms);

    uint32_t bpm = (uint32_t)omx_clampi(eng->live.p[AP_BPM], 65, 180);
    float smul = ((float)bpm * (1.0f / 120.0f)) * (1.60f + wt * 0.45f);
    uint32_t ph64 = (uint32_t)((float)anim_ms * 0.055f * smul) & 63u;
    int dx = (((int)omx_vis_sin256[(ph64 << 2) & 255u] - 128) * 9) >> 7;
    int bounce = (int)(acc_f * 7.0f);
    int vx = 120 + dx - 16;
    int vy = 101 - bounce;
    if (vx > 48 && vx < 168 && vy > 40 && vy < 140) {
        omx_gfx_fill_rect(g, (uint16_t)vx, (uint16_t)vy, 32u, 8u, 0x0821u);
        omx_gfx_fill_rect(g, (uint16_t)(vx + 2), (uint16_t)(vy + 2), 12u, 4u, AN_CYN);
        omx_gfx_fill_rect(g, (uint16_t)(vx + 18), (uint16_t)(vy + 2), 12u, 4u, AN_MAG);
        omx_gfx_fill_rect(g, (uint16_t)(vx + 4), (uint16_t)(vy + 2), 4u, 2u, AN_WHT);
        omx_gfx_draw_rect(g, (uint16_t)vx, (uint16_t)vy, 32u, 8u, AN_YEL);
    }
    omx_gfx_mark_dirty(g, 0u, OMX_VIS_Y0, OMX_UI_W, OMX_VIS_H * 2u);
}

void omx_vis_render(omx_gfx_t *g, omx_vis_state_t *vs, const omx_engine_t *eng, uint32_t anim_ms)
{
    if (!g || !g->fb || !vs || !eng) return;

    uint32_t kick_e = (uint32_t)(eng->voices[0].vu * 180.0f);
    uint32_t bass_e = (uint32_t)(eng->voices[1].vu * 180.0f);
    uint32_t hi_e   = (uint32_t)((eng->voices[2].vu + eng->voices[3].vu) * 110.0f);
    if (kick_e > 255u) kick_e = 255u;
    if (bass_e > 255u) bass_e = 255u;
    if (hi_e   > 255u) hi_e   = 255u;

    const omx_trk_t *at = &eng->live.trk[eng->active_trk % OMX_TRACKS];
    uint8_t scn = omx_vis_active_scene(vs, eng);

    /* Full paint on first frame of a new scene, then 2-frame interlaced scanlines on dense LUT themes! */
    bool full_frame = (vs->last_rendered_scn != scn);
    vs->last_rendered_scn = scn;
    uint32_t cy_start = full_frame ? 0u : (uint32_t)(vs->frame_cnt & 1u);
    uint32_t cy_step  = full_frame ? 1u : 2u;
    vs->frame_cnt++;

    switch (scn) {
    case OMX_VIS_VAPORWAVE:
        render_vaporwave_84(g, eng, anim_ms, kick_e, bass_e);
        break;
    case OMX_VIS_ACID_TUNNEL:
        render_acid_tunnel(g, eng, anim_ms, kick_e, at->cutoff, at->reso, cy_start, cy_step);
        break;
    case OMX_VIS_KALEIDOSCOPE:
        render_kaleidoscope(g, eng, anim_ms, kick_e, bass_e, hi_e, cy_start, cy_step);
        break;
    case OMX_VIS_WATERFALL:
        render_crt_waterfall(g, vs, eng);
        break;
    case OMX_VIS_RAVE_STAGE:
    default:
        render_rave_stage(g, eng, anim_ms, kick_e, bass_e);
        break;
    }
}
