/* OMNIMATRIX v1.0.0 - 4-Track Harmonized Song Generator, 4+4 Mutators & Per-Track INSPIRE Engine */
#include "omx/voice.h"
#include <string.h>

const omx_param_info_t omx_param_info[AP_COUNT] = {
    { "BPM",     65, 180, 124 },
    { "SWING",   50,  75,  55 },
    { "LENGTH",   0,   2,   2 }, /* 0=8, 1=16, 2=32 steps */
    { "VIBE",     0,  11,   0 },
    { "COMP",     0, 100,  42 },
    { "WARM",     0, 100,  26 },
    { "REVERB",   0, 100,  45 },
    { "DELAY",    0, 100,  42 },
    { "TUNING", -12,  12,   0 },
    { "PUNCH",    0, 100,  65 }
};

static const char *const k_eng_names[OMX_ENG_COUNT] = {
    "SUB", "PAD", "LEAD", "KEY", "BEAT", "WOOD"
};
static const char *const k_style_names[OMX_STYLE_COUNT] = {
    "CLUB",   "ACID",   "HOUSE",  "TECHNO",
    "DUB",    "TRAP",   "HIPHOP", "SYNTHW",
    "AFRO",   "AMBIEN", "DNB",    "CHIP"
};
static const char *const k_scale_names[OMX_SC_COUNT] = {
    "MIN", "DOR", "PHR", "MAJ", "PMIN", "PMAJ"
};
static const uint8_t k_scales[OMX_SC_COUNT][7] = {
    { 0u, 2u, 3u, 5u, 7u,  8u, 10u },
    { 0u, 2u, 3u, 5u, 7u,  9u, 10u },
    { 0u, 1u, 3u, 5u, 7u,  8u, 10u },
    { 0u, 2u, 4u, 5u, 7u,  9u, 11u },
    { 0u, 3u, 5u, 7u, 10u, 12u, 15u },
    { 0u, 2u, 4u, 7u, 9u, 12u, 14u }
};

uint8_t omx_song_length_steps(const omx_track_t *s)
{
    static const uint8_t k_l[3] = { 8u, 16u, 32u };
    int idx = s ? omx_clampi(s->p[AP_LENGTH], 0, 2) : 2;
    return k_l[idx];
}

const char *omx_engine_name(uint8_t e) { return k_eng_names[e % OMX_ENG_COUNT]; }
const char *omx_style_name(uint8_t s)  { return k_style_names[s % OMX_STYLE_COUNT]; }
const char *omx_scale_name(uint8_t s)  { return k_scale_names[s % OMX_SC_COUNT]; }

uint8_t omx_step_to_midi(const omx_track_t *song, uint8_t trk_idx, const omx_step_t *st)
{
    if (!song || !st || trk_idx >= OMX_TRACKS) return 48u;
    const omx_trk_t *t = &song->trk[trk_idx];
    if (st->m_flags & OMX_MF_RAW_MIDI) return (uint8_t)omx_clampi((int)st->oct, 24, 90);
    uint8_t sc = song->scale % OMX_SC_COUNT;
    uint8_t d  = (uint8_t)((st->degree % 7 + 7) % 7);
    int base = (t->engine == OMX_ENG_SUB) ? (int)(song->root % 12u + 24u)
             : ((t->engine == OMX_ENG_LEAD) ? (int)(song->root % 12u + 60u)
             : (int)(song->root % 12u + 48u));
    int midi = base + (int)k_scales[sc][d] + ((int)st->oct + (int)t->oct_shift) * 12;
    return (uint8_t)omx_clampi(midi, 24, 90);
}

