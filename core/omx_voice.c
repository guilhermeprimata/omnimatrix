/* OMNIMATRIX v1.0.0 - 6-in-1 Multi-Engine Track Voice (SUB, PAD, LEAD, KEY, BEAT, WOOD)
 * Zero-heap, pure single-precision float DSP engineered for 4 simultaneous FM-1 tracks at 44.1 kHz! */
#include "omx/voice.h"
#include <string.h>

float omx_sin_tab[256];

void omx_dsp_tables_init(void)
{
    static bool done = false;
    if (done) return;
    done = true;
    const float k2pi = 6.283185307f;
    for (uint32_t i = 0u; i < 256u; ++i) {
        float a = (float)i * (1.0f / 256.0f) * k2pi;
        float s = 1.0f;
        if (a > 3.14159265f) { a -= 3.14159265f; s = -1.0f; }
        if (a > 1.57079633f) { a = 3.14159265f - a; }
        float a2 = a * a;
        omx_sin_tab[i] = s * a * (1.0f - a2 * (0.16666667f - a2 * (0.00833333f - a2 * 0.00019841f)));
    }
}

static const int8_t k_chord_3[6][3] = {
    { 0,  3,  7 }, /* Minor */
    { 0,  4,  7 }, /* Major */
    { 0,  3, 10 }, /* Min7 */
    { 0,  5,  7 }, /* Sus4 */
    { 0,  2,  7 }, /* Sus2 */
    { 0,  7, 14 }  /* Open 9th */
};

static const uint8_t k_penta[8] = { 0u, 2u, 3u, 5u, 7u, 10u, 12u, 14u };

void omx_voice_reset(omx_voice_t *v)
{
    if (!v) return;
    float sr = v->sr, inv = v->inv_sr;
    uint32_t rng = v->rng ? v->rng : 0x4F4D5831u;
    uint8_t spk = v->speaker_mode;
    memset(v, 0, sizeof(*v));
    v->sr = sr; v->inv_sr = inv; v->rng = rng; v->speaker_mode = spk;
    v->mar_hz = 220.0f;
    v->sm_cut = 60.0f; v->sm_res = 35.0f; v->sm_vol = 0.8f;
    v->lfo_rnd[0] = 0.5f; v->lfo_rnd[1] = 0.5f;
    omx_svf_set_g(&v->svf_l,  omx_g_of(2800.0f, inv), 1.3f);
    omx_svf_set_g(&v->svf_r,  omx_g_of(2800.0f, inv), 1.3f);
    omx_svf_set_g(&v->bp_sn,  omx_g_of(1850.0f, inv), 0.75f);
    omx_svf_set_g(&v->bp_hat, omx_g_of(6800.0f, inv), 0.65f);
}

void omx_voice_init(omx_voice_t *v, float sr, uint32_t seed)
{
    memset(v, 0, sizeof(*v));
    omx_dsp_tables_init();
    v->sr = (sr >= 8000.0f) ? sr : 44118.0f;
    v->inv_sr = 1.0f / v->sr;
    v->rng = seed ? seed : 0x4F4D5831u;
    omx_voice_reset(v);
}

void omx_voice_note_off(omx_voice_t *v)
{
    if (!v) return;
    for (int k = 0; k < 3; ++k) {
        if (v->stage[k] > 0u && v->stage[k] < 4u) v->stage[k] = 4u;
    }
}

