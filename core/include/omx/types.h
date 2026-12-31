/* OMNIMATRIX v1.0.0 - 4-Track Open-Engine MATRIX Groovebox Types (FM-1_756)
 * Each of the 4 open tracks can run ANY of the 6 MATRIX engines (SUB, PAD, LEAD, KEY, BEAT, WOOD),
 * including stacking duplicate engines across tracks, with unified harmony/clock, shared FX sends,
 * Live/Step/Arp recording, [USER] protection, INSPIRE/POLISH per track, and 27-key Moon CHOP FX! */
#ifndef OMX_TYPES_H
#define OMX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OMX_MAGIC          0x31584D4Fu /* 'OMX1' */
#define OMX_FORMAT_VERSION 1u
#define OMX_MAX_BLOCK      256u
#define OMX_CTRL_BLOCK     8u

#define OMX_TRACKS         4u
#define OMX_STEPS          32u
#define OMX_SLOTS          16u   /* 16 full 4-track Groovebox Songs in 2x16 KiB A/B Flash! */
#define OMX_UNDO_MAX       8u

/* The 6 Selectable MATRIX Engines per Track */
typedef enum {
    OMX_ENG_SUB = 0,  /* TB-303 Acid Bass */
    OMX_ENG_PAD,      /* Morphing 3-Voice Atmospheric Pad */
    OMX_ENG_LEAD,     /* Contoured Dual-Osc Sync/FM Solo Lead */
    OMX_ENG_KEY,      /* 4-Voice Polyphonic Chords / Stabs / DX7 Rhodes */
    OMX_ENG_BEAT,     /* 6-Piece Hybrid Drum Machine + Rolls */
    OMX_ENG_WOOD,     /* 6-Voice Modal Wood/Skin World Percussion + Flams */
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

/* Track Content Origin */
#define OMX_ORIGIN_GEN      0u   /* [GEN] Generative */
#define OMX_ORIGIN_USER     1u   /* [USR] User-recorded (protected!) */
#define OMX_ORIGIN_INSPIRED 2u   /* [INS] Algo Inspire variation from User recording */

/* Keyboard Input Mode (toggled safely by holding EDIT 0.7s) */
#define OMX_KBD_CHOP        0u
#define OMX_KBD_PLAY        1u

typedef enum {
    OMX_PMODE_LIVE = 0,
    OMX_PMODE_STEP,
    OMX_PMODE_ARP_UP,
    OMX_PMODE_ARP_DN,
    OMX_PMODE_ARP_UD,
    OMX_PMODE_ARP_RND,
    OMX_PMODE_COUNT
} omx_play_mode_t;

/* Global Song & Master FX parameters (compatible with shared knob/param helpers) */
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
    uint8_t    tone;       /* 0..100 wave / model / kit / layers */
    uint8_t    decay;      /* 0..100 decay / env / roll */
    uint8_t    density;    /* 15..100 */
    uint8_t    chaos;      /* 0..100 */
    int8_t     oct_shift;  /* -1..+1 */
    uint8_t    reserved;
    omx_step_t steps[OMX_STEPS];
} omx_trk_t;

/* Full 4-Track Groovebox Song (named omx_track_t for shared storage compatibility!) */
typedef struct {
    uint8_t   used;
    uint8_t   root;        /* Global harmonic root 36..55 */
    uint8_t   scale;       /* Global harmonic scale 0..5 */
    uint8_t   automix;     /* 0=manual, 1=Club Auto-Mix active */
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
