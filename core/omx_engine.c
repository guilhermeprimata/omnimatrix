/* OMNIMATRIX v2.0.0 - 4-Track Open-Engine Hybrid ROM + Vocal Chop/Stab + Texture Audio Engine */
#include "omx/engine.h"
#include <string.h>

#define OMX_NONE_U32 0xFFFFFFFFu

static void midi_tx_push(omx_engine_t *eng, uint8_t b)
{
    uint8_t next = (uint8_t)((eng->midi_tx_w + 1u) & 31u);
    if (next != eng->midi_tx_r) { eng->midi_tx_buf[eng->midi_tx_w] = b; eng->midi_tx_w = next; }
}

static void trigger_rom_stab_now(omx_engine_t *eng, uint8_t stab_idx, int8_t semi_ofs, float vel)
{
    uint8_t idx = stab_idx % OMX_VC_COUNT;
    const omx_rom_sample_t *s = &omx_rom_chops[idx];
    int root_pc = (int)(eng->live.root % 12u);
    int target_midi = 60 + ((root_pc <= 6) ? root_pc : (root_pc - 12))
                    + (int)semi_ofs + (int)omx_clampi(eng->live.p[AP_TUNE], -12, 12);
    float hz = omx_midi_hz((float)omx_clampi(target_midi, 42, 78));
    float pr = hz / (s->base_hz > 20.0f ? s->base_hz : 261.6256f);
    eng->stab_active_id = idx;
    eng->stab_last_id   = idx;
    eng->stab_pos       = 0.0f;
    eng->stab_rate      = (OMX_ROM_SR / (float)eng->sr) * omx_clampf(pr, 0.50f, 2.0f);
    eng->stab_vel       = omx_clampf(vel, 0.25f, 0.95f);
    eng->stab_pan       = ((idx & 1u) != 0u) ? 0.62f : 0.38f;
    eng->stab_flash     = 1.0f;
}

static uint8_t pick_style_stab(const omx_engine_t *eng, bool is_drop)
{
    if (eng->live.stab_bank >= 1u && eng->live.stab_bank <= OMX_VC_COUNT) {
        return (uint8_t)(eng->live.stab_bank - 1u);
    }
    /* Style-matched Vocal Chops (on turnarounds) & Rave/Dub Chord Stabs (on drops)! */
    static const uint8_t k_drop_stab[OMX_STYLE_COUNT] = {
        6u,  /* CLUB   -> ST_M1_HOUSE */
        7u,  /* ACID   -> ST_RAVE_HOOVER */
        6u,  /* HOUSE  -> ST_M1_HOUSE */
        11u, /* TECHNO -> ST_DETROIT_STR */
        9u,  /* DUB    -> ST_DUB_MINOR9 */
        8u,  /* TRAP   -> ST_ORCH_HIT */
        10u, /* HIPHOP -> ST_REGGAE_HORN */
        8u,  /* SYNTHW -> ST_ORCH_HIT */
        10u, /* AFRO   -> ST_REGGAE_HORN */
        3u,  /* AMBIEN -> VC_AAH_CHOIR */
        7u,  /* DNB    -> ST_RAVE_HOOVER */
        8u   /* CHIP   -> ST_ORCH_HIT */
    };
    static const uint8_t k_fill_vox[OMX_STYLE_COUNT] = {
        0u, 5u, 1u, 4u, 10u, 0u, 2u, 3u, 0u, 3u, 2u, 5u
    };
    uint8_t sty = (uint8_t)(omx_clampi(eng->live.p[AP_COMPLEXITY], 0, OMX_STYLE_COUNT - 1));
    return is_drop ? k_drop_stab[sty] : k_fill_vox[sty];
}

void omx_engine_push_undo(omx_engine_t *eng)
{
    if (!eng) return;
    eng->undo_ring[eng->undo_head] = eng->live;
    eng->undo_head = (uint8_t)((eng->undo_head + 1u) % OMX_UNDO_MAX);
    if (eng->undo_count < OMX_UNDO_MAX) eng->undo_count++;
}

