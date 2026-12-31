/* OMNIMATRIX v2.0.0 - 6-in-1 Hybrid D-50/M1 ROM + 128-Frame Wavetable Track Voice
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
    for (int i = 0; i < 6; ++i) v->rom_id[i] = 0xFFu;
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

static inline float eval_rom_slot(omx_voice_t *v, uint8_t slot)
{
    uint8_t rid = v->rom_id[slot];
    if (rid == 0xFFu) return 0.0f;
    const omx_rom_sample_t *s = (rid & 0x80u)
        ? &omx_rom_oneshots[(rid & 0x7Fu) % OMX_OS_COUNT]
        : &omx_rom_transients[(rid & 0x7Fu) % OMX_TR_COUNT];
    float pos = v->rom_pos[slot];
    if ((uint32_t)pos + 1u >= s->len) {
        v->rom_id[slot] = 0xFFu;
        return 0.0f;
    }
    float out = omx_rom_sample_at(s, pos);
    v->rom_pos[slot] = pos + v->rom_rate[slot];
    return out;
}

static void arm_rom_slot(omx_voice_t *v, uint8_t slot, uint8_t rid, float pitch_ratio)
{
    v->rom_id[slot]   = rid;
    v->rom_pos[slot]  = 0.0f;
    v->rom_rate[slot] = (OMX_ROM_SR * v->inv_sr) * omx_clampf(pitch_ratio, 0.35f, 2.85f);
}

static void trigger_perc_now(omx_voice_t *v, const omx_trk_t *t, uint8_t root,
                             float tune_m, uint8_t mask, uint8_t vel_u8, int8_t deg)
{
    uint8_t eng = t->engine % OMX_ENG_COUNT;
    uint8_t rmode = OMX_ROM_CFG_MODE(t->rom_cfg);
    uint8_t kit_sel = (uint8_t)(t->tone / 34u); /* 0=Linn, 1=SP-1200, 2=60s Break */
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
        if (eng == OMX_ENG_BEAT && b == 3u) {
            v->d_env[4] *= 0.12f;
            if (v->rom_id[4] != 0xFFu) v->rom_id[4] = 0xFFu; /* Hat choke cuts ROM open hat cleanly! */
        }
        if (eng == OMX_ENG_WOOD && b == 3u) {
            uint8_t r = (root >= 48u && root <= 62u) ? root : 52u;
            v->mar_hz = omx_midi_hz((float)(r + k_penta[omx_clampi(deg, 0, 7)]));
        }

        /* Arm Hybrid D-50/M1 Transient or Vintage Classic One-Shot in XIP ROM */
        if (rmode == OMX_ROM_SYNTH) {
            v->rom_id[b] = 0xFFu;
        } else if (eng == OMX_ENG_BEAT) {
            if (rmode == OMX_ROM_VINTAGE) {
                static const uint8_t k_vk[3] = { 0x80u | 0u, 0x80u | 3u, 0x80u | 5u }; /* Linn / SP12 / Break Kick */
                static const uint8_t k_vs[3] = { 0x80u | 1u, 0x80u | 4u, 0x80u | 6u }; /* Linn / SP12 / Break Snare */
                uint8_t rid = (b == 0u) ? k_vk[kit_sel % 3u]
                            : (b == 1u) ? k_vs[kit_sel % 3u]
                            : (b == 2u) ? (0x80u | 2u) /* DMX Clap */
                            : (b == 3u) ? 3u           /* Crisp Bronze Hat */
                            : (b == 4u) ? (0x80u | 7u) /* 909 Open Hat */
                                        : (0x80u | 8u);/* 909 Ride */
                arm_rom_slot(v, b, rid, tune_m * (0.92f + (float)t->tone * 0.0018f));
            } else {
                /* OMX_ROM_HYBRID: Real acoustic/electro transient attack + full DSP body */
                uint8_t rid = (b == 0u) ? 15u /* Analog beater click */
                            : (b == 1u) ? ((t->tone < 58u) ? 0u : 1u) /* Ac Snare / Maple Rimshot */
                            : (b == 2u) ? 2u  /* Multi-hand Studio Clap */
                            : (b == 3u) ? 3u  /* Crisp Bronze Hat */
                            : (b == 4u) ? 5u  /* Crash/OH Splash */
                                        : 4u; /* Ride Bell Stick Ping */
                arm_rom_slot(v, b, rid, tune_m);
            }
        } else {
            /* OMX_ENG_WOOD: Real Goat-Skin / Slap / Jacaranda Clave / Rosewood Mallet / Cabasa */
            if (b == 0u)      arm_rom_slot(v, 0u, 7u, tune_m); /* Djembe bass palm */
            else if (b == 1u) arm_rom_slot(v, 1u, (t->tone < 55u) ? 6u : 8u, tune_m); /* Conga Slap / Darbuka Tek */
            else if (b == 2u) arm_rom_slot(v, 2u, 9u, tune_m); /* Jacaranda Rosewood Clave */
            else if (b == 3u) arm_rom_slot(v, 3u, 12u, (v->mar_hz * tune_m) * (1.0f / 261.6256f)); /* Pitched Marimba Mallet! */
            else if (b == 4u) arm_rom_slot(v, 4u, (rmode == OMX_ROM_VINTAGE) ? (0x80u | 9u) : 3u, tune_m); /* Cabasa */
            else              arm_rom_slot(v, 5u, 4u, tune_m * 1.32f); /* Agogo bell transient */
        }
    }
}

