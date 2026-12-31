/* OMNIMATRIX v1.0.0 - Shared Master Send Delay, Send FDN Reverb, Tape Glue & Sub-Mono Limiter */
#include "omx/fx.h"
#include <string.h>

static const uint16_t k_rev_len[OMX_REV_LINES] = { 997u, 1361u, 1741u, 2089u };

static void set_filters(omx_fx_t *f)
{
    const float k = 1.4142f;
    omx_svf_set_g(&f->hp34,   omx_g_of(f->speaker == 0u ? 64.0f : 32.0f, f->inv_sr), k);
    omx_svf_set_g(&f->sub_lp, omx_g_of(140.0f, f->inv_sr), k); /* <140 Hz Sub-Mono coherence! */
    for (int i = 0; i < 2; ++i) {
        omx_svf_set_g(&f->dly_hp[i], omx_g_of(240.0f, f->inv_sr), k);
        omx_svf_set_g(&f->rev_hp[i], omx_g_of(260.0f, f->inv_sr), k);
    }
}

void omx_fx_set_tempo(omx_fx_t *f, float bpm) { f->bpm = omx_clampf(bpm, 55.0f, 200.0f); }
void omx_fx_set_speaker(omx_fx_t *f, uint8_t mode) { f->speaker = mode ? 1u : 0u; set_filters(f); }

void omx_fx_reset(omx_fx_t *f)
{
    memset(f->dly_buf, 0, sizeof(f->dly_buf));
    memset(f->rev_buf, 0, sizeof(f->rev_buf));
    memset(f->rev_lp,  0, sizeof(f->rev_lp));
    f->comp_env = 0.0f; f->dly_lp[0] = f->dly_lp[1] = 0.0f;
    omx_svf_reset(&f->hp34); omx_svf_reset(&f->sub_lp);
    for (int i = 0; i < 2; ++i) { omx_svf_reset(&f->dly_hp[i]); omx_svf_reset(&f->rev_hp[i]); }
    f->lim_gain = 1.0f; f->auto_env = 0.0f; f->auto_gain = 1.0f;
    f->dc_x[0] = f->dc_x[1] = f->dc_y[0] = f->dc_y[1] = 0.0f;
}

void omx_fx_init(omx_fx_t *f, float sr)
{
    memset(f, 0, sizeof(*f));
    f->sr = (sr >= 8000.0f) ? sr : 44118.0f;
    f->inv_sr = 1.0f / f->sr;
    f->bpm = 124.0f;
    f->dly_len_cur = 12000.0f;
    omx_fx_reset(f);
    set_filters(f);
}

static inline float dly_read(const int16_t *buf, float pos)
{
    int32_t i0 = (int32_t)pos;
    float fr = pos - (float)i0;
    float a = (float)buf[(uint32_t)i0 & (OMX_DLY_LEN - 1u)];
    float b = (float)buf[(uint32_t)(i0 + 1) & (OMX_DLY_LEN - 1u)];
    return (a + (b - a) * fr) * (1.0f / 32768.0f);
}

static inline int16_t to_i16(float x)
{
    float v = x * 32000.0f;
    if (v >  32760.0f) v =  32760.0f;
    if (v < -32760.0f) v = -32760.0f;
    return (int16_t)v;
}