bool omx_engine_pop_undo(omx_engine_t *eng)
{
    if (!eng || eng->undo_count == 0u) return false;
    eng->undo_head = (uint8_t)((eng->undo_head + OMX_UNDO_MAX - 1u) % OMX_UNDO_MAX);
    eng->undo_count--;
    eng->live = eng->undo_ring[eng->undo_head];
    uint8_t len = omx_song_length_steps(&eng->live);
    if (eng->step >= len) eng->step = 0u;
    omx_engine_sync_hardware(eng);
    eng->dirty_gen++;
    return true;
}

uint32_t omx_engine_step_len_for(const omx_engine_t *eng, uint8_t s)
{
    float bpm  = (float)omx_clampi(eng->live.p[AP_BPM], 65, 180);
    float base = (float)eng->sr * 60.0f / (bpm * 4.0f);
    float sw   = (float)omx_clampi(eng->live.p[AP_SWING], 50, 75) * 0.01f;
    float len  = (s & 1u) ? base * 2.0f * (1.0f - sw) : base * 2.0f * sw;
    return (len < 16.0f) ? 16u : (uint32_t)len;
}

void omx_engine_sync_hardware(omx_engine_t *eng)
{
    if (!eng) return;
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) eng->voices[k].speaker_mode = eng->bank.speaker_mode;
    omx_fx_set_speaker(&eng->fx, eng->bank.speaker_mode);
    omx_fx_set_tempo(&eng->fx, (float)omx_clampi(eng->live.p[AP_BPM], 65, 180));
}

void omx_engine_init(omx_engine_t *eng, uint32_t sample_rate)
{
    if (!eng) return;
    memset(eng, 0, sizeof(*eng));
    omx_dsp_tables_init();
    eng->sr = (sample_rate >= 8000u && sample_rate <= 96000u) ? sample_rate : 44118u;
    eng->rng = 0x4F4D5877u;
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) eng->gate_off_at[k] = OMX_NONE_U32;
    eng->chop_white = 255u; eng->chop_black = 255u;
    eng->kbd_mode = OMX_KBD_PLAY; /* Play-First Live Looper! */
    eng->active_trk = 2u;         /* Start focused on T3: DX7 Rhodes so first keypress plays lush chords! */
    eng->trk_preset[0] = 0u; eng->trk_preset[1] = 6u; eng->trk_preset[2] = 9u; eng->trk_preset[3] = 16u;
    eng->arp_rate = 1u; eng->arp_dir = 1;
    eng->stab_active_id = 0xFFu;
    eng->tex_pos_l = 0.0f;
    eng->tex_pos_r = 4093.0f; /* Prime stereo decorrelation offset! */

    omx_spsc_init(&eng->cmd_q);
    eng->bank.magic = OMX_MAGIC;
    eng->bank.speaker_mode = 0u;
    omx_song_init_default(&eng->live, &eng->rng);

    float sr = (float)eng->sr;
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) omx_voice_init(&eng->voices[k], sr, 0x4F4D5801u + k * 997u);
    omx_fx_init(&eng->fx, sr);
    omx_chop_init(&eng->chop, sr);
    eng->step_len = omx_engine_step_len_for(eng, 0u);
    omx_engine_sync_hardware(eng);
}

void omx_engine_save_to_slot(omx_engine_t *eng, uint8_t slot)
{
    if (!eng) return;
    slot %= OMX_SLOTS;
    eng->bank.slots[slot] = eng->live;
    eng->bank.slots[slot].used = 1u;
    eng->bank.active_slot = slot;
    eng->dirty_gen++;
}

void omx_engine_load_from_slot(omx_engine_t *eng, uint8_t slot)
{
    if (!eng) return;
    slot %= OMX_SLOTS;
    if (eng->bank.slots[slot].used) {
        omx_engine_push_undo(eng);
        eng->live = eng->bank.slots[slot];
        eng->bank.active_slot = slot;
        for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
            omx_voice_reset(&eng->voices[k]);
            if (eng->live.trk[k].origin == OMX_ORIGIN_USER) {
                eng->user_seed[k] = eng->live.trk[k];
                eng->has_user_seed[k] = true;
            }
        }
        uint8_t len = omx_song_length_steps(&eng->live);
        if (eng->step >= len) eng->step = 0u;
        omx_engine_sync_hardware(eng);
        eng->dirty_gen++;
    }
}