static void trigger_melodic_now(omx_voice_t *v, const omx_trk_t *t, float tune_m,
                                uint8_t midi, uint8_t voicing, bool acc, bool slide)
{
    uint8_t eng = t->engine % OMX_ENG_COUNT;
    uint8_t rmode = OMX_ROM_CFG_MODE(t->rom_cfg);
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
            if (rmode != OMX_ROM_SYNTH) {
                float pr = (omx_midi_hz((float)midi) * tune_m) * (1.0f / 261.6256f);
                if (eng == OMX_ENG_LEAD) arm_rom_slot(v, 0u, 14u, pr); /* CS-80 Brass Lip Chiff */
                else if (acc)            arm_rom_slot(v, 0u, 15u, 1.0f); /* Punchy acid beater click */
            }
        }
        v->stage[1] = 0u; v->stage[2] = 0u;
    } else {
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
        /* Roland D-50 / Korg M1 Linear Arithmetic Hammer/Tine/Reed/Chiff Transient on Chord Attack! */
        if (!slide && rmode != OMX_ROM_SYNTH) {
            float pr = (omx_midi_hz((float)midi) * tune_m) * (1.0f / 261.6256f);
            if (eng == OMX_ENG_KEY) {
                static const uint8_t k_key_tr[4] = { 11u, 10u, 13u, 12u }; /* Rhodes Tine / Piano Hammer / Wurli / Marimba */
                arm_rom_slot(v, 0u, k_key_tr[(t->tone / 26u) & 3u], pr);
            } else if (rmode == OMX_ROM_VINTAGE) {
                arm_rom_slot(v, 0u, 14u, pr * 0.5f); /* Gentle breath chiff on Vintage Pad */
            }
        }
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
    float tune_m = omx_exp2((float)omx_clampi(song->p[AP_TUNE], -12, 12) * (1.0f / 12.0f));

    if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
        if (st->m_flags & OMX_MF_SLIDE) {
            uint8_t gv = (eng == OMX_ENG_WOOD) ? (uint8_t)(st->gate / 2u) : st->gate;
            trigger_perc_now(v, t, song->root, tune_m, (uint8_t)(st->r_flags & ~OMX_RF_ACCENT), gv, st->degree);
            v->pend_rem  = (eng == OMX_ENG_WOOD) ? (uint32_t)(v->sr * 0.019f) : (step_len / 2u);
            v->pend_mask = st->r_flags;
            v->pend_vel  = st->gate;
            v->pend_deg  = (uint8_t)omx_clampi(st->degree, 0, 7);
            v->pend_mf   = st->m_flags;
        } else {
            trigger_perc_now(v, t, song->root, tune_m, st->r_flags, st->gate, st->degree);
        }
    } else {
        uint8_t midi = omx_step_to_midi(song, trk_idx, st);
        bool acc = (st->r_flags & OMX_RF_ACCENT) != 0u;
        bool tie = (st->r_flags & OMX_RF_TIE) != 0u;
        uint8_t vc = (uint8_t)((st->m_flags >> 1) & 7u);
        if (tie && v->stage[0] > 0u) return;
        trigger_melodic_now(v, t, tune_m, midi, vc, acc, prev_slid);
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
        float tune_m = omx_exp2((float)omx_clampi(song->p[AP_TUNE], -12, 12) * (1.0f / 12.0f));
        trigger_melodic_now(v, t, tune_m, midi, 2u, false, false);
    }
}

