/* OMNIMATRIX v3.0.0 - Play-First 4-Track Live Looper Groovebox UI (Felucca x KidFM Workflow)
 * Every button matches its printed FM-1 label: PLAY=Play/Stop, REC=Loop Overdub, OCT-/+=Octave,
 * SELECT Knob=Track T1..T4, PRESETS Knob=18 Curated Patches, HOME=Looper <-> 5 Visuals! */
#ifndef OMX_UI_HEADER_H
#define OMX_UI_HEADER_H

#include "omx/engine.h"
#include "omx/vis.h"
#include "omx_hal.h"
#include <stdbool.h>
#include <stdint.h>

#define OMX_UI_W 240u
#define OMX_UI_H 240u

typedef enum {
    OMX_BTN_OCT_MINUS = 0, /* Octave Down (-2..+2) / Cancel in Slots */
    OMX_BTN_OCT_PLUS  = 1, /* Octave Up (-2..+2) / Confirm in Slots */
    OMX_BTN_FX        = 2, /* Tap: FX & Texture Page / Hold: Toggle [PLAY KEYS] <-> [CHOP+STABS] */
    OMX_BTN_SEL       = 3, /* Tap: Mute Active Track / Hold: Solo Active Track */
    OMX_BTN_ENV       = 4, /* Tap: Track Sound/Filter Page (CUT/RES/TONE/DEC) */
    OMX_BTN_LFO       = 5, /* Tap: Track ROM & 128-WT Page (ROM/WT/STAB/PAN) */
    OMX_BTN_EDIT      = 6, /* Tap: 4-Page Visual Help / Hold: Speaker Mode FM1 <-> LINE */
    OMX_BTN_GLO       = 7, /* Tap: 1-Tap INSPIRE/POLISH (or Fill Empty) / Hold: Clock/BPM/Len/Click */
    OMX_BTN_HOME      = 8, /* Tap: Toggle LOOPER HOME <-> 5-THEME VISUAL STAGE / Hold: Looper Home */
    OMX_BTN_SAVE      = 9, /* Tap: 16 Song Slots A1..B8 / Hold: Instant Quick-Save */
    OMX_BTN_ARP       = 10,/* Tap: Live Arpeggiator Page (toggle ARP ON/OFF) */
    OMX_BTN_SEQ       = 11,/* Tap: Step Sequencer Page / Hold: UNDO (8 levels) */
    OMX_BTN_PLAY      = 12,/* Tap: PLAY / STOP Transport! */
    OMX_BTN_REC       = 13,/* Tap: ARM/DISARM Live Loop Overdub (auto-starts Play) / Hold: Clear Track */
    OMX_BTN_COUNT     = 14
} omx_btn_t;

typedef enum {
    OMX_ENC_K1        = 0,
    OMX_ENC_K2        = 1,
    OMX_ENC_K3        = 2,
    OMX_ENC_K4        = 3,
    OMX_ENC_ALGORITHM = 4, /* Active Track FX Send (DLY+REV) */
    OMX_ENC_PRESETS   = 5, /* Browse 18 Curated Sound Patches (keeps your recorded loop!) */
    OMX_ENC_SELECT    = 6, /* Select Active Track T1..T4 (or Slot/Help Page)! */
    OMX_ENC_COUNT     = 7
} omx_enc_t;

#define AN_BG       0x0841u
#define AN_PANEL    0x10A3u
#define AN_PANEL2   0x1925u
#define AN_GRID     0x2967u
#define AN_YEL      0xFFE0u
#define AN_GLD      0xFEA0u
#define AN_GRN      0x3FE6u
#define AN_EMR      0x0734u
#define AN_MAG      0xF81Bu
#define AN_VIO      0x7B1Fu
#define AN_CYN      0x07FFu
#define AN_ORG      0xFC60u
#define AN_RED      0xF904u
#define AN_WHT      0xFFFFu
#define AN_DIM      0x632Cu
#define AN_TRANSP   0x0001u

typedef struct {
    uint16_t *fb;
    bool      dirty;
    uint16_t  dx0, dy0, dx1, dy1;
} omx_gfx_t;