void omx_gen_track(omx_track_t *s, uint8_t trk_idx, uint32_t *rng)
{
    if (!s || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t *t = &s->trk[trk_idx];
    uint8_t eng = t->engine % OMX_ENG_COUNT;
    t->origin = OMX_ORIGIN_GEN;

    if (eng == OMX_ENG_BEAT) {
        static const uint16_t k_k[4] = { 0x1111u, 0x0909u, 0x1441u, 0x4111u };
        static const uint16_t k_s[4] = { 0x1010u, 0x0100u, 0x1010u, 0x4040u };
        static const uint16_t k_h[4] = { 0x5555u, 0xFFFFu, 0xAAAAu, 0xEEEEu };
        uint32_t pat = omx_rng_range(rng, 4u);
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            uint16_t bit = (uint16_t)(1u << (i & 15u));
            uint8_t m = 0u;
            if (k_k[pat] & bit) m |= OMX_BIT_0;
            if (k_s[pat] & bit) m |= OMX_BIT_1 | ((i & 8u) ? OMX_BIT_2 : 0u);
            if (k_h[pat] & bit) m |= ((i & 3u) == 2u && omx_rng_range(rng, 100u) < 35u) ? OMX_BIT_4 : OMX_BIT_3;
            if ((i & 3u) == 0u && omx_rng_range(rng, 100u) < 25u) m |= OMX_BIT_5;
            if ((i & 3u) == 0u) m |= OMX_RF_ACCENT;
            t->steps[i].r_flags = m;
            t->steps[i].gate    = (m & OMX_RF_ACCENT) ? 118u : (uint8_t)(72u + omx_rng_range(rng, 32u));
            t->steps[i].degree  = 0;
            t->steps[i].m_flags = (i >= 28u && omx_rng_range(rng, 100u) < 40u) ? OMX_MF_SLIDE : 0u;
        }
        if (!(t->steps[0].r_flags & OMX_RF_ON)) t->steps[0].r_flags |= OMX_BIT_0 | OMX_RF_ACCENT;
    } else if (eng == OMX_ENG_WOOD) {
        static const uint16_t k_su[3] = { 0x0441u, 0x1111u, 0x4949u };
        static const uint16_t k_cl[3] = { 0x1449u, 0x44A9u, 0x4925u };
        uint32_t pat = omx_rng_range(rng, 3u);
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            uint16_t bit = (uint16_t)(1u << (i & 15u));
            uint8_t m = 0u;
            if (k_su[pat] & bit) m |= OMX_BIT_0;
            if (k_cl[pat] & bit) m |= OMX_BIT_2;
            if ((i % 3u) == 1u && omx_rng_range(rng, 100u) < 55u) m |= OMX_BIT_1;
            if ((i & 1u) == 0u && omx_rng_range(rng, 100u) < 62u) m |= OMX_BIT_4;
            if ((i & 3u) == 2u && omx_rng_range(rng, 100u) < 48u) m |= OMX_BIT_3;
            if (omx_rng_range(rng, 100u) < 18u) m |= OMX_BIT_5;
            if (i == 0u) m |= OMX_BIT_0 | OMX_RF_ACCENT;
            t->steps[i].r_flags = m;
            t->steps[i].gate    = (m & OMX_RF_ACCENT) ? 115u : (uint8_t)(74u + omx_rng_range(rng, 30u));
            t->steps[i].degree  = (int8_t)omx_rng_range(rng, 8u);
            t->steps[i].m_flags = ((m & OMX_BIT_1) && omx_rng_range(rng, 100u) < 28u) ? OMX_MF_SLIDE : 0u;
        }
    } else if (eng == OMX_ENG_PAD) {
        /* Long 8-step tied lush harmonic swells! */
        static const int8_t prog[4] = { 0, 5, 3, 4 };
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            uint8_t pos = i & 7u;
            t->steps[i].r_flags = (pos == 0u) ? (OMX_BIT_0 | OMX_RF_ACCENT) : (uint8_t)(OMX_BIT_0 | OMX_RF_TIE);
            t->steps[i].gate    = 100u;
            t->steps[i].degree  = prog[(i / 8u) & 3u];
            t->steps[i].oct     = 0;
            t->steps[i].m_flags = (uint8_t)((2u << 1) | ((pos == 0u) ? OMX_MF_SLIDE : 0u));
        }
    } else if (eng == OMX_ENG_KEY) {
        /* Syncopated House/Dub/Rhodes chord stabs! */
        static const uint16_t k_km[4] = { 0x4449u, 0x4949u, 0x2404u, 0x4444u };
        static const int8_t prog[4]   = { 0, 5, 3, 4 };
        uint16_t km = k_km[omx_rng_range(rng, 4u)];
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            bool on = (km & (1u << (i & 15u))) != 0u;
            t->steps[i].r_flags = on ? (uint8_t)(OMX_BIT_0 | ((i % 8u == 0u) ? OMX_RF_ACCENT : 0u)) : 0u;
            t->steps[i].gate    = 62u;
            t->steps[i].degree  = prog[(i / 8u) & 3u];
            t->steps[i].oct     = 0;
            t->steps[i].m_flags = (uint8_t)((2u + (omx_rng_range(rng, 3u))) << 1);
        }
    } else if (eng == OMX_ENG_SUB) {
        /* Classic TB-303 Acid Bassline locked to root/5th/octave! */
        static const int8_t degs[6] = { 0, 0, 4, 2, 5, 6 };
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            bool on = (i == 0u) || (omx_rng_range(rng, 100u) < (uint32_t)omx_clampi(t->density, 35, 90));
            t->steps[i].r_flags = on ? (uint8_t)(OMX_BIT_0 | ((omx_rng_range(rng, 100u) < 28u) ? OMX_RF_ACCENT : 0u)) : 0u;
            t->steps[i].gate    = (uint8_t)(52u + omx_rng_range(rng, 36u));
            t->steps[i].degree  = (i % 4u == 0u) ? 0 : degs[omx_rng_range(rng, 6u)];
            t->steps[i].oct     = (omx_rng_range(rng, 100u) < 24u) ? 1 : 0;
            t->steps[i].m_flags = (on && omx_rng_range(rng, 100u) < 26u) ? OMX_MF_SLIDE : 0u;
        }
    } else {
        /* OMX_ENG_LEAD: Musical A -> A' -> B -> Turnaround melodic hook! */
        int8_t motif[8];
        for (int k = 0; k < 8; ++k) motif[k] = (int8_t)omx_rng_range(rng, 7u);
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            uint8_t bar = i / 8u;
            uint8_t pos = i & 7u;
            bool on = (pos == 0u || pos == 2u || pos == 3u || pos == 6u || (omx_rng_range(rng, 100u) < 35u));
            int8_t deg = motif[pos];
            if (bar == 2u) deg = (int8_t)((deg + 2) % 7);
            else if (bar == 3u && pos >= 6u) deg = 4;
            t->steps[i].r_flags = on ? (uint8_t)(OMX_BIT_0 | ((pos == 0u) ? OMX_RF_ACCENT : 0u)) : 0u;
            t->steps[i].gate    = 68u;
            t->steps[i].degree  = deg;
            t->steps[i].oct     = (bar == 2u && pos == 0u) ? 1 : 0;
            t->steps[i].m_flags = (on && pos == 2u) ? OMX_MF_SLIDE : 0u;
        }
    }
}