static void record_key_to_track(omx_engine_t *eng, uint8_t trk_idx, uint8_t step_idx, uint8_t key_id)
{
    uint8_t len = omx_song_length_steps(&eng->live);
    step_idx %= len;
    omx_trk_t *t = &eng->live.trk[trk_idx];
    if (t->origin != OMX_ORIGIN_USER) {
        omx_engine_push_undo(eng);
        if (eng->rec_replace) {
            for (uint8_t s = 0u; s < OMX_STEPS; ++s) t->steps[s].r_flags = 0u;
        }
    }
    omx_step_t *st = &t->steps[step_idx];
    if (t->engine == OMX_ENG_BEAT || t->engine == OMX_ENG_WOOD) {
        uint8_t mask = (uint8_t)((1u << (key_id % 6u)) | (key_id >= 12u ? OMX_RF_ACCENT : 0u));
        if (eng->rec_replace) st->r_flags = mask; else st->r_flags |= mask;
        st->gate = (key_id >= 12u) ? 120u : 95u;
        st->degree = (int8_t)(key_id % 8u);
        if (key_id >= 18u) st->m_flags |= OMX_MF_SLIDE;
    } else {
        int base = (t->engine == OMX_ENG_SUB) ? 33 : 48;
        uint8_t midi = (uint8_t)omx_clampi(base + (int)key_id + (int)eng->rec_oct * 12, 24, 90);
        st->r_flags = OMX_BIT_0;
        st->gate    = 78u;
        st->oct     = (int8_t)midi;
        st->degree  = 0;
        st->m_flags = OMX_MF_RAW_MIDI | (2u << 1);
    }
    t->origin = OMX_ORIGIN_USER;
    eng->user_seed[trk_idx] = *t;
    eng->has_user_seed[trk_idx] = true;
    eng->dirty_gen++;
}

static void handle_live_key(omx_engine_t *eng, uint8_t key_id, bool pressed)
{
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    if (pressed) {
        eng->last_live_key = key_id;
        if (eng->play_mode == OMX_PMODE_LIVE) {
            omx_voice_live_key(&eng->voices[ti], &eng->live, ti, key_id, eng->rec_oct, true, eng->step_len);
            if (eng->rec_arm && eng->playing) {
                uint8_t ts = eng->step;
                if (eng->sample_in_step > eng->step_len / 2u) ts = (uint8_t)((ts + 1u) % omx_song_length_steps(&eng->live));
                record_key_to_track(eng, ti, ts, key_id);
            }
        } else if (eng->play_mode == OMX_PMODE_STEP) {
            omx_voice_live_key(&eng->voices[ti], &eng->live, ti, key_id, eng->rec_oct, true, eng->step_len);
            record_key_to_track(eng, ti, eng->step_cursor, key_id);
            eng->step_cursor = (uint8_t)((eng->step_cursor + 1u) % omx_song_length_steps(&eng->live));
        } else if ((eng->key_mask & ~(1u << key_id)) == 0u) {
            eng->arp_sample_acc = 0u; eng->arp_idx = 0u; eng->arp_dir = 1;
        }
    } else if (eng->play_mode == OMX_PMODE_LIVE || eng->play_mode == OMX_PMODE_STEP) {
        if (eng->key_mask == 0u) omx_voice_live_key(&eng->voices[ti], &eng->live, ti, key_id, eng->rec_oct, false, eng->step_len);
    }
}