void omx_gfx_init(omx_gfx_t *g, uint16_t *fb);
void omx_gfx_clear_dirty(omx_gfx_t *g);
void omx_gfx_mark_dirty(omx_gfx_t *g, uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void omx_gfx_put_pixel(omx_gfx_t *g, int x, int y, uint16_t c);
void omx_gfx_fill_rect(omx_gfx_t *g, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c);
void omx_gfx_draw_rect(omx_gfx_t *g, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c);
void omx_gfx_draw_line(omx_gfx_t *g, int x0, int y0, int x1, int y1, uint16_t c);
void omx_gfx_fill_circle(omx_gfx_t *g, int cx, int cy, int r, uint16_t c);
void omx_gfx_draw_circle(omx_gfx_t *g, int cx, int cy, int r, uint16_t c);
void omx_gfx_draw_text(omx_gfx_t *g, uint16_t x, uint16_t y, const char *s,
                       uint16_t fg, uint16_t bg, uint8_t scale);
void omx_gfx_acid_knob(omx_gfx_t *g, int cx, int cy, int r, uint8_t pct,
                       uint16_t col, const char *label, const char *val);
void omx_gfx_acid_blob(omx_gfx_t *g, int cx, int cy, int r, float cutoff, float reso,
                       float accent_flash, float slide_amt, float dist_amt,
                       uint8_t bpm, float complexity, float weight, uint32_t anim_ms);
void omx_gfx_acid_cassette(omx_gfx_t *g, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                           const char *label, bool used, bool selected, bool cur_active, uint16_t col);
void omx_gfx_acid_help_board(omx_gfx_t *g, uint32_t anim_ms);

typedef enum {
    OMX_SCR_SPLASH = 0,
    OMX_SCR_LOOPER,      /* 4-Track Horizontal Live Looper Home (Default! KidFM x Felucca) */
    OMX_SCR_VISUAL,      /* 5-Theme Psychedelic, Demoscene & Vaporwave Stage + 4-Track HUD */
    OMX_SCR_SOUND,       /* ENV: Active Track Sound/Filter (CUT/RES/TONE/DECAY) */
    OMX_SCR_FX,          /* FX: Master Delay/Reverb/Tape Warmth/Analog Texture */
    OMX_SCR_ROM,         /* LFO: Hybrid D-50/M1 ROM Mode, 128 Wavetables, Stabs & Pan */
    OMX_SCR_ARP,         /* ARP: Live Arpeggiator (Mode/Rate/Octave/Overdub) */
    OMX_SCR_SEQ,         /* SEQ: Manual Step Sequencer (Cursor/Gate/Acc/Clear Step) */
    OMX_SCR_GLOBAL,      /* GLO: BPM/Swing/Loop Length/Metronome */
    OMX_SCR_SLOTS,       /* SAVE: 16 Full-Song Cassette Slots (A1..B8) */
    OMX_SCR_HELP,        /* EDIT: 4-Page Visual FM-1 Map & Live Looper Guide */
    OMX_SCR_COUNT
} omx_screen_t;

typedef struct {
    omx_gfx_t       gfx;
    omx_screen_t    screen;
    omx_screen_t    return_screen;
    uint8_t         slot_cursor;    /* 0..15 */
    bool            slot_mode_load;
    bool            slot_confirm_overwrite;
    uint8_t         help_page;
    omx_vis_state_t vis;

    bool            btn_down[OMX_BTN_COUNT];
    uint16_t        btn_hold_ms[OMX_BTN_COUNT];
    bool            btn_hold_fired[OMX_BTN_COUNT];

    uint32_t        splash_ms;
    uint32_t        anim_ms;
    uint16_t        beat1_flash_ms;
    char            toast[32];
    uint16_t        toast_ms;
    bool            flash_save_req;
    uint16_t        save_led_ms;
    bool            needs_redraw;
    uint8_t         last_step;
    bool            last_playing;
} omx_ui_t;

void    omx_vis_tick(omx_vis_state_t *vs, const omx_engine_t *eng);
uint8_t omx_vis_active_scene(const omx_vis_state_t *vs, const omx_engine_t *eng);
void    omx_vis_render(omx_gfx_t *g, omx_vis_state_t *vs, const omx_engine_t *eng, uint32_t anim_ms);

void    omx_ui_init(omx_ui_t *ui, uint16_t *fb);
void    omx_ui_toast(omx_ui_t *ui, const char *msg);
void    omx_ui_service(omx_ui_t *ui, omx_engine_t *eng, uint32_t dt_ms);
void    omx_ui_on_button(omx_ui_t *ui, omx_engine_t *eng, uint16_t btn_id, bool pressed);
void    omx_ui_on_key(omx_ui_t *ui, omx_engine_t *eng, uint16_t key_id, bool pressed);
void    omx_ui_on_encoder(omx_ui_t *ui, omx_engine_t *eng, uint16_t enc_id, int16_t delta);
void    omx_ui_render(omx_ui_t *ui, const omx_engine_t *eng);
uint8_t omx_ui_btn_led(const omx_ui_t *ui, const omx_engine_t *eng, uint16_t btn_id);
uint8_t omx_ui_key_led(const omx_ui_t *ui, const omx_engine_t *eng, uint16_t key_id);

#endif