OMX_RAM_TEXT void omx_fx_pre_chop(omx_fx_t *f, const omx_track_t *song,
                     float *dry_l, float *dry_r,
                     const float *sdly_l, const float *sdly_r,
                     const float *srev_l, const float *srev_r, uint32_t n)
{
    const float dly_ret = (float)omx_clampi(song->p[AP_DELAY],  0, 100) * 0.01f;
    const float rev_ret = (float)omx_clampi(song->p[AP_REVERB], 0, 100) * 0.01f;
    const float comp_a  = (float)omx_clampi(song->p[AP_COMP],   0, 100) * 0.01f;
    const float dist_a  = (float)omx_clampi(song->p[AP_DIST],   0, 100) * 0.01f;

    float dly_tgt = f->sr * 60.0f / f->bpm * 0.75f;
    while (dly_tgt > (float)(OMX_DLY_LEN - 8u)) dly_tgt *= 0.5f;
    const float dly_fb  = 0.30f + dly_ret * 0.42f;
    const float dly_lpa = omx_onepole_a(4200.0f, f->inv_sr);
    const float rev_fb  = 0.52f + rev_ret * 0.34f;
    const float att_c   = 1.0f - omx_exp2((-1.44269504f * f->inv_sr) / 0.008f);
    const float rel_c   = 1.0f - omx_exp2((-1.44269504f * f->inv_sr) / 0.085f);

    for (uint32_t i = 0u; i < n; ++i) {
        float l = dry_l[i], r = dry_r[i];

        if (dly_ret > 0.001f) {
            f->dly_len_cur += (dly_tgt - f->dly_len_cur) * 0.002f;
            float rp_l = (float)f->dly_w - f->dly_len_cur;
            float rp_r = (float)f->dly_w - f->dly_len_cur * 0.667f;
            if (rp_l < 0.0f) rp_l += (float)OMX_DLY_LEN;
            if (rp_r < 0.0f) rp_r += (float)OMX_DLY_LEN;
            float dl = dly_read(f->dly_buf[0], rp_l);
            float dr = dly_read(f->dly_buf[1], rp_r);
            omx_svf_run(&f->dly_hp[0], dl); dl = f->dly_hp[0].hp;
            omx_svf_run(&f->dly_hp[1], dr); dr = f->dly_hp[1].hp;
            f->dly_lp[0] += dly_lpa * (dl - f->dly_lp[0]);
            f->dly_lp[1] += dly_lpa * (dr - f->dly_lp[1]);
            f->dly_buf[0][f->dly_w] = to_i16(omx_tanh(sdly_l[i] + f->dly_lp[1] * dly_fb));
            f->dly_buf[1][f->dly_w] = to_i16(omx_tanh(sdly_r[i] + f->dly_lp[0] * dly_fb));
            f->dly_w = (f->dly_w + 1u) & (OMX_DLY_LEN - 1u);
            l += f->dly_lp[0] * dly_ret * 0.52f;
            r += f->dly_lp[1] * dly_ret * 0.52f;
        }

        if (rev_ret > 0.001f) {
            float s[4];
            for (int k = 0; k < 4; ++k) {
                float raw = (float)f->rev_buf[k][f->rev_w[k]] * (1.0f / 32768.0f);
                f->rev_lp[k] += 0.38f * (raw - f->rev_lp[k]);
                s[k] = f->rev_lp[k];
            }
            float h0 = 0.5f * ( s[0] + s[1] + s[2] + s[3]);
            float h1 = 0.5f * ( s[0] - s[1] + s[2] - s[3]);
            float h2 = 0.5f * ( s[0] + s[1] - s[2] - s[3]);
            float h3 = 0.5f * ( s[0] - s[1] - s[2] + s[3]);
            float rm = 0.35f * (srev_l[i] + srev_r[i]);
            float fb[4] = {
                omx_tanh(h0 * rev_fb + rm),
                omx_tanh(h1 * rev_fb + srev_l[i] * 0.45f),
                omx_tanh(h2 * rev_fb + srev_r[i] * 0.45f),
                omx_tanh(h3 * rev_fb - rm * 0.5f)
            };
            for (int k = 0; k < 4; ++k) {
                f->rev_buf[k][f->rev_w[k]] = to_i16(fb[k]);
                if (++f->rev_w[k] >= k_rev_len[k]) f->rev_w[k] = 0u;
            }
            omx_svf_run(&f->rev_hp[0], 0.5f * (s[0] + s[2]));
            omx_svf_run(&f->rev_hp[1], 0.5f * (s[1] + s[3]));
            l += f->rev_hp[0].hp * rev_ret * 0.48f;
            r += f->rev_hp[1].hp * rev_ret * 0.48f;
        }

        /* Master Bus Glue Comp + Tape Warmth */
        if (comp_a > 0.001f) {
            float pk = omx_absf(l); float pr = omx_absf(r); if (pr > pk) pk = pr;
            f->comp_env += (pk - f->comp_env) * (pk > f->comp_env ? att_c : rel_c);
            float thr = 0.55f - comp_a * 0.28f;
            float g = (f->comp_env > thr) ? (thr + (f->comp_env - thr) / (1.0f + comp_a * 3.0f)) / (f->comp_env + 1e-6f) : 1.0f;
            float mk = 1.0f + comp_a * 0.45f;
            l *= g * mk; r *= g * mk;
        }
        if (dist_a > 0.001f) {
            float drv = 1.0f + dist_a * 1.8f;
            l = omx_tanh(l * drv) / (1.0f + dist_a * 0.30f);
            r = omx_tanh(r * drv) / (1.0f + dist_a * 0.30f);
        }

        /* Sub-Mono <140 Hz + Speaker Cone Protection HPF */
        float mid  = 0.5f * (l + r);
        float side = 0.5f * (l - r);
        omx_svf_run(&f->sub_lp, side);
        side -= f->sub_lp.lp; /* Strip stereo sub-bass <140 Hz! */
        omx_svf_run(&f->hp34, mid);
        mid = f->hp34.hp;
        dry_l[i] = mid + side;
        dry_r[i] = mid - side;
    }
}