void omx_voice_render(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                      float *out_l, float *out_r, uint32_t n)
{
    if (!v || !song || !out_l || !out_r || n == 0u || trk_idx >= OMX_TRACKS) return;
    const omx_trk_t *t = &song->trk[trk_idx];
    const uint8_t eng   = t->engine % OMX_ENG_COUNT;
    const uint8_t rmode = OMX_ROM_CFG_MODE(t->rom_cfg);
    const uint8_t wbank = OMX_ROM_CFG_BANK(t->rom_cfg);
    const float tone_n  = (float)t->tone * 0.01f;
    const float dec_n   = (float)t->decay * 0.01f;
    const float tune_m  = omx_exp2((float)omx_clampi(song->p[AP_TUNE], -12, 12) * (1.0f / 12.0f));
    const float pan_l   = 0.5f - (float)omx_clampi(t->pan, -50, 50) * 0.0085f;
    const float pan_r   = 1.0f - pan_l;

    float blk_pk = 0.0f;

    float atk_s = (eng == OMX_ENG_PAD) ? (0.12f + dec_n * 0.65f) : ((eng == OMX_ENG_KEY) ? 0.0035f : 0.003f);
    float dec_s = (eng == OMX_ENG_PAD) ? (0.85f + dec_n * 1.60f) : (0.06f + dec_n * 0.55f);
    float rel_s = (eng == OMX_ENG_PAD) ? (0.35f + dec_n * 1.40f) : (0.04f + dec_n * 0.30f);
    float sus_l = (eng == OMX_ENG_PAD) ? 0.85f : ((eng == OMX_ENG_KEY) ? 0.28f : 0.62f);
    float atk_inc = v->inv_sr / atk_s;
    float dec_c   = omx_exp2((-1.44269504f * v->inv_sr) / dec_s);
    float rel_c   = omx_exp2((-1.44269504f * v->inv_sr) / rel_s);
    float fenv_c  = omx_exp2((-1.44269504f * v->inv_sr) / (0.035f + dec_n * 0.28f));

    float k_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.12f + dec_n * 0.32f));
    float p_dec = omx_exp2((-1.44269504f * v->inv_sr) / 0.018f);
    float s_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.065f + dec_n * 0.14f));
    float c_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.025f + dec_n * 0.06f));
    float h_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.024f + dec_n * 0.07f));
    float o_dec = omx_exp2((-1.44269504f * v->inv_sr) / (0.14f + dec_n * 0.28f));

    float dj_mode = 0.0f;
    const float syn_mix = (rmode == OMX_ROM_VINTAGE) ? 0.42f : ((rmode == OMX_ROM_HYBRID) ? 0.80f : 1.0f);
    const float rom_mix = (rmode == OMX_ROM_VINTAGE) ? 0.88f : ((rmode == OMX_ROM_HYBRID) ? 0.56f : 0.0f);

    for (uint32_t i = 0u; i < n; ++i) {
        if (v->pend_mask != 0u) {
            if (v->pend_rem == 0u) {
                uint8_t pm = v->pend_mask; v->pend_mask = 0u;
                trigger_perc_now(v, t, song->root, tune_m, pm, v->pend_vel, (int8_t)v->pend_deg);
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

            /* Piece 0: Kick / Surdo + ROM Transient/OneShot */
            if (v->d_env[0] > 0.0005f || v->rom_id[0] != 0xFFu) {
                float f0 = ((eng == OMX_ENG_BEAT) ? (48.0f + tone_n * 18.0f) : (64.0f + tone_n * 24.0f)) * tune_m;
                float fn = f0 * (1.0f + v->d_penv[0] * ((eng == OMX_ENG_BEAT) ? 2.6f : 1.15f));
                v->d_ph[0] += fn * v->inv_sr; if (v->d_ph[0] >= 1.0f) v->d_ph[0] -= 1.0f;
                float sig = omx_sin_phase(v->d_ph[0]);
                if (eng == OMX_ENG_WOOD) {
                    v->d_ph[3] += (fn * 1.593f) * v->inv_sr; if (v->d_ph[3] >= 1.0f) v->d_ph[3] -= 1.0f;
                    sig += 0.25f * omx_sin_phase(v->d_ph[3]) * v->d_penv[0];
                }
                float rm = eval_rom_slot(v, 0u) * rom_mix;
                float k = omx_tanh(((sig + wn * v->d_penv[0] * 0.18f) * syn_mix * v->d_env[0] + rm) * 1.32f)
                        * v->d_vel[0] * res_wt;
                sl += k; sr_o += k;
                v->d_env[0] *= k_dec; v->d_penv[0] *= p_dec;
            }
            /* Piece 1: Snare / Conga Slap + ROM Transient/OneShot */
            if (v->d_env[1] > 0.0005f || v->rom_id[1] != 0xFFu) {
                float f1 = ((eng == OMX_ENG_BEAT) ? 185.0f : (225.0f + tone_n * 90.0f)) * tune_m;
                v->d_ph[1] += f1 * (1.0f + v->d_penv[1] * 0.55f) * v->inv_sr; if (v->d_ph[1] >= 1.0f) v->d_ph[1] -= 1.0f;
                omx_svf_run(&v->bp_sn, wn);
                float rm = eval_rom_slot(v, 1u) * rom_mix;
                float sn = (((0.52f * omx_sin_phase(v->d_ph[1]) + ((eng == OMX_ENG_BEAT) ? 0.60f : 0.26f) * v->bp_sn.bp)
                            * syn_mix * v->d_env[1]) + rm) * v->d_vel[1] * 0.78f;
                sl += sn * 0.56f; sr_o += sn * 0.44f;
                v->d_env[1] *= s_dec; v->d_penv[1] *= p_dec;
            }
            /* Piece 2: Clap / Jacaranda Clave + ROM */
            if (v->d_env[2] > 0.0005f || v->rom_id[2] != 0xFFu) {
                float cl = 0.0f;
                if (eng == OMX_ENG_WOOD) {
                    float fcl = (2050.0f + tone_n * 620.0f) * tune_m;
                    v->d_ph[2] += fcl * v->inv_sr; if (v->d_ph[2] >= 1.0f) v->d_ph[2] -= 1.0f;
                    cl = omx_sin_phase(v->d_ph[2]) * v->d_env[2] * syn_mix * 0.58f;
                } else {
                    omx_svf_run(&v->bp_sn, wn);
                    cl = v->bp_sn.bp * v->d_env[2] * syn_mix * 0.62f;
                }
                cl = (cl + eval_rom_slot(v, 2u) * rom_mix * 0.75f) * v->d_vel[2];
                sl += cl * 0.40f; sr_o += cl * 0.60f;
                v->d_env[2] *= c_dec;
            }
            /* Piece 3: CH / Tuned Marimba + Pitched Mallet ROM */
            if (v->d_env[3] > 0.0005f || v->rom_id[3] != 0xFFu) {
                float rm = eval_rom_slot(v, 3u) * rom_mix;
                if (eng == OMX_ENG_WOOD) {
                    v->d_ph[3] += (v->mar_hz * tune_m) * v->inv_sr; if (v->d_ph[3] >= 1.0f) v->d_ph[3] -= 1.0f;
                    float ma = (omx_sin_phase(v->d_ph[3]) * v->d_env[3] * syn_mix * 0.68f + rm * 0.75f) * v->d_vel[3];
                    sl += ma * 0.58f; sr_o += ma * 0.42f;
                    v->d_env[3] *= s_dec;
                } else {
                    omx_svf_run(&v->bp_hat, wn);
                    float ch = (v->bp_hat.bp * v->d_env[3] * syn_mix * 0.48f + rm * 0.62f) * v->d_vel[3];
                    sl += ch * 0.38f; sr_o += ch * 0.62f;
                    v->d_env[3] *= h_dec;
                }
            }
            /* Piece 4: OH / Shekere Cabasa + ROM */
            if (v->d_env[4] > 0.0005f || v->rom_id[4] != 0xFFu) {
                omx_svf_run(&v->bp_hat, wn);
                float rm = eval_rom_slot(v, 4u) * rom_mix;
                float oh = (v->bp_hat.bp * v->d_env[4] * syn_mix * 0.42f + rm * 0.58f) * v->d_vel[4];
                sl += oh * 0.62f; sr_o += oh * 0.38f;
                v->d_env[4] *= (eng == OMX_ENG_BEAT) ? o_dec : h_dec;
            }
            /* Piece 5: Ride / Agogo Bell + Bell Stick Ping ROM */
            if (v->d_env[5] > 0.0005f || v->rom_id[5] != 0xFFu) {
                float fa = ((eng == OMX_ENG_WOOD) ? 840.0f : 560.0f) * tune_m;
                v->d_ph[5] += fa * v->inv_sr; if (v->d_ph[5] >= 1.0f) v->d_ph[5] -= 1.0f;
                v->d_ph[4] += (fa * 1.505f) * v->inv_sr; if (v->d_ph[4] >= 1.0f) v->d_ph[4] -= 1.0f;
                float rm = eval_rom_slot(v, 5u) * rom_mix;
                float rd = (((0.58f * omx_sin_phase(v->d_ph[5]) + 0.42f * omx_sin_phase(v->d_ph[4]))
                            * v->d_env[5] * syn_mix * 0.40f) + rm * 0.55f) * v->d_vel[5];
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
            /* Melodic / Polyphonic Engines: SUB, PAD, LEAD, KEY with 128-Frame ROM Wavetables + D-50/M1 Transients! */
            v->f_env *= fenv_c;
            v->t_env *= omx_exp2((-1.44269504f * v->inv_sr) / 0.032f);
            int nv = (eng == OMX_ENG_SUB || eng == OMX_ENG_LEAD) ? 1 : 3;

            float lfo0 = omx_sin_phase(v->lfo_ph[0]);
            float lfo1 = omx_sin_phase(v->lfo_ph[1]);
            float wt_morph = omx_clampf(tone_n + ((eng == OMX_ENG_PAD) ? (0.28f * lfo0 + 0.14f * lfo1)
                                                                       : (0.35f * v->f_env)), 0.0f, 1.0f);
            float wt_blend = (rmode == OMX_ROM_SYNTH) ? 0.0f : ((rmode == OMX_ROM_VINTAGE) ? 0.78f : 0.48f);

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
                    float sub2 = 0.25f * omx_sin_phase(v->ph2[0]);
                    float acid = (saw * (1.0f - tone_n) + sqr * tone_n + sub2) * 0.92f;
                    if (rmode == OMX_ROM_VINTAGE) {
                        float wt = omx_wt_eval(wbank, wt_morph, v->ph[0], hz);
                        s = acid * 0.58f + wt * 0.46f;
                    } else {
                        s = acid;
                    }
                } else if (eng == OMX_ENG_LEAD) {
                    float saw = 2.0f * v->ph[0] - 1.0f - omx_polyblep(v->ph[0], inc);
                    v->ph_m[0] += inc * (1.5f + tone_n * 2.5f);
                    if (v->ph_m[0] >= 1.0f) v->ph_m[0] -= (float)(int)v->ph_m[0];
                    float fm = omx_sin_phase(v->ph_m[0]) * (0.25f + tone_n * 0.55f);
                    float sync = 2.0f * v->ph2[0] - 1.0f;
                    float syn = (0.58f * saw + 0.28f * sync + 0.30f * fm) * 0.85f;
                    if (wt_blend > 0.01f) {
                        float wt = omx_wt_eval(wbank, wt_morph, v->ph[0], hz);
                        s = syn * (1.0f - wt_blend * 0.55f) + wt * (wt_blend * 0.68f);
                    } else s = syn;
                } else if (eng == OMX_ENG_PAD) {
                    float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                    float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                    v->ph_m[k] += inc * 2.0f; if (v->ph_m[k] >= 1.0f) v->ph_m[k] -= 1.0f;
                    float glass = omx_sin_phase(v->ph_m[k]) * (0.35f + 0.55f * lfo1);
                    float syn = (0.45f * (saw1 + saw2) * (1.0f - tone_n * 0.45f) + glass * (0.35f + tone_n * 0.55f)) * 0.56f;
                    if (wt_blend > 0.01f) {
                        float wt1 = omx_wt_eval(wbank, wt_morph, v->ph[k], hz);
                        float wt2 = omx_wt_eval((uint8_t)((wbank + 3u) & 7u), 1.0f - wt_morph, v->ph2[k], hz);
                        s = syn * (1.0f - wt_blend * 0.65f) + (wt1 * 0.38f + wt2 * 0.26f) * wt_blend;
                    } else s = syn;
                } else {
                    /* OMX_ENG_KEY: DX7 Rhodes / House Piano / Organ / Dub Stab + Wavetable Morph */
                    v->ph_m[k] += inc * ((tone_n < 0.4f) ? 7.0f : 3.0f);
                    if (v->ph_m[k] >= 1.0f) v->ph_m[k] -= (float)(int)v->ph_m[k];
                    float syn;
                    if (tone_n < 0.65f) {
                        float cp = v->ph[k] + omx_sin_phase(v->ph_m[k]) * (0.14f + 0.45f * v->t_env) * 0.22f;
                        cp -= (float)(int)cp; if (cp < 0.0f) cp += 1.0f;
                        syn = omx_sin_phase(cp) * 0.64f;
                    } else {
                        float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                        float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                        syn = 0.36f * (saw1 + saw2);
                    }
                    if (wt_blend > 0.01f) {
                        float wt = omx_wt_eval(wbank, wt_morph, v->ph[k], hz) * 0.56f;
                        s = syn * (1.0f - wt_blend * 0.55f) + wt * wt_blend;
                    } else s = syn;
                }
                float vo = s * v->env[k];
                float pl = (nv == 1) ? 0.5f : ((k == 0) ? 0.5f : ((k == 1) ? 0.68f : 0.32f));
                sl += vo * pl; sr_o += vo * (1.0f - pl);
            }

            /* Mix D-50 / M1 Real Hammer / Tine / Reed / Brass Chiff ROM Transient Attack! */
            if (v->rom_id[0] != 0xFFu) {
                float atk_rom = eval_rom_slot(v, 0u) * ((rmode == OMX_ROM_VINTAGE) ? 0.62f : 0.42f);
                sl += atk_rom * 0.54f;
                sr_o += atk_rom * 0.46f;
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