static void tick_arpeggiator(omx_engine_t *eng, uint32_t sub)
{
    if (eng->kbd_mode != OMX_KBD_PLAY || eng->play_mode < OMX_PMODE_ARP_UP || eng->key_mask == 0u) return;
    uint8_t keys[27], ncnt = 0u;
    for (uint8_t k = 0u; k < 27u; ++k) if (eng->key_mask & (1u << k)) keys[ncnt++] = k;
    if (ncnt == 0u) return;
    static const float k_div[4] = { 2.0f, 4.0f, 6.0f, 8.0f };
    float bpm = (float)omx_clampi(eng->live.p[AP_BPM], 65, 180);
    uint32_t period = (uint32_t)((float)eng->sr * 60.0f / (bpm * k_div[eng->arp_rate & 3u]));
    if (period < 512u) period = 512u;
    if (eng->arp_sample_acc == 0u) {
        uint8_t pick = (eng->play_mode == OMX_PMODE_ARP_RND) ? (uint8_t)omx_rng_range(&eng->rng, ncnt) : (eng->arp_idx % ncnt);
        if (eng->play_mode == OMX_PMODE_ARP_DN) pick = (uint8_t)((ncnt - 1u) - (eng->arp_idx % ncnt));
        eng->arp_idx = (uint8_t)((eng->arp_idx + 1u) % ncnt);
        uint8_t ti = eng->active_trk % OMX_TRACKS;
        omx_voice_live_key(&eng->voices[ti], &eng->live, ti, keys[pick], eng->rec_oct, true, period);
        if (eng->rec_arm && eng->playing) record_key_to_track(eng, ti, eng->step, keys[pick]);
    }
    eng->arp_sample_acc += sub;
    if (eng->arp_sample_acc >= period) eng->arp_sample_acc = 0u;
}

static void apply_op(omx_engine_t *eng, uint8_t cmd, uint8_t a, uint8_t b, uint32_t seed)
{
    uint32_t rng = seed ? seed : (eng->rng ^ 0x4F4D1234u);
    omx_engine_push_undo(eng);
    uint8_t ti = a % OMX_TRACKS;
    switch (cmd) {
    case OMX_CMD_GEN_TRACK:    omx_gen_track(&eng->live, ti, &rng); break;
    case OMX_CMD_GEN_SONG:     omx_gen_song_full(&eng->live, a != 0u, &rng); break;
    case OMX_CMD_GEN_RHYTHM:   omx_gen_track_rhythm(&eng->live, ti, &rng); break;
    case OMX_CMD_GEN_MELODY:   omx_gen_track_melody(&eng->live, ti, &rng); break;
    case OMX_CMD_GEN_INSPIRE: {
        const omx_trk_t *src = eng->has_user_seed[ti] ? &eng->user_seed[ti] : &eng->live.trk[ti];
        omx_gen_track_inspire(&eng->live, ti, src, &rng);
        break;
    }
    case OMX_CMD_ALTER_MELODY: omx_alter_track_melody(&eng->live, ti, b, &rng); break;
    case OMX_CMD_ALTER_RHYTHM: omx_alter_track_rhythm(&eng->live, ti, b, &rng); break;
    case OMX_CMD_SWAP_ENGINE:
        eng->live.trk[ti].engine = (uint8_t)(b % OMX_ENG_COUNT);
        omx_voice_reset(&eng->voices[ti]);
        break;
    case OMX_CMD_LOAD_PRESET:
        /* Felucca/KidFM Preset Browser: changes sound/engine WITHOUT wiping user's recorded loop! */
        eng->trk_preset[ti] = (uint8_t)(b % OMX_PRESET_COUNT);
        omx_apply_preset(&eng->live, ti, eng->trk_preset[ti]);
        omx_voice_reset(&eng->voices[ti]);
        break;
    case OMX_CMD_LOAD_SLOT:    omx_engine_load_from_slot(eng, a); break;
    default: break;
    }
    eng->rng = rng;
    omx_engine_sync_hardware(eng);
    eng->dirty_gen++;
}

static void automix_on_bar(omx_engine_t *eng)
{
    (void)eng;
}

static void seq_start(omx_engine_t *eng)
{
    eng->step = 0u; eng->sample_in_step = 0u; eng->fired = false;
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) { eng->gate_open[k] = false; eng->gate_off_at[k] = OMX_NONE_U32; }
    eng->step_len = omx_engine_step_len_for(eng, 0u);
    eng->playing = true;
}

