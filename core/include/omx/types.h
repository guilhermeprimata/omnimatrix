/* OMNIMATRIX v2.0.0 - 4-Track Open-Engine Hybrid ROM + Demoscene Groovebox Types (FM-1_756)
 * Each of the 4 open tracks can run ANY of the 6 MATRIX engines (SUB, PAD, LEAD, KEY, BEAT, WOOD)
 * with D-50/M1 Hybrid ROM Transients, Vintage Classic One-Shots, 128-Frame ROM Wavetables,
 * 12 Pitch-Tracked Vocal Chops & Rave/Dub Stabs, Analog Vinyl/Tape/Air Textures,
 * 5-Theme Psychedelic/Vaporwave Visual Engine, Live/Step/Arp Rec + [USER] Lock + INSPIRE! */
#ifndef OMX_TYPES_H
#define OMX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OMX_MAGIC          0x33584D4Fu /* 'OMX3' Play-First Live Looper */
#define OMX_FORMAT_VERSION 3u
#define OMX_MAX_BLOCK      256u
#define OMX_CTRL_BLOCK     32u

#define OMX_TRACKS         4u
#define OMX_STEPS          32u
#define OMX_SLOTS          16u   /* 16 full 4-track Groovebox Songs in 2x16 KiB A/B Flash! */
#define OMX_UNDO_MAX       8u

/* The 6 Selectable MATRIX Engines per Track */
typedef enum {
    OMX_ENG_SUB = 0,  /* TB-303 Acid Bass + Hybrid Sub Wavetable */
    OMX_ENG_PAD,      /* Morphing 3-Voice Atmospheric Pad + 128-Frame ROM Wavetables */
    OMX_ENG_LEAD,     /* Contoured Dual-Osc Sync/FM Solo Lead + Brass Chiff / WT */
    OMX_ENG_KEY,      /* Polyphonic Chords / Stabs / DX7 Rhodes + Hammer/Tine ROM */
    OMX_ENG_BEAT,     /* 6-Piece Hybrid Drum Machine (D-50/M1 Transients + Linn/SP12/909 ROM) */
    OMX_ENG_WOOD,     /* 6-Voice Modal Wood/Skin World Percussion + Acoustic Skin/Clave/Mallet ROM */
    OMX_ENG_COUNT
} omx_eng_kind_t;

/* Step Rhythm Flags (bits 0..5 = drum/perc pieces for BEAT/WOOD; bit0=ON, bit6=ACC, bit7=TIE/GHOST) */
#define OMX_BIT_0          0x01u /* Kick / Surdo / Note ON */
#define OMX_BIT_1          0x02u /* Snare / Conga */
#define OMX_BIT_2          0x04u /* Clap / Clave */
#define OMX_BIT_3          0x08u /* CH / Marimba */
#define OMX_BIT_4          0x10u /* OH / Shaker */
#define OMX_BIT_5          0x20u /* Ride / Agogo */
#define OMX_RF_ON          0x3Fu
#define OMX_RF_ACCENT      0x40u
#define OMX_RF_TIE         0x80u

#define OMX_MF_SLIDE       0x01u /* Slide / Strum / Roll / Flam */
#define OMX_MF_RAW_MIDI    0x80u /* User-recorded direct MIDI note in oct */

#define OMX_PRESET_COUNT   18u

/* Track Content Origin */
#define OMX_ORIGIN_GEN      0u   /* [GEN] Starter / Helper */
#define OMX_ORIGIN_USER     1u   /* [USR] User-recorded loop */
#define OMX_ORIGIN_INSPIRED 2u   /* [INS] Polished from user loop */

/* Keyboard Input Mode (Play-First by default! Hold FX to toggle CHOP+STABS) */
#define OMX_KBD_PLAY        0u
#define OMX_KBD_CHOP        1u

/* Track rom_cfg bit packing: bits 0..1 = rom_mode (0=HYBRID,1=VINTAGE,2=SYNTH), bits 2..4 = wt_bank (0..7) */
#define OMX_ROM_CFG_PACK(mode, bank) ((uint8_t)(((mode) & 3u) | (((bank) & 7u) << 2)))
#define OMX_ROM_CFG_MODE(cfg)        ((uint8_t)(((cfg) & 3u) % 3u))
#define OMX_ROM_CFG_BANK(cfg)        ((uint8_t)(((cfg) >> 2) & 7u))