void omx_gen_song_full(omx_track_t *s, bool rand_engines, uint32_t *rng)
{
    if (!s || !rng) return;
    static const uint8_t k_roots[6] = { 33u, 36u, 38u, 40u, 41u, 43u };
    s->root  = k_roots[omx_rng_range(rng, 6u)];
    s->scale = (uint8_t)omx_rng_range(rng, OMX_SC_COUNT);
    uint8_t sty = (uint8_t)omx_rng_range(rng, OMX_STYLE_COUNT);
    s->p[AP_COMPLEXITY] = (int16_t)sty;
    /* Match Analog Glue Texture & Stab Bank naturally to Groovebox Style! */
    static const uint8_t k_sty_tex[OMX_STYLE_COUNT]  = { 0u, 2u, 1u, 2u, 2u, 1u, 1u, 2u, 0u, 3u, 0u, 0u };
    static const uint8_t k_sty_tlvl[OMX_STYLE_COUNT] = { 0u, 16u, 18u, 16u, 24u, 18u, 24u, 18u, 0u, 22u, 0u, 0u };
    static const uint8_t k_sty_wt[OMX_ENG_COUNT]     = { 0u, 1u, 5u, 2u, 0u, 0u }; /* PPG, Fairlight, Sync, DX7 Bell */
    s->tex_mode  = k_sty_tex[sty];
    s->tex_lvl   = k_sty_tlvl[sty];
    s->stab_bank = 0u; /* AUTO style-matched vocal chops & rave/dub stabs */
    if (rand_engines) {
        static const uint8_t k_bpm_tbl[4] = { 96u, 118u, 126u, 134u };
        s->p[AP_BPM] = (int16_t)k_bpm_tbl[omx_rng_range(rng, 4u)];
        s->trk[0].engine = (omx_rng_range(rng, 100u) < 70u) ? OMX_ENG_BEAT : OMX_ENG_WOOD;
        s->trk[1].engine = OMX_ENG_SUB;
        s->trk[2].engine = (uint8_t)omx_rng_range(rng, OMX_ENG_COUNT);
        s->trk[3].engine = (uint8_t)omx_rng_range(rng, OMX_ENG_COUNT);
    }
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        uint8_t eng = s->trk[k].engine % OMX_ENG_COUNT;
        uint8_t rm = (sty == 6u || sty == 4u || (rand_engines && omx_rng_range(rng, 100u) < 35u))
                     ? OMX_ROM_VINTAGE : OMX_ROM_HYBRID;
        uint8_t wb = (uint8_t)((k_sty_wt[eng] + (rand_engines ? omx_rng_range(rng, 3u) : 0u)) & 7u);
        s->trk[k].rom_cfg = OMX_ROM_CFG_PACK(rm, wb);
        omx_gen_track(s, k, rng);
    }
    s->used = 1u;
}