static void trigger_perc_now(omx_voice_t *v, uint8_t eng, uint8_t root, uint8_t mask, uint8_t vel_u8, int8_t deg)
{
    float vel = omx_clampf((float)vel_u8 * (1.0f / 127.0f), 0.25f, 1.05f);
    if (mask & OMX_RF_ACCENT) vel = omx_clampf(vel * 1.24f, 0.35f, 1.20f);
    v->last_mask = (uint8_t)(mask & OMX_RF_ON);

    for (uint8_t b = 0u; b < 6u; ++b) {
        if (!(mask & (1u << b))) continue;
        v->d_env[b] = 1.0f;
        v->d_vel[b] = vel;
        if (b < 3u) v->d_penv[b] = 1.0f;
        if (b == 0u || b == 1u || b == 2u) v->d_ph[b] = 0.0f;
        if (b == 0u) v->ui_accent = omx_clampf(v->ui_accent + 0.65f, 0.0f, 1.0f);
        /* Hat choke in BEAT mode: CH (bit3) chokes OH (bit4)! */
        if (eng == OMX_ENG_BEAT && b == 3u) v->d_env[4] *= 0.12f;
        /* Tuned Marimba pitch in WOOD mode (bit3) */
        if (eng == OMX_ENG_WOOD && b == 3u) {
            uint8_t r = (root >= 48u && root <= 62u) ? root : 52u;
            v->mar_hz = omx_midi_hz((float)(r + k_penta[omx_clampi(deg, 0, 7)]));
        }
    }
}

static void trigger_melodic_now(omx_voice_t *v, uint8_t eng, uint8_t midi, uint8_t voicing, bool acc, bool slide)
{
    v->last_midi = midi;
    if (acc) { v->acc_env = omx_clampf(v->acc_env + 0.85f, 0.0f, 1.45f); v->ui_accent = 0.95f; }
    else     { v->acc_env *= 0.65f; }

    if (eng == OMX_ENG_SUB || eng == OMX_ENG_LEAD) {
        v->pitch_tgt[0] = (float)midi;
        if (!slide || v->stage[0] == 0u) {
            v->pitch_cur[0] = (float)midi;
            v->stage[0] = 1u;
            v->f_env = 1.0f;
            v->t_env = 1.0f;
            if (v->env[0] < 0.02f) v->env[0] = 0.0f;
        }
        v->stage[1] = 0u; v->stage[2] = 0u;
    } else {
        /* 3-voice polyphonic PAD or KEY chord */
        uint8_t vc = voicing % 6u;
        for (int k = 0; k < 3; ++k) {
            float m = (float)omx_clampi((int)midi + (int)k_chord_3[vc][k], 36, 88);
            v->pitch_tgt[k] = m;
            if (!slide || v->stage[k] == 0u) {
                v->pitch_cur[k] = m;
                v->stage[k] = 1u;
                if (eng == OMX_ENG_KEY) { v->env[k] = 0.0f; v->ph[k] = 0.0f; }
            }
        }
        v->f_env = 1.0f;
        v->t_env = 1.0f;
    }
}

void omx_voice_trigger_step(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                            const omx_step_t *st, uint32_t step_len, bool prev_slid)
{
    if (!v || !song || !st || trk_idx >= OMX_TRACKS) return;
    const omx_trk_t *t = &song->trk[trk_idx];
    uint8_t eng = t->engine % OMX_ENG_COUNT;
    if (!(st->r_flags & OMX_RF_ON)) {
        if (eng < OMX_ENG_BEAT) omx_voice_note_off(v);
        return;
    }

    if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
        if (st->m_flags & OMX_MF_SLIDE) {
            /* BEAT ratchet roll or WOOD organic 18ms flam! */
            uint8_t gv = (eng == OMX_ENG_WOOD) ? (uint8_t)(st->gate / 2u) : st->gate;
            trigger_perc_now(v, eng, song->root, (uint8_t)(st->r_flags & ~OMX_RF_ACCENT), gv, st->degree);
            v->pend_rem  = (eng == OMX_ENG_WOOD) ? (uint32_t)(v->sr * 0.019f) : (step_len / 2u);
            v->pend_mask = st->r_flags;
            v->pend_vel  = st->gate;
            v->pend_deg  = (uint8_t)omx_clampi(st->degree, 0, 7);
            v->pend_mf   = st->m_flags;
        } else {
            trigger_perc_now(v, eng, song->root, st->r_flags, st->gate, st->degree);
        }
    } else {
        uint8_t midi = omx_step_to_midi(song, trk_idx, st);
        bool acc = (st->r_flags & OMX_RF_ACCENT) != 0u;
        bool tie = (st->r_flags & OMX_RF_TIE) != 0u;
        uint8_t vc = (uint8_t)((st->m_flags >> 1) & 7u);
        if (tie && v->stage[0] > 0u) return; /* Sustain smoothly across tied steps! */
        trigger_melodic_now(v, eng, midi, vc, acc, prev_slid);
    }
}