static void seq_stop(omx_engine_t *eng)
{
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        if (eng->gate_open[k]) omx_voice_note_off(&eng->voices[k]);
        eng->gate_open[k] = false; eng->gate_off_at[k] = OMX_NONE_U32;
    }
    eng->playing = false;
    eng->pending_cmd = OMX_CMD_NONE;
}

static void fire_step(omx_engine_t *eng)
{
    const uint8_t len = omx_song_length_steps(&eng->live);
    eng->step_len = omx_engine_step_len_for(eng, eng->step);
    uint8_t prev = (uint8_t)((eng->step + len - 1u) % len);
    uint8_t nxt  = (uint8_t)((eng->step + 1u) % len);

    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        const omx_trk_t *t = &eng->live.trk[k];
        const omx_step_t *st = &t->steps[eng->step];
        bool prev_slid = (t->steps[prev].r_flags & OMX_RF_ON) && (t->steps[prev].m_flags & OMX_MF_SLIDE);
        omx_voice_trigger_step(&eng->voices[k], &eng->live, k, st, eng->step_len, prev_slid);

        if (st->r_flags & OMX_RF_ON) {
            eng->gate_open[k] = true;
            bool hold = (t->engine < OMX_ENG_BEAT) &&
                        ((t->steps[nxt].r_flags & OMX_RF_TIE) || (st->m_flags & OMX_MF_SLIDE) || st->gate >= 100u);
            if (hold) eng->gate_off_at[k] = OMX_NONE_U32;
            else {
                uint32_t g = (eng->step_len * (uint32_t)omx_clampi(st->gate, 20, 99)) / 100u;
                eng->gate_off_at[k] = (g < 8u) ? 8u : g;
            }
        } else {
            eng->gate_open[k] = false;
            eng->gate_off_at[k] = OMX_NONE_U32;
        }
    }

    /* Clean Looper Metronome Click on quarter notes (steps 0, 4, 8, 12...) */
    if ((eng->step & 3u) == 0u &&
        (eng->live.metro_mode == 2u || (eng->live.metro_mode == 1u && eng->rec_arm))) {
        eng->metro_hz  = ((eng->step % 16u) == 0u) ? 1320.0f : 880.0f;
        eng->metro_env = ((eng->step % 16u) == 0u) ? 0.34f : 0.22f;
        eng->metro_ph  = 0.0f;
    }

    /* Optional Vocal/Stab accent only if user explicitly selected a fixed Stab Bank (1..12) */
    if (eng->live.stab_bank > 0u &&
        eng->step == (uint8_t)(len - 4u) && ((eng->wraps & 1u) == 1u)) {
        trigger_rom_stab_now(eng, pick_style_stab(eng, false), 0, 0.72f);
    }
}