void omx_gen_track_rhythm(omx_track_t *s, uint8_t trk_idx, uint32_t *rng)
{
    if (!s || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t copy = s->trk[trk_idx];
    omx_gen_track(s, trk_idx, rng);
    if (copy.engine < OMX_ENG_BEAT) {
        for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
            s->trk[trk_idx].steps[i].degree  = copy.steps[i].degree;
            s->trk[trk_idx].steps[i].oct     = copy.steps[i].oct;
            s->trk[trk_idx].steps[i].m_flags = copy.steps[i].m_flags;
        }
    }
}

void omx_gen_track_melody(omx_track_t *s, uint8_t trk_idx, uint32_t *rng)
{
    if (!s || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t copy = s->trk[trk_idx];
    omx_gen_track(s, trk_idx, rng);
    for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
        s->trk[trk_idx].steps[i].r_flags = copy.steps[i].r_flags;
        s->trk[trk_idx].steps[i].gate    = copy.steps[i].gate;
    }
}

void omx_gen_track_inspire(omx_track_t *s, uint8_t trk_idx, const omx_trk_t *user_src, uint32_t *rng)
{
    if (!s || !user_src || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t *t = &s->trk[trk_idx];
    *t = *user_src;
    uint8_t len = omx_song_length_steps(s);
    bool is_perc = (t->engine == OMX_ENG_BEAT || t->engine == OMX_ENG_WOOD);

    for (uint8_t i = 0u; i < len; ++i) {
        omx_step_t *st = &t->steps[i];
        bool on = (st->r_flags & OMX_RF_ON) != 0u;
        if (is_perc) {
            if (on) {
                if ((i & 3u) == 0u) st->r_flags |= OMX_RF_ACCENT;
                if ((i & 1u) && omx_rng_range(rng, 100u) < 35u) st->m_flags |= OMX_MF_SLIDE;
            } else if ((i & 1u) == 0u && omx_rng_range(rng, 100u) < 40u) {
                st->r_flags = (t->engine == OMX_ENG_BEAT) ? OMX_BIT_3 : OMX_BIT_4;
                st->gate    = 62u;
            }
        } else {
            if (on) {
                if ((i & 3u) == 0u) st->r_flags |= OMX_RF_ACCENT;
                if (omx_rng_range(rng, 100u) < 30u) st->m_flags |= OMX_MF_SLIDE;
            } else if (i >= len - 2u && omx_rng_range(rng, 100u) < 55u) {
                st->r_flags = OMX_BIT_0;
                st->gate    = 65u;
                st->degree  = 4;
                st->oct     = 0;
                st->m_flags = 0u;
            }
        }
    }
    t->origin = OMX_ORIGIN_INSPIRED;
}

void omx_alter_track_melody(omx_track_t *s, uint8_t trk_idx, uint8_t level_1_4, uint32_t *rng)
{
    if (!s || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t *t = &s->trk[trk_idx];
    uint8_t prob = (uint8_t)(omx_clampi(level_1_4, 1, 4) * 20);
    for (uint8_t i = 0u; i < OMX_STEPS; ++i) {
        if (!(t->steps[i].r_flags & OMX_RF_ON) || omx_rng_range(rng, 100u) >= prob) continue;
        t->steps[i].degree = (int8_t)((t->steps[i].degree + 1 + (int)omx_rng_range(rng, 3u)) % 7);
        if (level_1_4 >= 3u) t->steps[i].m_flags ^= OMX_MF_SLIDE;
    }
}

void omx_alter_track_rhythm(omx_track_t *s, uint8_t trk_idx, uint8_t level_1_4, uint32_t *rng)
{
    if (!s || !rng || trk_idx >= OMX_TRACKS) return;
    omx_trk_t *t = &s->trk[trk_idx];
    uint8_t prob = (uint8_t)(omx_clampi(level_1_4, 1, 4) * 16);
    for (uint8_t i = 1u; i < OMX_STEPS; ++i) {
        if (omx_rng_range(rng, 100u) >= prob) continue;
        if (t->engine >= OMX_ENG_BEAT) t->steps[i].r_flags ^= (uint8_t)(1u << omx_rng_range(rng, 6u));
        else                           t->steps[i].r_flags ^= OMX_BIT_0;
    }
}

void omx_song_init_default(omx_track_t *s, uint32_t *rng)
{
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < AP_COUNT; ++i) s->p[i] = omx_param_info[i].def;

    /* Default 4-track balanced band: BEAT + SUB + KEY + LEAD (all freely swappable!) */
    static const uint8_t def_eng[4]  = { OMX_ENG_BEAT, OMX_ENG_SUB, OMX_ENG_KEY, OMX_ENG_LEAD };
    static const uint8_t def_vol[4]  = { 88u, 82u, 74u, 70u };
    static const int8_t  def_pan[4]  = {   0,   0, -14,  14 };
    static const uint8_t def_dly[4]  = {  10u, 15u, 42u, 48u };
    static const uint8_t def_rev[4]  = {  16u, 10u, 46u, 38u };
    static const uint8_t def_cut[4]  = {  50u, 48u, 64u, 68u };
    static const uint8_t def_res[4]  = {  62u, 66u, 26u, 36u };
    static const uint8_t def_tone[4] = {  30u, 25u, 22u, 44u };
    static const uint8_t def_dec[4]  = {  48u, 46u, 52u, 44u };

    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        omx_trk_t *t = &s->trk[k];
        t->engine   = def_eng[k];
        t->vol      = def_vol[k];
        t->pan      = def_pan[k];
        t->send_dly = def_dly[k];
        t->send_rev = def_rev[k];
        t->cutoff   = def_cut[k];
        t->reso     = def_res[k];
        t->tone     = def_tone[k];
        t->decay    = def_dec[k];
        t->density  = 66u;
        t->chaos    = 32u;
        t->rom_cfg  = OMX_ROM_CFG_PACK(OMX_ROM_HYBRID, (k == 2u) ? 2u : ((k == 3u) ? 5u : 0u));
    }
    s->vis_mode = 0u; /* AUTO-SCENE by default! */
    omx_gen_song_full(s, false, rng);
}