OMX_RAM_TEXT void omx_fx_post_chop(omx_fx_t *f, const omx_track_t *song, float *io_l, float *io_r, float *out_lr, uint32_t n)
{
    (void)song;
    const float lim_rel = 1.0f - omx_exp2((-1.44269504f * f->inv_sr) / 0.060f);
    float blk_pk = 0.0f;

    for (uint32_t i = 0u; i < n; ++i) {
        float l = io_l[i], r = io_r[i];

        float pk = omx_absf(l); float pr = omx_absf(r); if (pr > pk) pk = pr;
        f->auto_env += (pk - f->auto_env) * (pk > f->auto_env ? 0.0018f : 0.00030f);
        float target_ag = (f->auto_env > 0.02f) ? omx_clampf(0.64f / f->auto_env, 0.55f, 2.80f) : 1.35f;
        f->auto_gain += (target_ag - f->auto_gain) * 0.0012f;
        l *= f->auto_gain; r *= f->auto_gain;

        float lpk = omx_absf(l); float rpk = omx_absf(r); if (rpk > lpk) lpk = rpk;
        float g_lim = (lpk > 0.90f) ? (0.90f / lpk) : 1.0f;
        if (g_lim < f->lim_gain) f->lim_gain = g_lim;
        else f->lim_gain += (g_lim - f->lim_gain) * lim_rel;

        l = omx_tanh(l * f->lim_gain * 1.03f);
        r = omx_tanh(r * f->lim_gain * 1.03f);
        float y0 = l - f->dc_x[0] + 0.995f * f->dc_y[0]; f->dc_x[0] = l; f->dc_y[0] = y0; l = y0;
        float y1 = r - f->dc_x[1] + 0.995f * f->dc_y[1]; f->dc_x[1] = r; f->dc_y[1] = y1; r = y1;
        l = omx_clampf(l, -0.97f, 0.97f);
        r = omx_clampf(r, -0.97f, 0.97f);
        if (!(l == l)) l = 0.0f;
        if (!(r == r)) r = 0.0f;

        out_lr[i * 2u]      = l;
        out_lr[i * 2u + 1u] = r;

        float a = omx_absf(l); float b = omx_absf(r); if (b > a) a = b;
        if (a > blk_pk) blk_pk = a;
        if (++f->scope_div >= 3u) {
            f->scope_div = 0u;
            uint32_t sw = f->scope_w & 127u;
            int sv  = (int)(0.5f * (l + r) * 115.0f);
            int svl = (int)(l * 115.0f);
            int svr = (int)(r * 115.0f);
            f->scope[sw]   = (int8_t)omx_clampi(sv,  -127, 127);
            f->scope_l[sw] = (int8_t)omx_clampi(svl, -127, 127);
            f->scope_r[sw] = (int8_t)omx_clampi(svr, -127, 127);
            f->scope_w++;
        }
    }
    f->peak = f->peak * 0.70f + blk_pk * 0.30f;
}