static void drain_commands(omx_engine_t *eng)
{
    omx_msg_t msg;
    while (omx_spsc_pop(&eng->cmd_q, &msg)) {
        switch (msg.type) {
        case OMX_CMD_PLAY: if (!eng->playing) { seq_start(eng); midi_tx_push(eng, 0xFAu); } break;
        case OMX_CMD_STOP: if (eng->playing)  { seq_stop(eng);  midi_tx_push(eng, 0xFCu); } break;
        case OMX_CMD_GEN_TRACK: case OMX_CMD_GEN_SONG: case OMX_CMD_GEN_RHYTHM:
        case OMX_CMD_GEN_MELODY: case OMX_CMD_GEN_INSPIRE: case OMX_CMD_ALTER_MELODY:
        case OMX_CMD_ALTER_RHYTHM: case OMX_CMD_SWAP_ENGINE: case OMX_CMD_LOAD_PRESET:
        case OMX_CMD_LOAD_SLOT:
            if (eng->playing && msg.type != OMX_CMD_SWAP_ENGINE && msg.type != OMX_CMD_LOAD_PRESET) {
                eng->pending_cmd = msg.type; eng->pending_a = msg.a; eng->pending_b = msg.b; eng->pending_seed = (uint32_t)msg.i32;
            } else {
                apply_op(eng, msg.type, msg.a, msg.b, (uint32_t)msg.i32);
            }
            break;
        case OMX_CMD_TRIG_STAB:
            trigger_rom_stab_now(eng, msg.a, (int8_t)((int)msg.b - 12), 0.84f);
            break;
        case OMX_CMD_UNDO: (void)omx_engine_pop_undo(eng); break;
        case OMX_CMD_CHOP_KEYS:
            eng->key_mask = (uint32_t)msg.i32; eng->chop_white = msg.a; eng->chop_black = msg.b;
            omx_chop_set_keys(&eng->chop, eng->key_mask, eng->chop_white, eng->chop_black);
            break;
        case OMX_CMD_LIVE_KEY: handle_live_key(eng, msg.a, msg.b != 0u); break;
        case OMX_CMD_CLEAR_USER: {
            uint8_t ti = msg.a % OMX_TRACKS;
            omx_engine_push_undo(eng);
            for (uint8_t s = 0u; s < OMX_STEPS; ++s) eng->live.trk[ti].steps[s].r_flags = 0u;
            eng->live.trk[ti].origin = OMX_ORIGIN_USER;
            eng->user_seed[ti] = eng->live.trk[ti];
            eng->has_user_seed[ti] = true;
            eng->step_cursor = 0u; eng->dirty_gen++;
            break;
        }
        case OMX_CMD_SET_SPEAKER:
            eng->bank.speaker_mode = msg.a ? 1u : 0u;
            omx_engine_sync_hardware(eng);
            break;
        case OMX_CMD_PANIC:
            seq_stop(eng);
            for (uint8_t k = 0u; k < OMX_TRACKS; ++k) omx_voice_reset(&eng->voices[k]);
            eng->stab_active_id = 0xFFu;
            omx_fx_reset(&eng->fx);
            omx_chop_set_keys(&eng->chop, 0u, 255u, 255u);
            break;
        default: break;
        }
    }
}