void omx_voice_live_key(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                        uint8_t key_id, int8_t rec_oct, bool pressed, uint32_t step_len)
{
    if (!v || !song || trk_idx >= OMX_TRACKS || key_id >= 27u) return;
    const omx_trk_t *t = &song->trk[trk_idx];
    uint8_t eng = t->engine % OMX_ENG_COUNT;
    if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
        if (!pressed) return;
        uint8_t mask = (uint8_t)((1u << (key_id % 6u)) | (key_id >= 12u ? OMX_RF_ACCENT : 0u));
        omx_step_t tmp = { .r_flags = mask, .gate = 112u, .degree = (int8_t)(key_id % 8u), .m_flags = (key_id >= 18u ? OMX_MF_SLIDE : 0u) };
        omx_voice_trigger_step(v, song, trk_idx, &tmp, step_len, false);
    } else {
        if (!pressed) { omx_voice_note_off(v); return; }
        int base = (eng == OMX_ENG_SUB) ? 33 : 48;
        uint8_t midi = (uint8_t)omx_clampi(base + (int)key_id + (int)rec_oct * 12, 24, 90);
        trigger_melodic_now(v, eng, midi, 2u, false, false);
    }
}

void omx_voice_render(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                      float *out_l, float *out_r, uint32_t n)
{
    if (!v || !song || !out_l || !out_r || n == 0u || trk_idx >= OMX_TRACKS) return;
    const omx_trk_t *t = &song->trk[trk_idx];
    const uint8_t eng  = t->engine % OMX_ENG_COUNT;
    const float tone_n = (float)t->tone * 0.01f;
    const float dec_n  = (float)t->decay * 0.01f;
    const float tune_m = omx_exp2((float)omx_clampi(song->p[AP_TUNE], -12, 12) * (1.0f / 12.0f));
    const float pan_l  = 0.5f - (float)omx_clampi(t->pan, -50, 50) * 0.0085f;
    const float pan_r  = 1.0f - pan_l;

    float blk_pk = 0.0f;

    /* Envelope rates tailored per engine */
    float atk_s = (eng == OMX_ENG_PAD) ? (0.12f + dec_n * 0.65f) : ((eng == OMX_ENG_KEY) ? 0.004f : 0.003f);
    float dec_s = (eng == OMX_ENG_PAD) ? (0.85f + dec_n * 1.60f) : (0.06f + dec_n * 0.55f);
    float rel_s = (eng == OMX_ENG_PAD) ? (0.35f + dec_n * 1.40f) : (0.04f + dec_n * 0.30f);
    float sus_l = (eng == OMX_ENG_PAD) ? 0.85f : ((eng == OMX_ENG_KEY) ? 0.28f : 0.62f);
    float atk_inc = v->inv_sr / atk_s;
    float dec_c   = omx_exp2((-1.44269504f * v->inv_sr) / dec_s);
    float rel_c   = omx_exp2((-1.44269504f * v->inv_sr) / rel_s);
    float fenv_c  = omx_exp2((-1.44269504f * v->inv_sr) / (0.035f + dec_n * 0.28f));

    /* Percussion decays */
    float k_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.12f + dec_n * 0.32f));
    float p_dec = omx_exp2((-1.44269504f * v->inv_sr) / 0.018f);
    float s_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.065f + dec_n * 0.14f));
    float c_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.025f + dec_n * 0.06f));
    float h_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.024f + dec_n * 0.07f));
    float o_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.14f + dec_n * 0.28f));

    float dj_mode = 0.0f;

    for (uint32_t i = 0u; i < n; ++i) {
        if (v->pend_mask != 0u) {
            if (v->pend_rem == 0u) {
                uint8_t pm = v->pend_mask; v->pend_mask = 0u;
                trigger_perc_now(v, eng, song->root, pm, v->pend_vel, (int8_t)v->pend_deg);
            } else v->pend_rem--;
        }

        if (v->ctrl_left == 0u) {
            v->ctrl_left = OMX_CTRL_BLOCK;
            float sm = 0.18f;
            v->sm_cut += ((float)t->cutoff - v->sm_cut) * sm;
            v->sm_res += ((float)t->reso   - v->sm_res) * sm;
            float tgt_v = t->mute ? 0.0f : ((float)t->vol * 0.01f);
            v->sm_vol += (tgt_v - v->sm_vol) * 0.12f;
            v->ui_accent *= 0.90f;

            /* Slow morph LFOs for PAD & Vibrato for LEAD */
            float dtc = (float)OMX_CTRL_BLOCK * v->inv_sr;
            v->lfo_ph[0] += (0.14f + tone_n * 0.45f) * dtc; if (v->lfo_ph[0] >= 1.0f) { v->lfo_ph[0] -= 1.0f; v->lfo_rnd[0] = omx_rng_f(&v->rng); }
            v->lfo_ph[1] += (0.09f + tone_n * 0.27f) * dtc; if (v->lfo_ph[1] >= 1.0f) { v->lfo_ph[1] -= 1.0f; v->lfo_rnd[1] = omx_rng_f(&v->rng); }
            v->vib_ph    += 5.4f * dtc; if (v->vib_ph >= 1.0f) v->vib_ph -= 1.0f;

            if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
                if (v->sm_cut < 46.0f) {
                    dj_mode = -1.0f;
                    float fc = 260.0f * omx_exp2((v->sm_cut / 46.0f) * 5.8f);
                    omx_svf_set_g(&v->svf_l, omx_g_of(fc, v->inv_sr), 1.1f);
                    omx_svf_set_g(&v->svf_r, omx_g_of(fc, v->inv_sr), 1.1f);
                } else if (v->sm_cut > 54.0f) {
                    dj_mode = 1.0f;
                    float fc = 120.0f * omx_exp2(((v->sm_cut - 54.0f) / 46.0f) * 5.4f);
                    omx_svf_set_g(&v->svf_l, omx_g_of(fc, v->inv_sr), 1.1f);
                    omx_svf_set_g(&v->svf_r, omx_g_of(fc, v->inv_sr), 1.1f);
                } else dj_mode = 0.0f;
            } else {
                float cn = v->sm_cut * 0.01f;
                float rn = v->sm_res * 0.01f;
                float mod = (eng == OMX_ENG_PAD) ? (0.18f * omx_sin_phase(v->lfo_ph[0]))
                                                 : (v->f_env * (0.45f + v->acc_env * 0.35f));
                float eff = omx_clampf(cn + mod, 0.04f, 0.98f);
                float fc  = ((eng == OMX_ENG_SUB) ? 95.0f : 180.0f) * omx_exp2(eff * 6.2f);
                float kq  = 1.85f - rn * 1.62f;
                omx_svf_set_g(&v->svf_l, omx_g_of(fc, v->inv_sr), kq);
                omx_svf_set_g(&v->svf_r, omx_g_of(fc * 1.04f, v->inv_sr), kq);
            }
        }
        v->ctrl_left--;

        float sl = 0.0f, sr_o = 0.0f;

        if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
            float wn = omx_rng_f(&v->rng) * 2.0f - 1.0f;
            float res_wt = 0.72f + (v->sm_res * 0.0065f);

            /* Piece 0: Kick (BEAT) or Surdo/Djembe (WOOD) */
            if (v->d_env[0] > 0.0005f) {
                float f0 = ((eng == OMX_ENG_BEAT) ? (48.0f + tone_n * 18.0f) : (64.0f + tone_n * 24.0f)) * tune_m;
                float fn = f0 * (1.0f + v->d_penv[0] * ((eng == OMX_ENG_BEAT) ? 2.6f : 1.15f));
                v->d_ph[0] += fn * v->inv_sr; if (v->d_ph[0] >= 1.0f) v->d_ph[0] -= 1.0f;
                float sig = omx_sin_phase(v->d_ph[0]);
                if (eng == OMX_ENG_WOOD) {
                    v->d_ph[3] += (fn * 1.593f) * v->inv_sr; if (v->d_ph[3] >= 1.0f) v->d_ph[3] -= 1.0f;
                    sig += 0.25f * omx_sin_phase(v->d_ph[3]) * v->d_penv[0];
                }
                float k = omx_tanh((sig + wn * v->d_penv[0] * 0.22f) * 1.35f) * v->d_env[0] * v->d_vel[0] * res_wt;
                sl += k; sr_o += k;
                v->d_env[0] *= k_dec; v->d_penv[0] *= p_dec;
            }
            /* Piece 1: Snare (BEAT) or Conga Slap (WOOD) */
            if (v->d_env[1] > 0.0005f) {
                float f1 = ((eng == OMX_ENG_BEAT) ? 185.0f : (225.0f + tone_n * 90.0f)) * tune_m;
                v->d_ph[1] += f1 * (1.0f + v->d_penv[1] * 0.55f) * v->inv_sr; if (v->d_ph[1] >= 1.0f) v->d_ph[1] -= 1.0f;
                omx_svf_run(&v->bp_sn, wn);
                float sn = (0.55f * omx_sin_phase(v->d_ph[1]) + ((eng == OMX_ENG_BEAT) ? 0.65f : 0.28f) * v->bp_sn.bp)
                         * v->d_env[1] * v->d_vel[1] * 0.78f;
                sl += sn * 0.56f; sr_o += sn * 0.44f;
                v->d_env[1] *= s_dec; v->d_penv[1] *= p_dec;
            }
            /* Piece 2: Clap (BEAT) or Rosewood Clave (WOOD) */
            if (v->d_env[2] > 0.0005f) {
                float cl = 0.0f;
                if (eng == OMX_ENG_WOOD) {
                    float fcl = (2050.0f + tone_n * 620.0f) * tune_m;
                    v->d_ph[2] += fcl * v->inv_sr; if (v->d_ph[2] >= 1.0f) v->d_ph[2] -= 1.0f;
                    cl = omx_sin_phase(v->d_ph[2]) * v->d_env[2] * v->d_vel[2] * 0.65f;
                } else {
                    omx_svf_run(&v->bp_sn, wn);
                    cl = v->bp_sn.bp * v->d_env[2] * v->d_vel[2] * 0.72f;
                }
                sl += cl * 0.40f; sr_o += cl * 0.60f;
                v->d_env[2] *= c_dec;
            }
            /* Piece 3: CH (BEAT) or Tuned Marimba-Log (WOOD) */
            if (v->d_env[3] > 0.0005f) {
                if (eng == OMX_ENG_WOOD) {
                    v->d_ph[3] += (v->mar_hz * tune_m) * v->inv_sr; if (v->d_ph[3] >= 1.0f) v->d_ph[3] -= 1.0f;
                    float ma = omx_sin_phase(v->d_ph[3]) * v->d_env[3] * v->d_vel[3] * 0.72f;
                    sl += ma * 0.58f; sr_o += ma * 0.42f;
                    v->d_env[3] *= s_dec;
                } else {
                    omx_svf_run(&v->bp_hat, wn);
                    float ch = v->bp_hat.bp * v->d_env[3] * v->d_vel[3] * 0.54f;
                    sl += ch * 0.38f; sr_o += ch * 0.62f;
                    v->d_env[3] *= h_dec;
                }
            }
            /* Piece 4: OH (BEAT) or Shekere Shaker (WOOD) */
            if (v->d_env[4] > 0.0005f) {
                omx_svf_run(&v->bp_hat, wn);
                float oh = v->bp_hat.bp * v->d_env[4] * v->d_vel[4] * 0.48f;
                sl += oh * 0.62f; sr_o += oh * 0.38f;
                v->d_env[4] *= (eng == OMX_ENG_BEAT) ? o_dec : h_dec;
            }
            /* Piece 5: Ride/Cowbell (BEAT) or Agogo Bell (WOOD) */
            if (v->d_env[5] > 0.0005f) {
                float fa = ((eng == OMX_ENG_WOOD) ? 840.0f : 560.0f) * tune_m;
                v->d_ph[5] += fa * v->inv_sr; if (v->d_ph[5] >= 1.0f) v->d_ph[5] -= 1.0f;
                v->d_ph[4] += (fa * 1.505f) * v->inv_sr; if (v->d_ph[4] >= 1.0f) v->d_ph[4] -= 1.0f;
                float rd = (0.58f * omx_sin_phase(v->d_ph[5]) + 0.42f * omx_sin_phase(v->d_ph[4]))
                         * v->d_env[5] * v->d_vel[5] * 0.46f;
                sl += rd * 0.65f; sr_o += rd * 0.35f;
                v->d_env[5] *= o_dec;
            }

            if (dj_mode < -0.5f) {
                omx_svf_run(&v->svf_l, sl); sl = v->svf_l.lp;
                omx_svf_run(&v->svf_r, sr_o); sr_o = v->svf_r.lp;
            } else if (dj_mode > 0.5f) {
                omx_svf_run(&v->svf_l, sl); sl = v->svf_l.hp;
                omx_svf_run(&v->svf_r, sr_o); sr_o = v->svf_r.hp;
            }
        } else {
            /* Melodic / Polyphonic Engines: SUB, PAD, LEAD, KEY */
            v->f_env *= fenv_c;
            v->t_env *= omx_exp2((-1.44269504f * v->inv_sr) / 0.032f);
            int nv = (eng == OMX_ENG_SUB || eng == OMX_ENG_LEAD) ? 1 : 3;

            for (int k = 0; k < nv; ++k) {
                if (v->stage[k] == 0u) continue;
                if (v->stage[k] == 1u) {
                    v->env[k] += atk_inc;
                    if (v->env[k] >= 1.0f) { v->env[k] = 1.0f; v->stage[k] = 2u; }
                } else if (v->stage[k] == 2u) {
                    v->env[k] = sus_l + (v->env[k] - sus_l) * dec_c;
                    if (omx_absf(v->env[k] - sus_l) < 0.002f) v->stage[k] = 3u;
                } else if (v->stage[k] == 3u) {
                    v->env[k] += (sus_l - v->env[k]) * 0.002f;
                } else {
                    v->env[k] *= rel_c;
                    if (v->env[k] < 0.0004f) { v->env[k] = 0.0f; v->stage[k] = 0u; continue; }
                }

                v->pitch_cur[k] += (v->pitch_tgt[k] - v->pitch_cur[k]) * 0.0022f;
                float vib = (eng == OMX_ENG_LEAD) ? (omx_sin_phase(v->vib_ph) * 0.18f * tone_n) : 0.0f;
                float hz  = omx_midi_hz(v->pitch_cur[k] + vib) * tune_m;
                float inc = hz * v->inv_sr; if (inc > 0.45f) inc = 0.45f;
                v->ph[k] += inc; if (v->ph[k] >= 1.0f) v->ph[k] -= 1.0f;
                float det = (k & 1) ? 1.0055f : 0.9945f;
                v->ph2[k] += inc * det; if (v->ph2[k] >= 1.0f) v->ph2[k] -= 1.0f;

                float s = 0.0f;
                if (eng == OMX_ENG_SUB) {
                    float saw = 2.0f * v->ph[0] - 1.0f - omx_polyblep(v->ph[0], inc);
                    float sqr = (v->ph[0] < 0.5f ? 1.0f : -1.0f) + omx_polyblep(v->ph[0], inc)
                              - omx_polyblep(v->ph[0] >= 0.5f ? v->ph[0] - 0.5f : v->ph[0] + 0.5f, inc);
                    /* Missing-fundamental harmonic body so 303 bass punches on FM-1 speaker! */
                    float sub2 = 0.25f * omx_sin_phase(v->ph2[0]);
                    s = (saw * (1.0f - tone_n) + sqr * tone_n + sub2) * 0.92f;
                } else if (eng == OMX_ENG_LEAD) {
                    float saw = 2.0f * v->ph[0] - 1.0f - omx_polyblep(v->ph[0], inc);
                    v->ph_m[0] += inc * (1.5f + tone_n * 2.5f);
                    if (v->ph_m[0] >= 1.0f) v->ph_m[0] -= (float)(int)v->ph_m[0];
                    float fm = omx_sin_phase(v->ph_m[0]) * (0.25f + tone_n * 0.55f);
                    float sync = 2.0f * v->ph2[0] - 1.0f;
                    s = (0.58f * saw + 0.28f * sync + 0.30f * fm) * 0.85f;
                } else if (eng == OMX_ENG_PAD) {
                    float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                    float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                    v->ph_m[k] += inc * 2.0f; if (v->ph_m[k] >= 1.0f) v->ph_m[k] -= 1.0f;
                    float glass = omx_sin_phase(v->ph_m[k]) * (0.35f + 0.55f * omx_sin_phase(v->lfo_ph[1]));
                    s = (0.45f * (saw1 + saw2) * (1.0f - tone_n * 0.45f) + glass * (0.35f + tone_n * 0.55f)) * 0.56f;
                } else {
                    /* OMX_ENG_KEY: DX7 Rhodes -> 90s House Piano -> Dub Stab */
                    v->ph_m[k] += inc * ((tone_n < 0.4f) ? 7.0f : 3.0f);
                    if (v->ph_m[k] >= 1.0f) v->ph_m[k] -= (float)(int)v->ph_m[k];
                    if (tone_n < 0.65f) {
                        float cp = v->ph[k] + omx_sin_phase(v->ph_m[k]) * (0.14f + 0.45f * v->t_env) * 0.22f;
                        cp -= (float)(int)cp; if (cp < 0.0f) cp += 1.0f;
                        s = omx_sin_phase(cp) * 0.64f;
                    } else {
                        float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                        float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                        s = 0.36f * (saw1 + saw2);
                    }
                }
                float vo = s * v->env[k];
                float pl = (nv == 1) ? 0.5f : ((k == 0) ? 0.5f : ((k == 1) ? 0.68f : 0.32f));
                sl += vo * pl; sr_o += vo * (1.0f - pl);
            }

            sl   = omx_tanh(sl   * (1.15f + v->acc_env * 0.45f));
            sr_o = omx_tanh(sr_o * (1.15f + v->acc_env * 0.45f));
            omx_svf_run(&v->svf_l, sl);   sl   = v->svf_l.lp * 1.35f;
            omx_svf_run(&v->svf_r, sr_o); sr_o = v->svf_r.lp * 1.35f;
        }

        float yl = sl   * v->sm_vol * pan_l * 1.45f;
        float yr = sr_o * v->sm_vol * pan_r * 1.45f;
        out_l[i] = yl;
        out_r[i] = yr;

        float a = omx_absf(yl); float b = omx_absf(yr); if (b > a) a = b;
        if (a > blk_pk) blk_pk = a;
    }
    v->vu = v->vu * 0.72f + omx_clampf(blk_pk, 0.0f, 1.0f) * 0.28f;
}
