/* OMNIMATRIX v2.0.0 - 4-Track Open-Engine Hybrid ROM + Demoscene Groovebox Engine */
#ifndef OMX_ENGINE_H
#define OMX_ENGINE_H

#include "omx/types.h"
#include "omx/spsc.h"
#include "omx/voice.h"
#include "omx/fx.h"
#include "omx/chop.h"

typedef enum {
    OMX_CMD_NONE = 0,
    OMX_CMD_PLAY,
    OMX_CMD_STOP,
    OMX_CMD_GEN_TRACK,     /* a = trk_idx */
    OMX_CMD_GEN_SONG,      /* a = rand_engines (0/1) */
    OMX_CMD_GEN_RHYTHM,    /* a = trk_idx */
    OMX_CMD_GEN_MELODY,    /* a = trk_idx */
    OMX_CMD_GEN_INSPIRE,   /* a = trk_idx */
    OMX_CMD_ALTER_MELODY,  /* a = trk_idx, b = level 1..4 */
    OMX_CMD_ALTER_RHYTHM,  /* a = trk_idx, b = level 1..4 */
    OMX_CMD_SWAP_ENGINE,   /* a = trk_idx, b = new_engine 0..5 */
    OMX_CMD_LOAD_PRESET,   /* a = trk_idx, b = preset_idx 0..17 (keeps user notes!) */
    OMX_CMD_TRIG_STAB,     /* a = stab_idx 0..11, b = semi_offset + 12 */
    OMX_CMD_UNDO,
    OMX_CMD_CHOP_KEYS,
    OMX_CMD_LIVE_KEY,      /* a = key_id, b = pressed */
    OMX_CMD_CLEAR_USER,    /* a = trk_idx */
    OMX_CMD_LOAD_SLOT,
    OMX_CMD_MIDI_BYTE,
    OMX_CMD_PANIC,
    OMX_CMD_SET_SPEAKER
} omx_cmd_type_t;

typedef struct {
    uint32_t     sr;
    uint32_t     rng;
    uint32_t     dirty_gen;
    bool         flash_ok;
    uint32_t     flash_saves;

    omx_track_t  live;                       /* Active 4-track song */
    omx_trk_t    user_seed[OMX_TRACKS];      /* Protected pristine user recording per track! */
    bool         has_user_seed[OMX_TRACKS];
    omx_save_t   bank;                       /* 16 full 4-track song slots in Flash */

    omx_track_t  undo_ring[OMX_UNDO_MAX];
    uint8_t      undo_head;
    uint8_t      undo_count;

    uint8_t      active_trk;                 /* 0..3 currently focused track */
    bool         playing;
    uint8_t      step;
    uint32_t     sample_in_step;
    uint32_t     step_len;
    uint32_t     gate_off_at[OMX_TRACKS];
    bool         fired;
    bool         gate_open[OMX_TRACKS];
    uint32_t     wraps;

    /* Clean Metronome Click (beats 1..4) & Track Preset Index */
    float        metro_ph;
    float        metro_env;
    float        metro_hz;
    uint8_t      trk_preset[OMX_TRACKS];
    uint8_t      last_live_key;
    uint8_t      automix_bar;
    uint8_t      automix_scene;

    /* Global Pitch-Tracked ROM Vocal Chop / Club Chant / Rave & Dub Stab Voice + Analog Texture */
    float        stab_pos;
    float        stab_rate;
    float        stab_vel;
    float        stab_pan;
    uint8_t      stab_active_id;             /* 0..11 or 0xFF when idle */
    uint8_t      stab_last_id;               /* Most recent stab index for UI readout */
    float        stab_flash;                 /* 0..1 pulse for Demoscene visual explosions */
    float        tex_pos_l;
    float        tex_pos_r;

    /* Live Play / Step-Seq / Arpeggiator / Recording state (operates on active_trk!) */
    uint8_t      kbd_mode;                   /* OMX_KBD_CHOP or OMX_KBD_PLAY */
    uint8_t      play_mode;                  /* LIVE, STEP, ARP_UP..ARP_RND */
    uint8_t      arp_rate;
    int8_t       rec_oct;
    bool         rec_arm;
    bool         rec_replace;
    uint8_t      step_cursor;
    uint32_t     arp_sample_acc;
    uint8_t      arp_idx;
    int8_t       arp_dir;

    /* Pending bar-quantized op */
    uint8_t      pending_cmd;
    uint8_t      pending_a;
    uint8_t      pending_b;
    uint32_t     pending_seed;

    /* 4 simultaneous multi-engine voices + Shared Master FX + 27-key CHOP */
    omx_voice_t  voices[OMX_TRACKS];
    omx_fx_t     fx;
    omx_chop_t   chop;
    omx_spsc_t   cmd_q;

    uint32_t     key_mask;
    uint8_t      chop_white;
    uint8_t      chop_black;

    uint8_t      midi_status, midi_d0, midi_need;
    uint8_t      midi_tx_buf[32];
    uint8_t      midi_tx_r, midi_tx_w;

    float        trk_l[OMX_MAX_BLOCK], trk_r[OMX_MAX_BLOCK];
    float        dry_l[OMX_MAX_BLOCK], dry_r[OMX_MAX_BLOCK];
    float        sdly_l[OMX_MAX_BLOCK], sdly_r[OMX_MAX_BLOCK];
    float        srev_l[OMX_MAX_BLOCK], srev_r[OMX_MAX_BLOCK];
} omx_engine_t;

void     omx_engine_init(omx_engine_t *eng, uint32_t sample_rate);
void     omx_engine_sync_hardware(omx_engine_t *eng);
void     omx_engine_process(omx_engine_t *eng, float *out_lr, uint32_t frames);

bool     omx_engine_post_play(omx_engine_t *eng, bool start);
bool     omx_engine_post_cmd(omx_engine_t *eng, uint8_t cmd_type, uint8_t a, uint8_t b, uint32_t seed);
bool     omx_engine_post_undo(omx_engine_t *eng);
bool     omx_engine_post_chop_keys(omx_engine_t *eng, uint32_t key_mask, uint8_t white_idx, uint8_t black_idx);
bool     omx_engine_post_live_key(omx_engine_t *eng, uint8_t key_id, bool pressed);
bool     omx_engine_post_trig_stab(omx_engine_t *eng, uint8_t stab_idx, int8_t semi_ofs);
bool     omx_engine_post_load_slot(omx_engine_t *eng, uint8_t slot);
bool     omx_engine_post_midi_byte(omx_engine_t *eng, uint8_t byte);
bool     omx_engine_post_panic(omx_engine_t *eng);
bool     omx_engine_post_speaker(omx_engine_t *eng, uint8_t mode);
size_t   omx_engine_pop_midi_tx(omx_engine_t *eng, uint8_t *dst, size_t max_len);

void     omx_engine_push_undo(omx_engine_t *eng);
bool     omx_engine_pop_undo(omx_engine_t *eng);
void     omx_engine_save_to_slot(omx_engine_t *eng, uint8_t slot);
void     omx_engine_load_from_slot(omx_engine_t *eng, uint8_t slot);
uint32_t omx_engine_step_len_for(const omx_engine_t *eng, uint8_t s);
const char *omx_preset_name(uint8_t preset_idx);
void     omx_apply_preset(omx_track_t *song, uint8_t trk_idx, uint8_t preset_idx);

#endif
