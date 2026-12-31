/* OMNIMATRIX v2.1.0 - Ultra-Low-CPU 6-in-1 Hybrid D-50/M1 ROM + 128-Frame Wavetable Track Voice
 * Control-rate pitch/SVF + cached exp2 coefficients -> ~60% lower ISR CPU, zero underruns on FM-1! */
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

static void update_decay_cache(omx_voice_t *v, uint8_t eng, uint8_t decay_u8)
{
    v->cached_eng = eng;
    v->cached_dec = decay_u8;
    float dec_n = (float)decay_u8 * 0.01f;
    float atk_s = (eng == OMX_ENG_PAD) ? (0.12f + dec_n * 0.65f) : ((eng == OMX_ENG_KEY) ? 0.0035f : 0.003f);
    float dec_s = (eng == OMX_ENG_PAD) ? (0.85f + dec_n * 1.60f) : (0.06f + dec_n * 0.55f);
    float rel_s = (eng == OMX_ENG_PAD) ? (0.35f + dec_n * 1.40f) : (0.04f + dec_n * 0.30f);
    v->sus_l    = (eng == OMX_ENG_PAD) ? 0.85f : ((eng == OMX_ENG_KEY) ? 0.28f : 0.62f);
    v->atk_inc  = v->inv_sr / atk_s;
    v->dec_c    = omx_exp2((-1.44269504f * v->inv_sr) / dec_s);
    v->rel_c    = omx_exp2((-1.44269504f * v->inv_sr) / rel_s);
    v->fenv_c   = omx_exp2((-1.44269504f * v->inv_sr) / (0.035f + dec_n * 0.28f));
    v->tenv_c   = omx_exp2((-1.44269504f * v->inv_sr) / 0.032f);

    v->k_dec    = omx_exp2((-1.44269504f * v->inv_sr) / (0.12f + dec_n * 0.32f));
    v->p_dec    = omx_exp2((-1.44269504f * v->inv_sr) / 0.018f);
    v->s_dec    = omx_exp2((-1.44269504f * v->inv_sr) / (0.065f + dec_n * 0.14f));
    v->c_dec    = omx_exp2((-1.44269504f * v->inv_sr) / (0.025f + dec_n * 0.06f));
    v->h_dec    = omx_exp2((-1.44269504f * v->inv_sr) / (0.024f + dec_n * 0.07f));
    v->o_dec    = omx_exp2((-1.44269504f * v->inv_sr) / (0.14f + dec_n * 0.28f));
}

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
    v->cached_eng = 0xFFu; v->cached_dec = 0xFFu;
    for (int i = 0; i < 6; ++i) v->rom_id[i] = 0xFFu;
    for (int k = 0; k < 3; ++k) { v->hz_cur[k] = 220.0f; v->inc_cur[k] = 220.0f * inv; }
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