void omx_engine_process(omx_engine_t *eng, float *out_lr, uint32_t frames)
{
    if (!eng || !out_lr || frames == 0u) return;
    drain_commands(eng);

    float bpm = (float)omx_clampi(eng->live.p[AP_BPM], 65, 180);
    omx_fx_set_tempo(&eng->fx, bpm);
    const float rom_step = OMX_ROM_SR / (float)eng->sr;

    bool any_solo = false;
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) if (eng->live.trk[k].solo) any_solo = true;

    uint32_t done = 0u;
    while (done < frames) {
        uint32_t sub = frames - done;
        if (sub > OMX_MAX_BLOCK) sub = OMX_MAX_BLOCK;

        tick_arpeggiator(eng, sub);
        if (eng->stab_flash > 0.001f) eng->stab_flash *= 0.92f;

        if (eng->playing) {
            if (!eng->fired && eng->sample_in_step == 0u) { fire_step(eng); eng->fired = true; }
            uint32_t dist = (eng->step_len > eng->sample_in_step) ? (eng->step_len - eng->sample_in_step) : 1u;
            for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
                if (eng->gate_off_at[k] != OMX_NONE_U32) {
                    if (eng->sample_in_step >= eng->gate_off_at[k]) {
                        if (eng->gate_open[k]) { omx_voice_note_off(&eng->voices[k]); eng->gate_open[k] = false; }
                        eng->gate_off_at[k] = OMX_NONE_U32;
                    } else {
                        uint32_t gd = eng->gate_off_at[k] - eng->sample_in_step;
                        if (gd < dist) dist = gd;
                    }
                }
            }
            if (dist < sub) sub = dist ? dist : 1u;
        }

        memset(eng->dry_l,  0, sub * sizeof(float));
        memset(eng->dry_r,  0, sub * sizeof(float));
        memset(eng->sdly_l, 0, sub * sizeof(float));
        memset(eng->sdly_r, 0, sub * sizeof(float));
        memset(eng->srev_l, 0, sub * sizeof(float));
        memset(eng->srev_r, 0, sub * sizeof(float));

        /* Render only active (non-idle, non-silenced) tracks -> massive idle CPU savings on FM-1! */
        static void (*volatile const p_voice_render)(omx_voice_t *, const omx_track_t *, uint8_t, float *, float *, uint32_t) = omx_voice_render;
        for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
            const omx_trk_t *t = &eng->live.trk[k];
            bool silenced = any_solo ? !t->solo : (t->mute != 0u);
            if ((silenced && eng->voices[k].sm_vol < 0.001f) || omx_voice_is_idle(&eng->voices[k], t->engine)) {
                eng->voices[k].vu *= 0.72f;
                continue;
            }

            p_voice_render(&eng->voices[k], &eng->live, k, eng->trk_l, eng->trk_r, sub);
            float sd = (float)t->send_dly * 0.01f;
            float sr = (float)t->send_rev * 0.01f;
            float mg = silenced ? 0.0f : 0.62f;
            for (uint32_t i = 0u; i < sub; ++i) {
                float l = eng->trk_l[i] * mg;
                float r = eng->trk_r[i] * mg;
                eng->dry_l[i]  += l;      eng->dry_r[i]  += r;
                eng->sdly_l[i] += l * sd; eng->sdly_r[i] += r * sd;
                eng->srev_l[i] += l * sr; eng->srev_r[i] += r * sr;
            }
        }

        /* Mix Pitch-Tracked Vocal Chop / Club Chant / Rave & Dub Chord Stab into Dry + Dub Delay/Reverb! */
        if (eng->stab_active_id < OMX_VC_COUNT) {
            const omx_rom_sample_t *cs = &omx_rom_chops[eng->stab_active_id];
            float pl = 1.0f - eng->stab_pan;
            float pr = eng->stab_pan;
            for (uint32_t i = 0u; i < sub; ++i) {
                if ((uint32_t)eng->stab_pos + 1u >= cs->len) {
                    eng->stab_active_id = 0xFFu;
                    break;
                }
                float v = omx_rom_sample_at(cs, eng->stab_pos) * eng->stab_vel;
                eng->stab_pos += eng->stab_rate;
                float vl = v * pl, vr = v * pr;
                eng->dry_l[i]  += vl;        eng->dry_r[i]  += vr;
                eng->sdly_l[i] += vl * 0.55f; eng->sdly_r[i] += vr * 0.55f;
                eng->srev_l[i] += vl * 0.48f; eng->srev_r[i] += vr * 0.48f;
            }
        }

        /* Mix Seamless Prime-Length Analog Glue Texture (Vinyl Crackle / Warm Tape Hiss / Velvet Air) */
        if (eng->playing && eng->live.tex_mode >= 1u && eng->live.tex_mode <= OMX_TX_COUNT && eng->live.tex_lvl > 0u) {
            const omx_rom_sample_t *tx = &omx_rom_textures[(eng->live.tex_mode - 1u) % OMX_TX_COUNT];
            float tg = (float)eng->live.tex_lvl * 0.0011f; /* Tasteful -36..-19 dB analog floor */
            float lim = (float)(tx->len - 2u);
            for (uint32_t i = 0u; i < sub; ++i) {
                eng->dry_l[i] += omx_rom_sample_at(tx, eng->tex_pos_l) * tg;
                eng->dry_r[i] += omx_rom_sample_at(tx, eng->tex_pos_r) * tg;
                eng->tex_pos_l += rom_step;
                if (eng->tex_pos_l >= lim) eng->tex_pos_l -= lim;
                eng->tex_pos_r += rom_step * 0.9973f;
                if (eng->tex_pos_r >= lim) eng->tex_pos_r -= lim;
            }
        }

        /* Mix subtle Looper Metronome Click when active */
        if (eng->metro_env > 0.0005f) {
            float inc = eng->metro_hz / (float)eng->sr;
            for (uint32_t i = 0u; i < sub; ++i) {
                float mc = omx_sin_phase(eng->metro_ph) * eng->metro_env;
                eng->metro_ph += inc; if (eng->metro_ph >= 1.0f) eng->metro_ph -= 1.0f;
                eng->metro_env *= 0.992f;
                eng->dry_l[i] += mc;
                eng->dry_r[i] += mc;
            }
        }

        static void (*volatile const p_fx_pre)(omx_fx_t *, const omx_track_t *, float *, float *,
                                               const float *, const float *, const float *, const float *, uint32_t) = omx_fx_pre_chop;
        static void (*volatile const p_fx_post)(omx_fx_t *, const omx_track_t *, float *, float *, float *, uint32_t) = omx_fx_post_chop;
        p_fx_pre(&eng->fx, &eng->live, eng->dry_l, eng->dry_r,
                 eng->sdly_l, eng->sdly_r, eng->srev_l, eng->srev_r, sub);
        omx_chop_process(&eng->chop, eng->dry_l, eng->dry_r, sub, bpm);
        p_fx_post(&eng->fx, &eng->live, eng->dry_l, eng->dry_r, &out_lr[done * 2u], sub);

        if (eng->playing) {
            eng->sample_in_step += sub;
            if (eng->sample_in_step >= eng->step_len) {
                eng->sample_in_step = 0u; eng->fired = false;
                eng->step++;
                uint8_t len = omx_song_length_steps(&eng->live);
                bool bar_b = ((eng->step % 16u) == 0u) || (eng->step >= len);
                if (eng->step >= len) { eng->step = 0u; eng->wraps++; }
                if (bar_b) {
                    automix_on_bar(eng);
                    if (eng->pending_cmd != OMX_CMD_NONE) {
                        uint8_t c = eng->pending_cmd, a = eng->pending_a, b = eng->pending_b;
                        uint32_t sd = eng->pending_seed;
                        eng->pending_cmd = OMX_CMD_NONE;
                        apply_op(eng, c, a, b, sd);
                    }
                }
                eng->step_len = omx_engine_step_len_for(eng, eng->step);
            }
        }
        done += sub;
    }
}

