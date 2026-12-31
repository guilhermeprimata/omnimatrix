/* OMNIMATRIX v2.0.0 - 6-in-1 Hybrid ROM + Wavetable Track Voice & Unified 4-Track Song Generator */
#ifndef OMX_VOICE_H
#define OMX_VOICE_H

#include "omx/dsp.h"
#include "omx/rom.h"

#define OMX_SCOPE_LEN 128u

/* Compact multi-engine hybrid ROM/DSP voice state (~480 bytes per track -> 4 tracks = ~1.9 KiB SRAM!) */
typedef struct {
    float     sr, inv_sr;
    uint8_t   speaker_mode;
    uint32_t  rng;

    /* Shared polyphonic/melodic oscillators (up to 3-voice chord for PAD/KEY, dual for LEAD, acid for SUB) */
    float     ph[3], ph2[3], ph_m[3];
    float     env[3], f_env, acc_env, t_env;
    float     pitch_cur[3], pitch_tgt[3];
    uint8_t   stage[3];
    float     lfo_ph[2], lfo_rnd[2], vib_ph;

    /* Drum / Percussion voice envelopes & phases (BEAT & WOOD share cleanly!) */
    float     d_ph[6], d_env[6], d_penv[3], d_vel[6];
    float     mar_hz;
    uint32_t  pend_rem;
    uint8_t   pend_mask, pend_vel, pend_deg, pend_mf;

    /* Hybrid D-50/M1 ROM Transient & Vintage One-Shot Cursors (bit7 of rom_id: 0=transient, 1=oneshot, 0xFF=off) */
    float     rom_pos[6];
    float     rom_rate[6];
    uint8_t   rom_id[6];

    /* Per-track Stereo ZDF/Diode Filter + Drum Bandpass */
    omx_svf_t svf_l, svf_r, bp_sn, bp_hat;

    /* Smoothed controls & cached control-rate pitch/envelope coefficients (saves ~60% ISR CPU!) */
    float     sm_cut, sm_res, sm_vol;
    float     hz_cur[3], inc_cur[3];
    float     atk_inc, dec_c, rel_c, fenv_c, tenv_c;
    float     k_dec, p_dec, s_dec, c_dec, h_dec, o_dec;
    float     sus_l;
    uint8_t   cached_eng, cached_dec;
    uint32_t  ctrl_left;

    /* Telemetry for Mixer VU, Demoscene Shaders & Track Zoom UI */
    float     vu;
    float     ui_accent;
    uint8_t   last_midi;
    uint8_t   last_mask;
} omx_voice_t;

void omx_voice_init(omx_voice_t *v, float sr, uint32_t seed);
void omx_voice_reset(omx_voice_t *v);
void omx_voice_trigger_step(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                            const omx_step_t *st, uint32_t step_len, bool prev_slid);
void omx_voice_live_key(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                        uint8_t key_id, int8_t rec_oct, bool pressed, uint32_t step_len);
void omx_voice_note_off(omx_voice_t *v);
bool omx_voice_is_idle(const omx_voice_t *v, uint8_t eng);
void omx_voice_render(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                      float *out_l, float *out_r, uint32_t n);

/* ---------- 4-Track Harmonized Song Generator, 4+4 Mutators & Per-Track INSPIRE ---------- */
uint8_t     omx_song_length_steps(const omx_track_t *s);
uint8_t     omx_step_to_midi(const omx_track_t *song, uint8_t trk_idx, const omx_step_t *st);
const char *omx_engine_name(uint8_t eng_kind);
const char *omx_style_name(uint8_t style);
const char *omx_scale_name(uint8_t scale);
void        omx_song_init_default(omx_track_t *s, uint32_t *rng);

void omx_gen_track(omx_track_t *s, uint8_t trk_idx, uint32_t *rng);
void omx_gen_song_full(omx_track_t *s, bool rand_engines, uint32_t *rng);
void omx_gen_track_rhythm(omx_track_t *s, uint8_t trk_idx, uint32_t *rng);
void omx_gen_track_melody(omx_track_t *s, uint8_t trk_idx, uint32_t *rng);
void omx_gen_track_inspire(omx_track_t *s, uint8_t trk_idx, const omx_trk_t *user_src, uint32_t *rng);
void omx_alter_track_melody(omx_track_t *s, uint8_t trk_idx, uint8_t level_1_4, uint32_t *rng);
void omx_alter_track_rhythm(omx_track_t *s, uint8_t trk_idx, uint8_t level_1_4, uint32_t *rng);

#endif