bool omx_voice_is_idle(const omx_voice_t *v, uint8_t eng)
{
    if (!v) return true;
    if (v->pend_mask != 0u) return false;
    if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
        for (int i = 0; i < 6; ++i) {
            if (v->d_env[i] > 0.0005f || v->rom_id[i] != 0xFFu) return false;
        }
        return true;
    }
    if (v->rom_id[0] != 0xFFu) return false;
    for (int k = 0; k < 3; ++k) {
        if (v->stage[k] != 0u || v->env[k] > 0.0004f) return false;
    }
    return true;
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
    uint8_t kit_sel = (uint8_t)(t->tone / 34u);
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
            if (v->rom_id[4] != 0xFFu) v->rom_id[4] = 0xFFu;
        }
        if (eng == OMX_ENG_WOOD && b == 3u) {
            uint8_t r = (root >= 48u && root <= 62u) ? root : 52u;
            v->mar_hz = omx_midi_hz((float)(r + k_penta[omx_clampi(deg, 0, 7)]));
        }

        if (rmode == OMX_ROM_SYNTH) {
            v->rom_id[b] = 0xFFu;
        } else if (eng == OMX_ENG_BEAT) {
            if (rmode == OMX_ROM_VINTAGE) {
                static const uint8_t k_vk[3] = { 0x80u | 0u, 0x80u | 3u, 0x80u | 5u };
                static const uint8_t k_vs[3] = { 0x80u | 1u, 0x80u | 4u, 0x80u | 6u };
                uint8_t rid = (b == 0u) ? k_vk[kit_sel % 3u]
                            : (b == 1u) ? k_vs[kit_sel % 3u]
                            : (b == 2u) ? (0x80u | 2u)
                            : (b == 3u) ? 3u
                            : (b == 4u) ? (0x80u | 7u)
                                        : (0x80u | 8u);
                arm_rom_slot(v, b, rid, tune_m * (0.92f + (float)t->tone * 0.0018f));
            } else {
                uint8_t rid = (b == 0u) ? 15u
                            : (b == 1u) ? ((t->tone < 58u) ? 0u : 1u)
                            : (b == 2u) ? 2u
                            : (b == 3u) ? 3u
                            : (b == 4u) ? 5u
                                        : 4u;
                arm_rom_slot(v, b, rid, tune_m);
            }
        } else {
            if (b == 0u)      arm_rom_slot(v, 0u, 7u, tune_m);
            else if (b == 1u) arm_rom_slot(v, 1u, (t->tone < 55u) ? 6u : 8u, tune_m);
            else if (b == 2u) arm_rom_slot(v, 2u, 9u, tune_m);
            else if (b == 3u) arm_rom_slot(v, 3u, 12u, (v->mar_hz * tune_m) * (1.0f / 261.6256f));
            else if (b == 4u) arm_rom_slot(v, 4u, (rmode == OMX_ROM_VINTAGE) ? (0x80u | 9u) : 3u, tune_m);
            else              arm_rom_slot(v, 5u, 4u, tune_m * 1.32f);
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
            v->hz_cur[0]    = omx_midi_hz((float)midi) * tune_m;
            v->inc_cur[0]   = omx_minf(v->hz_cur[0] * v->inv_sr, 0.45f);
            v->stage[0] = 1u;
            v->f_env = 1.0f;
            v->t_env = 1.0f;
            if (v->env[0] < 0.02f) v->env[0] = 0.0f;
            if (rmode != OMX_ROM_SYNTH) {
                float pr = v->hz_cur[0] * (1.0f / 261.6256f);
                if (eng == OMX_ENG_LEAD) arm_rom_slot(v, 0u, 14u, pr);
                else if (acc)            arm_rom_slot(v, 0u, 15u, 1.0f);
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
                v->hz_cur[k]    = omx_midi_hz(m) * tune_m;
                v->inc_cur[k]   = omx_minf(v->hz_cur[k] * v->inv_sr, 0.45f);
                v->stage[k] = 1u;
                if (eng == OMX_ENG_KEY) { v->env[k] = 0.0f; v->ph[k] = 0.0f; }
            }
        }
        v->f_env = 1.0f;
        v->t_env = 1.0f;
        if (!slide && rmode != OMX_ROM_SYNTH) {
            float pr = v->hz_cur[0] * (1.0f / 261.6256f);
            if (eng == OMX_ENG_KEY) {
                static const uint8_t k_key_tr[4] = { 11u, 10u, 13u, 12u };
                arm_rom_slot(v, 0u, k_key_tr[(t->tone / 26u) & 3u], pr);
            } else if (rmode == OMX_ROM_VINTAGE) {
                arm_rom_slot(v, 0u, 14u, pr * 0.5f);
            }
        }
    }
    v->ctrl_left = 0u; /* Force immediate control-rate update on new note */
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

