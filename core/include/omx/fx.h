/* OMNIMATRIX v2.0.0 - Shared Master FX Bus (Send Stereo Delay + Send FDN Reverb + Tape Comp + Sub-Mono Limiter) */
#ifndef OMX_FX_H
#define OMX_FX_H

#include "omx/dsp.h"

#define OMX_DLY_LEN   16384u
#define OMX_REV_LINES 4u
#define OMX_REV_MAX   2100u

typedef struct {
    float     sr, inv_sr, bpm;
    uint8_t   speaker;
    float     comp_env;

    /* Shared Send Stereo Ping-Pong Delay (int16 = 64 KiB) */
    int16_t   dly_buf[2][OMX_DLY_LEN];
    uint32_t  dly_w;
    float     dly_len_cur, dly_lp[2];
    omx_svf_t dly_hp[2];

    /* Shared Send 4-Line FDN Reverb (int16 = ~16.8 KiB) */
    int16_t   rev_buf[OMX_REV_LINES][OMX_REV_MAX];
    uint32_t  rev_w[OMX_REV_LINES];
    float     rev_lp[OMX_REV_LINES];
    omx_svf_t rev_hp[2];

    /* Sub-Mono (<140 Hz) + Speaker Protection HPF + Auto-Level + Soft Limiter */
    omx_svf_t hp34, sub_lp;
    float     lim_gain, auto_env, auto_gain, dc_x[2], dc_y[2];
    float     peak;
    int8_t    scope[128];
    int8_t    scope_l[128];
    int8_t    scope_r[128];
    uint32_t  scope_w, scope_div;
} omx_fx_t;

void omx_fx_init(omx_fx_t *f, float sr);
void omx_fx_reset(omx_fx_t *f);
void omx_fx_set_tempo(omx_fx_t *f, float bpm);
void omx_fx_set_speaker(omx_fx_t *f, uint8_t mode);

void omx_fx_pre_chop(omx_fx_t *f, const omx_track_t *song,
                     float *dry_l, float *dry_r,
                     const float *sdly_l, const float *sdly_r,
                     const float *srev_l, const float *srev_r, uint32_t n);
void omx_fx_post_chop(omx_fx_t *f, const omx_track_t *song,
                      float *io_l, float *io_r, float *out_lr, uint32_t n);

#endif