bool omx_engine_post_play(omx_engine_t *eng, bool start)
{
    if (!eng) return false;
    omx_msg_t m = { .type = (uint8_t)(start ? OMX_CMD_PLAY : OMX_CMD_STOP) };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_cmd(omx_engine_t *eng, uint8_t cmd_type, uint8_t a, uint8_t b, uint32_t seed)
{
    if (!eng) return false;
    omx_msg_t m = { .type = cmd_type, .a = a, .b = b, .i32 = (int32_t)seed };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_undo(omx_engine_t *eng)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_UNDO };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_chop_keys(omx_engine_t *eng, uint32_t key_mask, uint8_t white_idx, uint8_t black_idx)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_CHOP_KEYS, .a = white_idx, .b = black_idx, .i32 = (int32_t)key_mask };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_live_key(omx_engine_t *eng, uint8_t key_id, bool pressed)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_LIVE_KEY, .a = key_id, .b = pressed ? 1u : 0u };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_trig_stab(omx_engine_t *eng, uint8_t stab_idx, int8_t semi_ofs)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_TRIG_STAB, .a = stab_idx, .b = (uint8_t)omx_clampi((int)semi_ofs + 12, 0, 24) };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_load_slot(omx_engine_t *eng, uint8_t slot)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_LOAD_SLOT, .a = slot };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_midi_byte(omx_engine_t *eng, uint8_t byte)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_MIDI_BYTE, .a = byte };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_panic(omx_engine_t *eng)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_PANIC };
    return omx_spsc_push(&eng->cmd_q, &m);
}
bool omx_engine_post_speaker(omx_engine_t *eng, uint8_t mode)
{
    if (!eng) return false;
    omx_msg_t m = { .type = OMX_CMD_SET_SPEAKER, .a = mode };
    return omx_spsc_push(&eng->cmd_q, &m);
}
size_t omx_engine_pop_midi_tx(omx_engine_t *eng, uint8_t *dst, size_t max_len)
{
    if (!eng || !dst || max_len == 0u) return 0u;
    size_t n = 0u;
    while (n < max_len && eng->midi_tx_r != eng->midi_tx_w) {
        dst[n++] = eng->midi_tx_buf[eng->midi_tx_r];
        eng->midi_tx_r = (uint8_t)((eng->midi_tx_r + 1u) & 31u);
    }
    return n;
}