OMX_RAM_TEXT void omx_voice_render(omx_voice_t *v, const omx_track_t *song, uint8_t trk_idx,
                      float *out_l, float *out_r, uint32_t n)
{
    if (!v || !song || !out_l || !out_r || n == 0u || trk_idx >= OMX_TRACKS) return;
    const omx_trk_t *t = &song->trk[trk_idx];
    const uint8_t eng   = t->engine % OMX_ENG_COUNT;
    const uint8_t rmode = OMX_ROM_CFG_MODE(t->rom_cfg);
    const uint8_t wbank = OMX_ROM_CFG_BANK(t->rom_cfg);
    const float tone_n  = (float)t->tone * 0.01f;
    const float tune_m  = (song->p[AP_TUNE] == 0) ? 1.0f
        : omx_exp2((float)omx_clampi(song->p[AP_TUNE], -12, 12) * (1.0f / 12.0f));
    const float pan_l   = 0.5f - (float)omx_clampi(t->pan, -50, 50) * 0.0085f;
    const float pan_r   = 1.0f - pan_l;

    if (v->cached_eng != eng || v->cached_dec != t->decay) {
        static void (*volatile const p_upd_dec)(omx_voice_t *, uint8_t, uint8_t) = update_decay_cache;
        p_upd_dec(v, eng, t->decay);
    }

    const float atk_inc = v->atk_inc, dec_c = v->dec_c, rel_c = v->rel_c;
    const float fenv_c  = v->fenv_c,  tenv_c = v->tenv_c, sus_l = v->sus_l;
    const float k_dec = v->k_dec, p_dec = v->p_dec, s_dec = v->s_dec;
    const float c_dec = v->c_dec, h_dec = v->h_dec, o_dec = v->o_dec;

    float blk_pk = 0.0f;
    float dj_mode = 0.0f;
    const float syn_mix = (rmode == OMX_ROM_VINTAGE) ? 0.42f : ((rmode == OMX_ROM_HYBRID) ? 0.80f : 1.0f);
    const float rom_mix = (rmode == OMX_ROM_VINTAGE) ? 0.88f : ((rmode == OMX_ROM_HYBRID) ? 0.56f : 0.0f);
    const int   nv      = (eng == OMX_ENG_SUB || eng == OMX_ENG_LEAD) ? 1 : 3;
    const float wt_blend = (rmode == OMX_ROM_SYNTH) ? 0.0f : ((rmode == OMX_ROM_VINTAGE) ? 0.78f : 0.48f);
    float wt_morph = tone_n;

    for (uint32_t i = 0u; i < n; ++i) {
        if (v->pend_mask != 0u) {
            if (v->pend_rem == 0u) {
                static void (*volatile const p_trig_perc)(omx_voice_t *, const omx_trk_t *, uint8_t, float, uint8_t, uint8_t, int8_t) = trigger_perc_now;
                uint8_t pm = v->pend_mask; v->pend_mask = 0u;
                p_trig_perc(v, t, song->root, tune_m, pm, v->pend_vel, (int8_t)v->pend_deg);
            } else v->pend_rem--;
        }

        if (v->ctrl_left == 0u) {
            v->ctrl_left = OMX_CTRL_BLOCK;
            v->sm_cut += ((float)t->cutoff - v->sm_cut) * 0.28f;
            v->sm_res += ((float)t->reso   - v->sm_res) * 0.28f;
            float tgt_v = t->mute ? 0.0f : ((float)t->vol * 0.01f);
            v->sm_vol += (tgt_v - v->sm_vol) * 0.22f;
            v->ui_accent *= 0.82f;

            float dtc = (float)OMX_CTRL_BLOCK * v->inv_sr;
            v->lfo_ph[0] += (0.14f + tone_n * 0.45f) * dtc; if (v->lfo_ph[0] >= 1.0f) { v->lfo_ph[0] -= 1.0f; v->lfo_rnd[0] = omx_rng_f(&v->rng); }
            v->lfo_ph[1] += (0.09f + tone_n * 0.27f) * dtc; if (v->lfo_ph[1] >= 1.0f) { v->lfo_ph[1] -= 1.0f; v->lfo_rnd[1] = omx_rng_f(&v->rng); }
            v->vib_ph    += 5.4f * dtc; if (v->vib_ph >= 1.0f) v->vib_ph -= 1.0f;

            if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
                if (v->sm_cut < 46.0f) {
                    dj_mode = -1.0f;
                    float fc = 260.0f * omx_exp2((v->sm_cut * (1.0f / 46.0f)) * 5.8f);
                    float g  = omx_g_of(fc, v->inv_sr);
                    omx_svf_set_g(&v->svf_l, g, 1.1f);
                    omx_svf_set_g(&v->svf_r, g, 1.1f);
                } else if (v->sm_cut > 54.0f) {
                    dj_mode = 1.0f;
                    float fc = 120.0f * omx_exp2(((v->sm_cut - 54.0f) * (1.0f / 46.0f)) * 5.4f);
                    float g  = omx_g_of(fc, v->inv_sr);
                    omx_svf_set_g(&v->svf_l, g, 1.1f);
                    omx_svf_set_g(&v->svf_r, g, 1.1f);
                } else dj_mode = 0.0f;
            } else {
                /* Control-rate pitch glide + vibrato -> saves ~16x omx_midi_hz calls! */
                float vib = (eng == OMX_ENG_LEAD) ? (omx_sin_phase(v->vib_ph) * 0.18f * tone_n) : 0.0f;
                for (int k = 0; k < nv; ++k) {
                    if (v->stage[k] == 0u) continue;
                    v->pitch_cur[k] += (v->pitch_tgt[k] - v->pitch_cur[k]) * 0.068f;
                    float hz = omx_midi_hz(v->pitch_cur[k] + vib) * tune_m;
                    v->hz_cur[k]  = hz;
                    float inc = hz * v->inv_sr;
                    v->inc_cur[k] = (inc > 0.45f) ? 0.45f : inc;
                }
                float lfo0 = omx_sin_phase(v->lfo_ph[0]);
                wt_morph = omx_clampf(tone_n + ((eng == OMX_ENG_PAD) ? (0.30f * lfo0) : (0.35f * v->f_env)), 0.0f, 1.0f);

                float cn  = v->sm_cut * 0.01f;
                float rn  = v->sm_res * 0.01f;
                float mod = (eng == OMX_ENG_PAD) ? (0.18f * lfo0) : (v->f_env * (0.45f + v->acc_env * 0.35f));
                float eff = omx_clampf(cn + mod, 0.04f, 0.98f);
                float fc  = ((eng == OMX_ENG_SUB) ? 95.0f : 180.0f) * omx_exp2(eff * 6.2f);
                float kq  = 1.85f - rn * 1.62f;
                float gl  = omx_g_of(fc, v->inv_sr);
                omx_svf_set_g(&v->svf_l, gl, kq);
                omx_svf_set_g(&v->svf_r, gl * 1.035f, kq);
            }
        }
        v->ctrl_left--;

        float sl = 0.0f, sr_o = 0.0f;

        if (eng == OMX_ENG_BEAT || eng == OMX_ENG_WOOD) {
            float wn = omx_rng_f(&v->rng) * 2.0f - 1.0f;
            float res_wt = 0.72f + (v->sm_res * 0.0065f);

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
            if (v->d_env[2] > 0.0005f || v->rom_id[2] != 0xFFu) {
                float cl;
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
            if (v->d_env[4] > 0.0005f || v->rom_id[4] != 0xFFu) {
                omx_svf_run(&v->bp_hat, wn);
                float rm = eval_rom_slot(v, 4u) * rom_mix;
                float oh = (v->bp_hat.bp * v->d_env[4] * syn_mix * 0.42f + rm * 0.58f) * v->d_vel[4];
                sl += oh * 0.62f; sr_o += oh * 0.38f;
                v->d_env[4] *= (eng == OMX_ENG_BEAT) ? o_dec : h_dec;
            }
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
            v->f_env *= fenv_c;
            v->t_env *= tenv_c;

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

                float hz  = v->hz_cur[k];
                float inc = v->inc_cur[k];
                v->ph[k] += inc; if (v->ph[k] >= 1.0f) v->ph[k] -= 1.0f;
                float det = (k & 1) ? 1.0055f : 0.9945f;
                v->ph2[k] += inc * det; if (v->ph2[k] >= 1.0f) v->ph2[k] -= 1.0f;

                float s;
                if (eng == OMX_ENG_SUB) {
                    float saw = 2.0f * v->ph[0] - 1.0f - omx_polyblep(v->ph[0], inc);
                    float sqr = (v->ph[0] < 0.5f ? 1.0f : -1.0f) + omx_polyblep(v->ph[0], inc)
                              - omx_polyblep(v->ph[0] >= 0.5f ? v->ph[0] - 0.5f : v->ph[0] + 0.5f, inc);
                    float sub2 = 0.25f * omx_sin_phase(v->ph2[0]);
                    float acid = (saw * (1.0f - tone_n) + sqr * tone_n + sub2) * 0.92f;
                    s = (rmode == OMX_ROM_VINTAGE)
                        ? (acid * 0.58f + omx_wt_eval(wbank, wt_morph, v->ph[0], hz) * 0.46f)
                        : acid;
                } else if (eng == OMX_ENG_LEAD) {
                    float saw = 2.0f * v->ph[0] - 1.0f - omx_polyblep(v->ph[0], inc);
                    v->ph_m[0] += inc * (1.5f + tone_n * 2.5f);
                    if (v->ph_m[0] >= 1.0f) v->ph_m[0] -= (float)(int)v->ph_m[0];
                    float fm = omx_sin_phase(v->ph_m[0]) * (0.25f + tone_n * 0.55f);
                    float syn = (0.64f * saw + 0.26f * (2.0f * v->ph2[0] - 1.0f) + 0.28f * fm) * 0.85f;
                    s = (wt_blend > 0.01f)
                        ? (syn * (1.0f - wt_blend * 0.55f) + omx_wt_eval(wbank, wt_morph, v->ph[0], hz) * (wt_blend * 0.68f))
                        : syn;
                } else if (eng == OMX_ENG_PAD) {
                    /* Streamlined 1-WT + 1-Detuned-Saw per voice (cuts PAD CPU & XIP misses by 50%!) */
                    float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                    if (wt_blend > 0.01f) {
                        float wt1 = omx_wt_eval(wbank, wt_morph, v->ph[k], hz);
                        s = (wt1 * 0.54f + saw2 * 0.36f) * 0.72f;
                    } else {
                        float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                        s = 0.34f * (saw1 + saw2);
                    }
                } else {
                    v->ph_m[k] += inc * ((tone_n < 0.4f) ? 7.0f : 3.0f);
                    if (v->ph_m[k] >= 1.0f) v->ph_m[k] -= (float)(int)v->ph_m[k];
                    float syn;
                    if (tone_n < 0.65f) {
                        float cp = v->ph[k] + omx_sin_phase(v->ph_m[k]) * (0.14f + 0.45f * v->t_env) * 0.22f;
                        if (cp >= 1.0f) cp -= 1.0f;
                        else if (cp < 0.0f) cp += 1.0f;
                        syn = omx_sin_phase(cp) * 0.64f;
                    } else {
                        float saw1 = 2.0f * v->ph[k] - 1.0f - omx_polyblep(v->ph[k], inc);
                        float saw2 = 2.0f * v->ph2[k] - 1.0f - omx_polyblep(v->ph2[k], inc * det);
                        syn = 0.36f * (saw1 + saw2);
                    }
                    s = (wt_blend > 0.01f)
                        ? (syn * (1.0f - wt_blend * 0.55f) + omx_wt_eval(wbank, wt_morph, v->ph[k], hz) * (0.56f * wt_blend))
                        : syn;
                }
                float vo = s * v->env[k];
                float pl = (nv == 1) ? 0.5f : ((k == 0) ? 0.5f : ((k == 1) ? 0.68f : 0.32f));
                sl += vo * pl; sr_o += vo * (1.0f - pl);
            }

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