typedef enum {
    OMX_PMODE_LIVE = 0,
    OMX_PMODE_STEP,
    OMX_PMODE_ARP_UP,
    OMX_PMODE_ARP_DN,
    OMX_PMODE_ARP_UD,
    OMX_PMODE_ARP_RND,
    OMX_PMODE_COUNT
} omx_play_mode_t;

/* Global Song & Master FX parameters */
typedef enum {
    AP_BPM = 0,      /* 65..180 BPM */
    AP_SWING,        /* 50..75 % */
    AP_LENGTH,       /* 0..2 -> 8, 16, 32 steps */
    AP_COMPLEXITY,   /* 0..11 -> 12 Groovebox Vibe Presets */
    AP_COMP,         /* 0..100 Master Bus Glue Compressor */
    AP_DIST,         /* 0..100 Master Analog Tape Warmth */
    AP_REVERB,       /* 0..100 Master Send Reverb Return */
    AP_DELAY,        /* 0..100 Master Send Delay Return */
    AP_TUNE,         /* -12..+12 Global Master Transpose */
    AP_ACCENT,       /* 0..100 Global Groove Punch */
    AP_COUNT
} omx_global_param_t;

#define OMX_STYLE_COUNT 12u
#define OMX_SC_COUNT    6u

typedef struct {
    uint8_t r_flags;
    uint8_t gate;
    int8_t  degree;
    int8_t  oct;
    uint8_t m_flags;
} omx_step_t;

/* One Open Groovebox Track (can host ANY of the 6 MATRIX engines!) */
typedef struct {
    uint8_t    engine;     /* omx_eng_kind_t: 0..5 */
    uint8_t    origin;     /* OMX_ORIGIN_GEN / USER / INSPIRED */
    uint8_t    vol;        /* 0..100 */
    int8_t     pan;        /* -50..+50 */
    uint8_t    send_dly;   /* 0..100 */
    uint8_t    send_rev;   /* 0..100 */
    uint8_t    mute;       /* 0 or 1 */
    uint8_t    solo;       /* 0 or 1 */
    uint8_t    cutoff;     /* 0..100 live filter / DJ filter */
    uint8_t    reso;       /* 0..100 reso / skin / kick weight */
    uint8_t    tone;       /* 0..100 wave / wt morph / kit / layers */
    uint8_t    decay;      /* 0..100 decay / env / roll */
    uint8_t    density;    /* 15..100 */
    uint8_t    chaos;      /* 0..100 */
    int8_t     oct_shift;  /* -1..+1 */
    uint8_t    rom_cfg;    /* bits 0..1: HYBRID/VINTAGE/SYNTH, bits 2..4: WT bank 0..7 */
    omx_step_t steps[OMX_STEPS];
} omx_trk_t;

/* Full 4-Track Groovebox Song */
typedef struct {
    uint8_t   used;
    uint8_t   root;        /* Global harmonic root 36..55 */
    uint8_t   scale;       /* Global harmonic scale 0..5 */
    uint8_t   metro_mode;  /* 0=OFF, 1=REC ONLY (default), 2=ALWAYS */
    uint8_t   tex_mode;    /* 0=OFF, 1=VINYL, 2=TAPE, 3=AIR */
    uint8_t   tex_lvl;     /* 0..100 analog texture level */
    uint8_t   stab_bank;   /* 0=AUTO, 1..12=Vocal Chop / Rave-Dub Stab */
    uint8_t   vis_mode;    /* 0=AUTO-SCENE, 1..5=VAPOR84/TUNNEL/MANDALA/CRT3D/RAVE */
    int16_t   p[AP_COUNT];
    omx_trk_t trk[OMX_TRACKS];
} omx_track_t;

typedef struct {
    uint32_t    magic;
    uint8_t     active_slot;
    uint8_t     speaker_mode;
    uint8_t     midi_ch;
    uint8_t     reserved;
    omx_track_t slots[OMX_SLOTS];
} omx_save_t;

typedef struct {
    const char *name;
    int16_t     min;
    int16_t     max;
    int16_t     def;
} omx_param_info_t;

extern const omx_param_info_t omx_param_info[AP_COUNT];

#endif
