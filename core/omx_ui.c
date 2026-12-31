/* OMNIMATRIX v3.0.0 - Play-First 4-Track Live Looper UI (Felucca x KidFM Workflow)
 * 100% printed-label intuitive: PLAY=Play/Stop, REC=Loop Overdub, OCT-/+=Octave,
 * SELECT=Track T1..T4, PRESETS=18 Sound Patches, HOME=Looper <-> 5 Visuals! */
#include "omx/ui.h"
#include <stdio.h>
#include <string.h>

static const uint16_t k_eng_col[OMX_ENG_COUNT] = {
    AN_YEL, /* SUB  */
    AN_VIO, /* PAD  */
    AN_MAG, /* LEAD */
    AN_EMR, /* KEY  */
    AN_CYN, /* BEAT */
    AN_ORG  /* WOOD */
};
static const char *const k_notes[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
static const char *const k_drum_pads[6] = { "KICK","SNARE","CLAP","CH","OH","RIDE" };
static const char *const k_wood_pads[6] = { "SURDO","CONGA","CLAVE","MARIM","SHAKE","AGOGO" };
static const char *const k_arp_mode[5] = { "OFF","UP","DOWN","UP-DN","RAND" };
static const char *const k_rate[4] = { "1/8","1/16","1/16T","1/32" };
static const char *const k_metro[3] = { "OFF","REC","ON" };

static void fmt_slot(char *dst, uint8_t s)
{
    s %= OMX_SLOTS;
    dst[0] = (char)('A' + (s / 8u));
    dst[1] = (char)('1' + (s % 8u));
    dst[2] = '\0';
}

static bool track_has_notes(const omx_trk_t *t, uint8_t len)
{
    for (uint8_t s = 0u; s < len && s < OMX_STEPS; ++s) {
        if (t->steps[s].r_flags & OMX_RF_ON) return true;
    }
    return false;
}

static uint32_t next_seed(omx_ui_t *ui, const omx_engine_t *eng)
{
    return (ui->anim_ms * 2654435761u) ^ ((uint32_t)eng->step << 20) ^ eng->dirty_gen ^ 0x4F4D5899u;
}

void omx_ui_init(omx_ui_t *ui, uint16_t *fb)
{
    if (!ui) return;
    memset(ui, 0, sizeof(*ui));
    omx_gfx_init(&ui->gfx, fb);
    ui->screen = OMX_SCR_SPLASH;
    ui->return_screen = OMX_SCR_LOOPER;
    ui->needs_redraw = true;
}

void omx_ui_toast(omx_ui_t *ui, const char *msg)
{
    if (!ui || !msg) return;
    snprintf(ui->toast, sizeof(ui->toast), "%s", msg);
    ui->toast_ms = 1350u;
    ui->needs_redraw = true;
}

static void open_screen(omx_ui_t *ui, omx_screen_t s)
{
    if (ui->screen != s) {
        if (s == OMX_SCR_SLOTS || s == OMX_SCR_HELP) ui->return_screen = ui->screen;
        ui->screen = s;
    }
    ui->needs_redraw = true;
}

void omx_ui_service(omx_ui_t *ui, omx_engine_t *eng, uint32_t dt_ms)
{
    if (!ui || !eng) return;
    ui->anim_ms += dt_ms;
    if (ui->screen == OMX_SCR_VISUAL) {
        omx_vis_tick(&ui->vis, eng);
    }

    if (ui->screen == OMX_SCR_SPLASH) {
        ui->splash_ms += dt_ms;
        ui->needs_redraw = true;
        if (ui->splash_ms >= 900u) { ui->screen = OMX_SCR_LOOPER; ui->needs_redraw = true; }
    }
    if (ui->toast_ms > 0u) {
        ui->toast_ms = (dt_ms >= ui->toast_ms) ? 0u : (uint16_t)(ui->toast_ms - dt_ms);
        if (ui->toast_ms == 0u) ui->needs_redraw = true;
    }
    if (ui->beat1_flash_ms > 0u) {
        ui->beat1_flash_ms = (dt_ms >= ui->beat1_flash_ms) ? 0u : (uint16_t)(ui->beat1_flash_ms - dt_ms);
    }
    if (ui->save_led_ms > 0u) {
        ui->save_led_ms = (dt_ms >= ui->save_led_ms) ? 0u : (uint16_t)(ui->save_led_ms - dt_ms);
    }

    uint8_t ti = eng->active_trk % OMX_TRACKS;

    for (uint16_t b = 0u; b < OMX_BTN_COUNT; ++b) {
        if (!ui->btn_down[b] || ui->btn_hold_fired[b]) continue;
        ui->btn_hold_ms[b] = (uint16_t)(ui->btn_hold_ms[b] + dt_ms);

        if (b == OMX_BTN_REC && ui->btn_hold_ms[b] >= 700u) {
            /* Hold REC -> Clear Active Track cleanly (Undoable with SEQ Hold!) */
            ui->btn_hold_fired[b] = true;
            (void)omx_engine_post_cmd(eng, OMX_CMD_CLEAR_USER, ti, 0u, 0u);
            char m[32]; snprintf(m, sizeof(m), "CLEARED T%u LOOP! (SEQ*:UNDO)", (unsigned)(ti + 1u));
            omx_ui_toast(ui, m);
        } else if (b == OMX_BTN_FX && ui->btn_hold_ms[b] >= 600u) {
            /* Hold FX -> Toggle 27 Keys between [PLAY KEYS] (default) and [CHOP FX + TOP4 STABS]! */
            ui->btn_hold_fired[b] = true;
            eng->kbd_mode = (eng->kbd_mode == OMX_KBD_PLAY) ? OMX_KBD_CHOP : OMX_KBD_PLAY;
            eng->key_mask = 0u;
            (void)omx_engine_post_chop_keys(eng, 0u, 255u, 255u);
            omx_ui_toast(ui, (eng->kbd_mode == OMX_KBD_CHOP) ? "KEYS: CHOP FX + 4 STABS" : "KEYS: LIVE INSTRUMENT");
        } else if (b == OMX_BTN_SEL && ui->btn_hold_ms[b] >= 600u) {
            /* Hold SEL -> Solo / Unsolo Active Track */
            ui->btn_hold_fired[b] = true;
            eng->live.trk[ti].solo = eng->live.trk[ti].solo ? 0u : 1u;
            char m[24]; snprintf(m, sizeof(m), "T%u SOLO: %s", (unsigned)(ti + 1u), eng->live.trk[ti].solo ? "ON" : "OFF");
            omx_ui_toast(ui, m);
        } else if (b == OMX_BTN_SEQ && ui->btn_hold_ms[b] >= 600u) {
            /* Hold SEQ -> UNDO last overdub / clear / inspire! */
            ui->btn_hold_fired[b] = true;
            (void)omx_engine_post_undo(eng);
            omx_ui_toast(ui, eng->undo_count > 0u ? "UNDO!" : "NOTHING TO UNDO");
        } else if (b == OMX_BTN_GLO && ui->btn_hold_ms[b] >= 550u) {
            /* Hold GLO -> Open CLOCK & LOOP (BPM / Swing / Loop Len / Click) */
            ui->btn_hold_fired[b] = true;
            ui->screen = (ui->screen == OMX_SCR_GLOBAL) ? OMX_SCR_LOOPER : OMX_SCR_GLOBAL;
            omx_ui_toast(ui, (ui->screen == OMX_SCR_GLOBAL) ? "CLOCK: BPM / SWING / LEN" : "4-TRACK LOOPER HOME");
        } else if (b == OMX_BTN_HOME && ui->btn_hold_ms[b] >= 600u) {
            ui->btn_hold_fired[b] = true;
            ui->screen = OMX_SCR_LOOPER;
            omx_ui_toast(ui, "4-TRACK LOOPER HOME");
        } else if (b == OMX_BTN_SAVE && ui->btn_hold_ms[b] >= 700u) {
            /* Hold SAVE -> Instant Quick-Save to current slot! */
            ui->btn_hold_fired[b] = true;
            uint8_t s = eng->bank.active_slot % OMX_SLOTS;
            omx_engine_save_to_slot(eng, s);
            ui->flash_save_req = true; ui->save_led_ms = 650u;
            char sb[4], m[26]; fmt_slot(sb, s);
            snprintf(m, sizeof(m), "QUICK-SAVED SLOT %s!", sb);
            omx_ui_toast(ui, m);
        } else if (b == OMX_BTN_EDIT && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            uint8_t nm = eng->bank.speaker_mode ? 0u : 1u;
            (void)omx_engine_post_speaker(eng, nm);
            omx_ui_toast(ui, nm ? "OUT: LINE / PHONES" : "OUT: FM1 SPEAKER");
        }
    }

    if (eng->step != ui->last_step || eng->playing != ui->last_playing) {
        if (eng->playing && (eng->step % 16u) == 0u && eng->step != ui->last_step) ui->beat1_flash_ms = 80u;
        ui->last_step = eng->step; ui->last_playing = eng->playing;
        ui->needs_redraw = true;
    }
    if (ui->screen == OMX_SCR_VISUAL || (eng->playing && (ui->screen == OMX_SCR_LOOPER || ui->screen == OMX_SCR_SEQ))) {
        ui->needs_redraw = true;
    }
}

void omx_ui_on_button(omx_ui_t *ui, omx_engine_t *eng, uint16_t btn_id, bool pressed)
{
    if (!ui || !eng || btn_id >= OMX_BTN_COUNT) return;
    if (ui->screen == OMX_SCR_SPLASH && pressed) { ui->screen = OMX_SCR_LOOPER; ui->needs_redraw = true; }

    if (pressed) {
        ui->btn_down[btn_id] = true; ui->btn_hold_ms[btn_id] = 0u; ui->btn_hold_fired[btn_id] = false;

        if (ui->screen == OMX_SCR_SLOTS) {
            if (btn_id == OMX_BTN_OCT_PLUS) {
                uint8_t s = ui->slot_cursor % OMX_SLOTS;
                char sb[4], msg[28]; fmt_slot(sb, s);
                if (ui->slot_mode_load) {
                    if (eng->bank.slots[s].used) {
                        (void)omx_engine_post_load_slot(eng, s);
                        snprintf(msg, sizeof(msg), "LOADED SONG %s!", sb);
                        omx_ui_toast(ui, msg); ui->screen = OMX_SCR_LOOPER;
                    } else omx_ui_toast(ui, "SLOT IS EMPTY");
                } else {
                    if (eng->bank.slots[s].used && !ui->slot_confirm_overwrite) {
                        ui->slot_confirm_overwrite = true;
                        snprintf(msg, sizeof(msg), "OVERWRITE %s? OCT+ YES", sb);
                        omx_ui_toast(ui, msg);
                    } else {
                        omx_engine_save_to_slot(eng, s);
                        ui->flash_save_req = true; ui->save_led_ms = 650u;
                        snprintf(msg, sizeof(msg), "SAVED SONG %s!", sb);
                        omx_ui_toast(ui, msg); ui->screen = OMX_SCR_LOOPER;
                    }
                }
                ui->needs_redraw = true; return;
            }
            if (btn_id == OMX_BTN_OCT_MINUS) {
                ui->screen = OMX_SCR_LOOPER; omx_ui_toast(ui, "CANCELLED"); ui->needs_redraw = true; return;
            }
        }
        return;
    }

    bool held = ui->btn_hold_fired[btn_id];
    ui->btn_down[btn_id] = false; ui->btn_hold_ms[btn_id] = 0u; ui->btn_hold_fired[btn_id] = false;
    if (held) return;

    uint8_t ti = eng->active_trk % OMX_TRACKS;

    switch (btn_id) {
    /* PLAY = True Transport PLAY / STOP Toggle (Felucca & KidFM standard!) */
    case OMX_BTN_PLAY:
        (void)omx_engine_post_play(eng, !eng->playing);
        if (eng->playing) eng->rec_arm = false;
        omx_ui_toast(ui, eng->playing ? "STOPPED" : "LOOP PLAYING!");
        break;

    /* REC = Arm/Disarm Live Loop Overdub (auto-starts Play so recording is 1-tap!) */
    case OMX_BTN_REC:
        eng->kbd_mode = OMX_KBD_PLAY;
        eng->rec_arm = !eng->rec_arm;
        if (eng->rec_arm && !eng->playing) {
            (void)omx_engine_post_play(eng, true);
        }
        if (eng->rec_arm) {
            char m[30]; snprintf(m, sizeof(m), "REC OVERDUB T%u: PLAY KEYS!", (unsigned)(ti + 1u));
            omx_ui_toast(ui, m);
        } else {
            omx_ui_toast(ui, "REC OFF (LOOP LOCKED)");
        }
        break;

    /* OCT- / OCT+ = Real Keyboard Octave Shift (-2..+2)! */
    case OMX_BTN_OCT_MINUS:
        eng->rec_oct = (int8_t)omx_clampi((int)eng->rec_oct - 1, -2, 2);
        { char m[22]; snprintf(m, sizeof(m), "OCTAVE: %+d", (int)eng->rec_oct); omx_ui_toast(ui, m); }
        break;
    case OMX_BTN_OCT_PLUS:
        eng->rec_oct = (int8_t)omx_clampi((int)eng->rec_oct + 1, -2, 2);
        { char m[22]; snprintf(m, sizeof(m), "OCTAVE: %+d", (int)eng->rec_oct); omx_ui_toast(ui, m); }
        break;

    /* HOME = Toggle 4-Track Looper Home <-> 5-Theme Visual Stage! */
    case OMX_BTN_HOME:
        ui->screen = (ui->screen == OMX_SCR_LOOPER) ? OMX_SCR_VISUAL : OMX_SCR_LOOPER;
        break;

    /* Felucca Printed-Label Pages: FX, SEL (Mute), ENV (Sound), LFO (ROM/WT), ARP, SEQ, GLO, SAVE, EDIT */
    case OMX_BTN_FX:
        ui->screen = (ui->screen == OMX_SCR_FX) ? OMX_SCR_LOOPER : OMX_SCR_FX;
        break;
    case OMX_BTN_SEL:
        eng->live.trk[ti].mute = eng->live.trk[ti].mute ? 0u : 1u;
        {
            char m[26]; snprintf(m, sizeof(m), "T%u %s: %s", (unsigned)(ti + 1u),
                                 omx_engine_name(eng->live.trk[ti].engine),
                                 eng->live.trk[ti].mute ? "MUTED" : "LIVE");
            omx_ui_toast(ui, m);
        }
        break;
    case OMX_BTN_ENV:
        ui->screen = (ui->screen == OMX_SCR_SOUND) ? OMX_SCR_LOOPER : OMX_SCR_SOUND;
        break;
    case OMX_BTN_LFO:
        ui->screen = (ui->screen == OMX_SCR_ROM) ? OMX_SCR_LOOPER : OMX_SCR_ROM;
        break;
    case OMX_BTN_ARP:
        if (ui->screen == OMX_SCR_ARP) {
            /* Toggle Arp ON (UP) <-> OFF cleanly when already on ARP page! */
            eng->play_mode = (eng->play_mode >= OMX_PMODE_ARP_UP) ? OMX_PMODE_LIVE : OMX_PMODE_ARP_UP;
            omx_ui_toast(ui, (eng->play_mode >= OMX_PMODE_ARP_UP) ? "ARP ON: HOLD KEYS!" : "ARP OFF (LIVE KEYS)");
        } else {
            if (eng->play_mode < OMX_PMODE_ARP_UP) eng->play_mode = OMX_PMODE_ARP_UP;
            ui->screen = OMX_SCR_ARP;
            omx_ui_toast(ui, "ARP ON: HOLD KEYS TO PLAY!");
        }
        break;
    case OMX_BTN_SEQ:
        if (ui->screen == OMX_SCR_SEQ) {
            eng->play_mode = OMX_PMODE_LIVE;
            ui->screen = OMX_SCR_LOOPER;
            omx_ui_toast(ui, "LIVE LOOP MODE");
        } else {
            eng->play_mode = OMX_PMODE_STEP;
            ui->screen = OMX_SCR_SEQ;
            omx_ui_toast(ui, "STEP SEQ: PRESS KEYS TO ADD");
        }
        break;
    case OMX_BTN_GLO:
        if (ui->screen == OMX_SCR_GLOBAL) {
            ui->screen = OMX_SCR_LOOPER;
        } else {
            /* 1-Tap GLO = Instant INSPIRE / POLISH on active track (or Fill if empty)! */
            uint8_t len = omx_song_length_steps(&eng->live);
            if (track_has_notes(&eng->live.trk[ti], len)) {
                (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_INSPIRE, ti, 0u, next_seed(ui, eng));
                char m[32]; snprintf(m, sizeof(m), "T%u INSPIRED! (SEQ*:UNDO)", (unsigned)(ti + 1u));
                omx_ui_toast(ui, m);
            } else {
                (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_TRACK, ti, 0u, next_seed(ui, eng));
                char m[32]; snprintf(m, sizeof(m), "T%u FILLED! (SEQ*:UNDO)", (unsigned)(ti + 1u));
                omx_ui_toast(ui, m);
            }
        }
        break;
    case OMX_BTN_SAVE:
        if (ui->screen == OMX_SCR_SLOTS) {
            ui->slot_mode_load = !ui->slot_mode_load;
            ui->slot_confirm_overwrite = false;
            omx_ui_toast(ui, ui->slot_mode_load ? "MODE: LOAD SONG" : "MODE: SAVE SONG");
        } else {
            ui->slot_cursor = eng->bank.active_slot;
            ui->slot_mode_load = false; ui->slot_confirm_overwrite = false;
            open_screen(ui, OMX_SCR_SLOTS);
            omx_ui_toast(ui, "SLOTS A1..B8 OCT+:OK");
        }
        break;
    case OMX_BTN_EDIT:
        if (ui->screen == OMX_SCR_HELP) ui->screen = ui->return_screen;
        else { ui->help_page = 0u; open_screen(ui, OMX_SCR_HELP); }
        break;
    default: break;
    }
    ui->needs_redraw = true;
}

void omx_ui_on_key(omx_ui_t *ui, omx_engine_t *eng, uint16_t key_id, bool pressed)
{
    if (!ui || !eng || key_id >= 27u) return;
    if (ui->screen == OMX_SCR_SPLASH) ui->screen = OMX_SCR_LOOPER;
    if (pressed) eng->key_mask |= (1u << key_id); else eng->key_mask &= ~(1u << key_id);

    if (eng->kbd_mode == OMX_KBD_PLAY) {
        (void)omx_engine_post_live_key(eng, (uint8_t)key_id, pressed);
    } else if (key_id >= 23u) {
        if (pressed) {
            static const uint8_t k_perf_stabs[4] = { 0u, 6u, 9u, 7u };
            uint8_t base = (eng->live.stab_bank > 0u) ? (uint8_t)(eng->live.stab_bank - 1u) : 0u;
            uint8_t sid  = (uint8_t)((k_perf_stabs[key_id - 23u] + base) % OMX_VC_COUNT);
            (void)omx_engine_post_trig_stab(eng, sid, 0);
            char msg[30];
            snprintf(msg, sizeof(msg), "STAB: %s!", omx_rom_chops[sid].name);
            omx_ui_toast(ui, msg);
        }
    } else {
        uint8_t w = 255u, b = 255u;
        for (uint16_t k = 0u; k < 23u; ++k) {
            if (!(eng->key_mask & (1u << k))) continue;
            int8_t wi = omx_key_to_white_idx(k), bi = omx_key_to_black_idx(k);
            if (wi >= 0) w = (uint8_t)wi;
            if (bi >= 0) b = (uint8_t)bi;
        }
        eng->chop_white = w; eng->chop_black = b;
        (void)omx_engine_post_chop_keys(eng, eng->key_mask & 0x007FFFFFu, w, b);
    }
    ui->needs_redraw = true;
}

void omx_ui_on_encoder(omx_ui_t *ui, omx_engine_t *eng, uint16_t enc_id, int16_t delta)
{
    if (!ui || !eng || delta == 0) return;
    if (ui->screen == OMX_SCR_SPLASH) ui->screen = OMX_SCR_LOOPER;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    int dir = (delta > 0) ? 1 : -1;

    /* SELECT KNOB = Direct Track Selector T1 <-> T2 <-> T3 <-> T4! */
    if (enc_id == OMX_ENC_SELECT) {
        if (ui->screen == OMX_SCR_SLOTS) {
            ui->slot_cursor = (uint8_t)((ui->slot_cursor + OMX_SLOTS + dir) % OMX_SLOTS);
            ui->slot_confirm_overwrite = false;
        } else if (ui->screen == OMX_SCR_HELP) {
            ui->help_page = (uint8_t)((ui->help_page + 4 + dir) % 4);
        } else {
            eng->active_trk = (uint8_t)((eng->active_trk + OMX_TRACKS + dir) % OMX_TRACKS);
            char msg[30];
            snprintf(msg, sizeof(msg), "TRK %u: %s (%s)",
                     (unsigned)(eng->active_trk + 1u),
                     omx_preset_name(eng->trk_preset[eng->active_trk]),
                     omx_engine_name(eng->live.trk[eng->active_trk].engine));
            omx_ui_toast(ui, msg);
        }
        ui->needs_redraw = true; return;
    }

    /* PRESETS KNOB = Browse 18 Curated Sound Patches (keeps your recorded loop!) */
    if (enc_id == OMX_ENC_PRESETS) {
        uint8_t np = (uint8_t)((eng->trk_preset[ti] + OMX_PRESET_COUNT + dir) % OMX_PRESET_COUNT);
        (void)omx_engine_post_cmd(eng, OMX_CMD_LOAD_PRESET, ti, np, 0u);
        char msg[30];
        snprintf(msg, sizeof(msg), "T%u SOUND: %s", (unsigned)(ti + 1u), omx_preset_name(np));
        omx_ui_toast(ui, msg);
        ui->needs_redraw = true; return;
    }

    /* ALGORITHM KNOB = Active Track Delay + Reverb Send! */
    if (enc_id == OMX_ENC_ALGORITHM) {
        omx_trk_t *t = &eng->live.trk[ti];
        t->send_dly = (uint8_t)omx_clampi((int)t->send_dly + delta * 3, 0, 100);
        t->send_rev = (uint8_t)omx_clampi((int)t->send_rev + delta * 3, 0, 100);
        char msg[28];
        snprintf(msg, sizeof(msg), "T%u FX SEND D%u%% R%u%%", (unsigned)(ti + 1u), (unsigned)t->send_dly, (unsigned)t->send_rev);
        omx_ui_toast(ui, msg);
        ui->needs_redraw = true; return;
    }

    if (enc_id < 4u) {
        omx_trk_t *t = &eng->live.trk[ti];
        if (ui->screen == OMX_SCR_LOOPER) {
            /* Direct 4-Track Volumes on K1..K4! */
            eng->live.trk[enc_id].vol = (uint8_t)omx_clampi((int)eng->live.trk[enc_id].vol + delta * 2, 0, 100);
        } else if (ui->screen == OMX_SCR_VISUAL) {
            if (enc_id == 0u) {
                eng->live.vis_mode = (uint8_t)((eng->live.vis_mode + OMX_VIS_MODE_COUNT + dir) % OMX_VIS_MODE_COUNT);
                char msg[28]; snprintf(msg, sizeof(msg), "SCENE: %s", omx_vis_mode_name(eng->live.vis_mode));
                omx_ui_toast(ui, msg);
            } else if (enc_id == 1u) t->cutoff = (uint8_t)omx_clampi((int)t->cutoff + delta * 2, 0, 100);
            else if (enc_id == 2u)   t->tone   = (uint8_t)omx_clampi((int)t->tone   + delta * 2, 0, 100);
            else {
                eng->live.stab_bank = (uint8_t)((eng->live.stab_bank + (OMX_VC_COUNT + 1u) + dir) % (OMX_VC_COUNT + 1u));
                uint8_t sid = (eng->live.stab_bank > 0u) ? (uint8_t)(eng->live.stab_bank - 1u) : 6u;
                (void)omx_engine_post_trig_stab(eng, sid, 0);
            }
        } else if (ui->screen == OMX_SCR_SOUND) {
            if (enc_id == 0u)      t->cutoff = (uint8_t)omx_clampi((int)t->cutoff + delta * 2, 0, 100);
            else if (enc_id == 1u) t->reso   = (uint8_t)omx_clampi((int)t->reso   + delta * 2, 0, 100);
            else if (enc_id == 2u) t->tone   = (uint8_t)omx_clampi((int)t->tone   + delta * 2, 0, 100);
            else                   t->decay  = (uint8_t)omx_clampi((int)t->decay  + delta * 2, 0, 100);
        } else if (ui->screen == OMX_SCR_FX) {
            if (enc_id == 0u)      eng->live.p[AP_DELAY]  = (int16_t)omx_clampi((int)eng->live.p[AP_DELAY]  + delta * 2, 0, 100);
            else if (enc_id == 1u) eng->live.p[AP_REVERB] = (int16_t)omx_clampi((int)eng->live.p[AP_REVERB] + delta * 2, 0, 100);
            else if (enc_id == 2u) eng->live.p[AP_DIST]   = (int16_t)omx_clampi((int)eng->live.p[AP_DIST]   + delta * 2, 0, 100);
            else {
                eng->live.tex_mode = (uint8_t)((eng->live.tex_mode + 4 + dir) & 3);
                if (eng->live.tex_mode > 0u && eng->live.tex_lvl < 20u) eng->live.tex_lvl = 26u;
            }
        } else if (ui->screen == OMX_SCR_ROM) {
            uint8_t rm = OMX_ROM_CFG_MODE(t->rom_cfg);
            uint8_t wb = OMX_ROM_CFG_BANK(t->rom_cfg);
            if (enc_id == 0u) { rm = (uint8_t)((rm + 3 + dir) % 3); t->rom_cfg = OMX_ROM_CFG_PACK(rm, wb); }
            else if (enc_id == 1u) { wb = (uint8_t)((wb + 8 + dir) & 7); t->rom_cfg = OMX_ROM_CFG_PACK(rm, wb); }
            else if (enc_id == 2u) {
                eng->live.stab_bank = (uint8_t)((eng->live.stab_bank + (OMX_VC_COUNT + 1u) + dir) % (OMX_VC_COUNT + 1u));
                if (eng->live.stab_bank > 0u) (void)omx_engine_post_trig_stab(eng, (uint8_t)(eng->live.stab_bank - 1u), 0);
            } else {
                t->pan = (int8_t)omx_clampi((int)t->pan + delta * 4, -50, 50);
            }
        } else if (ui->screen == OMX_SCR_ARP) {
            if (enc_id == 0u) {
                uint8_t cur = (eng->play_mode >= OMX_PMODE_ARP_UP) ? (uint8_t)(eng->play_mode - OMX_PMODE_ARP_UP + 1u) : 0u;
                cur = (uint8_t)((cur + 5 + dir) % 5);
                eng->play_mode = (cur == 0u) ? OMX_PMODE_LIVE : (uint8_t)(OMX_PMODE_ARP_UP + cur - 1u);
            } else if (enc_id == 1u) eng->arp_rate = (uint8_t)((eng->arp_rate + 4 + dir) & 3);
            else if (enc_id == 2u)   eng->rec_oct  = (int8_t)omx_clampi((int)eng->rec_oct + dir, -2, 2);
            else                     eng->rec_replace = !eng->rec_replace;
        } else if (ui->screen == OMX_SCR_SEQ) {
            uint8_t len = omx_song_length_steps(&eng->live);
            omx_step_t *st = &t->steps[eng->step_cursor % len];
            if (enc_id == 0u)      eng->step_cursor = (uint8_t)((eng->step_cursor + len + dir) % len);
            else if (enc_id == 1u) st->gate = (uint8_t)omx_clampi((int)st->gate + delta * 5, 20, 120);
            else if (enc_id == 2u) st->r_flags ^= OMX_RF_ACCENT;
            else                   st->r_flags = (dir > 0) ? (uint8_t)(st->r_flags | OMX_BIT_0) : 0u;
        } else if (ui->screen == OMX_SCR_GLOBAL) {
            if (enc_id == 0u) {
                eng->live.p[AP_BPM] = (int16_t)omx_clampi((int)eng->live.p[AP_BPM] + delta, 65, 180);
                omx_engine_sync_hardware(eng);
            } else if (enc_id == 1u) eng->live.p[AP_SWING]  = (int16_t)omx_clampi((int)eng->live.p[AP_SWING] + delta, 50, 75);
            else if (enc_id == 2u)   eng->live.p[AP_LENGTH] = (int16_t)((eng->live.p[AP_LENGTH] + 3 + dir) % 3);
            else                     eng->live.metro_mode   = (uint8_t)((eng->live.metro_mode + 3 + dir) % 3);
        }
        ui->needs_redraw = true;
    }
}

/* ==================== OMNIMATRIX v3.0 240x240 RENDERERS ==================== */

static void draw_header(omx_gfx_t *g, const omx_engine_t *eng, const char *title, uint16_t col, uint32_t anim_ms)
{
    bool rec_blink = eng->rec_arm && (((anim_ms / 240u) & 1u) != 0u);
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, 18u, rec_blink ? AN_RED : AN_PANEL2);
    omx_gfx_fill_rect(g, 0u, 18u, OMX_UI_W, 2u, eng->rec_arm ? AN_RED : col);

    if (eng->rec_arm) {
        char rb[24];
        snprintf(rb, sizeof(rb), "REC T%u:%s", (unsigned)(eng->active_trk + 1u),
                 omx_engine_name(eng->live.trk[eng->active_trk % OMX_TRACKS].engine));
        omx_gfx_draw_text(g, 5u, 5u, rb, AN_WHT, AN_TRANSP, 1u);
    } else {
        omx_gfx_draw_text(g, 5u, 5u, title, col, AN_TRANSP, 1u);
    }

    char r[24];
    snprintf(r, sizeof(r), "%uST %3dBPM",
             (unsigned)omx_song_length_steps(&eng->live), (int)eng->live.p[AP_BPM]);
    omx_gfx_draw_text(g, 136u, 5u, r, AN_WHT, AN_TRANSP, 1u);
}

static void draw_footer(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    if (eng->kbd_mode == OMX_KBD_CHOP && (eng->chop_white < 16u || eng->chop_black < 11u)) {
        uint16_t bg = ((ui->anim_ms / 80u) & 1u) ? AN_ORG : AN_MAG;
        omx_gfx_fill_rect(g, 0u, 214u, OMX_UI_W, 26u, bg);
        char msg[32];
        snprintf(msg, sizeof(msg), "CHOP: %s %s",
                 (eng->chop_white < 16u) ? omx_chop_white_name(eng->chop_white) : "",
                 (eng->chop_black < 11u) ? omx_chop_black_name(eng->chop_black) : "");
        omx_gfx_draw_text(g, 8u, 222u, msg, AN_BG, AN_TRANSP, 2u);
        return;
    }
    if (ui->toast_ms > 0u) {
        omx_gfx_fill_rect(g, 0u, 220u, OMX_UI_W, 20u, AN_YEL);
        omx_gfx_draw_text(g, 6u, 226u, ui->toast, AN_BG, AN_TRANSP, 1u);
        return;
    }
    omx_gfx_fill_rect(g, 0u, 220u, OMX_UI_W, 20u, AN_PANEL);
    omx_gfx_fill_rect(g, 0u, 219u, OMX_UI_W, 1u, AN_GRID);
    char sb[4], line[44]; fmt_slot(sb, eng->bank.active_slot);
    snprintf(line, sizeof(line), "%s %s %s OCT%+d HOME:VIS",
             eng->playing ? "PLAY" : "STOP", sb,
             (eng->kbd_mode == OMX_KBD_CHOP) ? "CHOP" : "KEYS", (int)eng->rec_oct);
    omx_gfx_draw_text(g, 5u, 226u, line, eng->playing ? AN_GLD : AN_CYN, AN_TRANSP, 1u);
}

static void render_splash(omx_ui_t *ui)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    for (int i = 0; i < 6; ++i) {
        omx_gfx_fill_rect(g, (uint16_t)(16 + i * 36), 40u, 28u, 48u, k_eng_col[i]);
        omx_gfx_draw_text(g, (uint16_t)(19 + i * 36), 60u, omx_engine_name((uint8_t)i), AN_BG, AN_TRANSP, 1u);
    }
    omx_gfx_draw_text(g, 28u, 110u, "OMNIMATRIX", AN_GLD, AN_TRANSP, 3u);
    omx_gfx_draw_text(g, 22u, 146u, "4-TRACK LIVE LOOPER GROOVEBOX", AN_CYN, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 22u, 162u, "PLAY KEYS -> REC -> OVERDUB!", AN_EMR, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 40u, 194u, "PROJETO PRIMATA // V3.1", AN_MAG, AN_TRANSP, 1u);
}

/* KidFM x Felucca 4-Track Horizontal Live Looper Home! */
static void render_looper_home(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, (ui->beat1_flash_ms > 0u) ? 0x10A4u : AN_BG);
    draw_header(g, eng, "OMNI LOOPER", AN_GLD, ui->anim_ms);

    uint8_t len = omx_song_length_steps(&eng->live);
    uint8_t bar_off = (len > 16u && eng->step >= 16u) ? 16u : 0u;

    /* 4 Horizontal Loop Lanes (y = 24..186, 38 px each!) */
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        const omx_trk_t *t = &eng->live.trk[k];
        uint16_t y = (uint16_t)(24u + k * 41u);
        uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];
        bool act = (eng->active_trk == k);
        bool has = track_has_notes(t, len);

        omx_gfx_fill_rect(g, 4u, y, 232u, 37u, act ? AN_PANEL2 : AN_PANEL);
        omx_gfx_draw_rect(g, 4u, y, 232u, 37u, (act && eng->rec_arm) ? AN_RED : (act ? AN_WHT : (t->mute ? AN_GRID : col)));
        if (act) omx_gfx_draw_rect(g, 5u, (uint16_t)(y + 1u), 230u, 35u, eng->rec_arm ? AN_RED : AN_WHT);

        /* Left Track Pill (x=7..70): Track#, Preset/Engine, Mute/Rec & Vol+VU */
        omx_gfx_fill_rect(g, 7u, (uint16_t)(y + 3u), 62u, 13u, t->mute ? AN_GRID : col);
        char tb[12];
        snprintf(tb, sizeof(tb), "%u:%s", (unsigned)(k + 1u), omx_engine_name(t->engine));
        omx_gfx_draw_text(g, 10u, (uint16_t)(y + 6u), tb, AN_BG, AN_TRANSP, 1u);

        /* Volume + VU Mini Bars */
        uint16_t vw = (uint16_t)((t->vol * 42u) / 100u);
        omx_gfx_fill_rect(g, 8u, (uint16_t)(y + 19u), 42u, 4u, AN_BG);
        if (vw > 0u) omx_gfx_fill_rect(g, 8u, (uint16_t)(y + 19u), vw, 4u, t->mute ? AN_DIM : col);

        uint16_t vuw = (uint16_t)(eng->voices[k].vu * 42.0f);
        if (vuw > 42u) vuw = 42u;
        omx_gfx_fill_rect(g, 8u, (uint16_t)(y + 26u), 42u, 5u, AN_BG);
        if (vuw > 0u && !t->mute) omx_gfx_fill_rect(g, 8u, (uint16_t)(y + 26u), vuw, 5u, (vuw > 35u) ? AN_RED : AN_GRN);

        const char *st_txt = t->solo ? "SOL" : (t->mute ? "MUT" : ((act && eng->rec_arm) ? "REC" : "ON"));
        uint16_t    st_col = t->solo ? AN_YEL : (t->mute ? AN_RED : ((act && eng->rec_arm) ? AN_RED : AN_WHT));
        omx_gfx_draw_text(g, 52u, (uint16_t)(y + 22u), st_txt, st_col, AN_TRANSP, 1u);

        /* Right 16-Step Loop Lane (x=73..232) */
        if (!has) {
            omx_gfx_draw_text(g, 86u, (uint16_t)(y + 14u), act ? "PLAY KEYS + REC!" : "EMPTY LOOP LANE",
                              act ? AN_WHT : AN_DIM, AN_TRANSP, 1u);
        }
        for (uint8_t s = 0u; s < 16u; ++s) {
            uint8_t si = (uint8_t)(bar_off + s);
            uint16_t sx = (uint16_t)(73u + s * 10u);
            bool on  = (si < len) && ((t->steps[si].r_flags & OMX_RF_ON) != 0u);
            bool cur = eng->playing && (eng->step == si);
            uint16_t bc = cur ? AN_WHT : (on ? (t->mute ? AN_DIM : col) : (((s & 3u) == 0u) ? 0x2126u : AN_BG));
            if (has || cur) {
                omx_gfx_fill_rect(g, sx, (uint16_t)(y + 4u), 8u, 29u, bc);
                if (on && (t->steps[si].r_flags & OMX_RF_ACCENT)) {
                    omx_gfx_fill_rect(g, sx, (uint16_t)(y + 4u), 8u, 4u, AN_WHT);
                }
            } else {
                omx_gfx_fill_rect(g, sx, (uint16_t)(y + 29u), 8u, 3u, ((s & 3u) == 0u) ? AN_GRID : AN_BG);
            }
        }
    }

    /* Active Sound, Played Note & Unmistakable 3-Pill Action Legend (y = 188..218) */
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *at = &eng->live.trk[ti];
    omx_gfx_fill_rect(g, 4u, 188u, 232u, 30u, AN_PANEL);
    omx_gfx_draw_rect(g, 4u, 188u, 232u, 30u, k_eng_col[at->engine % OMX_ENG_COUNT]);

    char info[44];
    const char *note_str = "";
    char nbuf[8];
    if (eng->key_mask != 0u) {
        if (at->engine == OMX_ENG_BEAT) note_str = k_drum_pads[eng->last_live_key % 6u];
        else if (at->engine == OMX_ENG_WOOD) note_str = k_wood_pads[eng->last_live_key % 6u];
        else {
            int base = (at->engine == OMX_ENG_SUB) ? 33 : 48;
            int midi = omx_clampi(base + (int)eng->last_live_key + (int)eng->rec_oct * 12, 24, 90);
            snprintf(nbuf, sizeof(nbuf), "%s%d", k_notes[midi % 12], (midi / 12) - 1);
            note_str = nbuf;
        }
    }
    const char *tag = (eng->key_mask != 0u) ? note_str
                    : ((at->origin == OMX_ORIGIN_INSPIRED) ? "[INS]"
                    : ((at->origin == OMX_ORIGIN_USER) ? "[USR]" : "K1-4:VOL"));
    snprintf(info, sizeof(info), "T%u:%-9s %-8s %s",
             (unsigned)(ti + 1u), omx_preset_name(eng->trk_preset[ti]),
             tag, (eng->play_mode >= OMX_PMODE_ARP_UP) ? "ARP" : "");
    omx_gfx_draw_text(g, 8u, 191u, info, AN_WHT, AN_TRANSP, 1u);

    /* Color-coded Action Pills: REC:LOOP | GLO:INSPIRE | HOME:VIS */
    omx_gfx_fill_rect(g, 8u,   203u, 64u, 12u, eng->rec_arm ? AN_RED : 0x6000u);
    omx_gfx_draw_text(g, 14u,  205u, "REC:LOOP", AN_WHT, AN_TRANSP, 1u);
    omx_gfx_fill_rect(g, 76u,  203u, 88u, 12u, 0x6010u);
    omx_gfx_draw_text(g, 81u,  205u, "GLO:INSPIRE", AN_MAG, AN_TRANSP, 1u);
    omx_gfx_fill_rect(g, 168u, 203u, 64u, 12u, 0x0210u);
    omx_gfx_draw_text(g, 174u, 205u, "HOME:VIS", AN_CYN, AN_TRANSP, 1u);
    draw_footer(ui, eng);
}

static void render_visual_stage(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t scn = omx_vis_active_scene(&ui->vis, eng);
    char hdr[20];
    if (eng->live.vis_mode == 0u) snprintf(hdr, sizeof(hdr), "A:%s", omx_vis_mode_name(scn));
    else                          snprintf(hdr, sizeof(hdr), "%s", omx_vis_mode_name(scn));
    draw_header(g, eng, hdr, AN_MAG, ui->anim_ms);

    omx_vis_render(g, &ui->vis, eng, ui->anim_ms);

    omx_gfx_fill_rect(g, 0u, 204u, OMX_UI_W, 15u, 0x0821u);
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        const omx_trk_t *t = &eng->live.trk[k];
        uint16_t bx = (uint16_t)(2u + k * 59u);
        uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];
        bool act = (eng->active_trk == k);
        omx_gfx_fill_rect(g, bx, 205u, 57u, 13u, AN_PANEL);
        if (!t->mute) {
            uint16_t vw = (uint16_t)(eng->voices[k].vu * 53.0f);
            if (vw > 53u) vw = 53u;
            if (vw > 0u) omx_gfx_fill_rect(g, (uint16_t)(bx + 2u), 215u, vw, 2u, col);
        }
        omx_gfx_draw_rect(g, bx, 205u, 57u, 13u, act ? AN_WHT : (t->mute ? AN_RED : col));
        char lb[10];
        if (t->mute) snprintf(lb, sizeof(lb), "%u:MUTE", (unsigned)(k + 1u));
        else         snprintf(lb, sizeof(lb), "%u:%s",  (unsigned)(k + 1u), omx_engine_name(t->engine));
        omx_gfx_draw_text(g, (uint16_t)(bx + 4u), 208u, lb, t->mute ? AN_RED : AN_WHT, AN_TRANSP, 1u);
    }
    draw_footer(ui, eng);
}

static void render_sound(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *t = &eng->live.trk[ti];
    uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];

    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "SND T%u:%s", (unsigned)(ti + 1u), omx_engine_name(t->engine));
    draw_header(g, eng, hdr, col, ui->anim_ms);

    omx_gfx_fill_rect(g, 6u, 24u, 228u, 20u, AN_PANEL);
    omx_gfx_draw_rect(g, 6u, 24u, 228u, 20u, col);
    char info[42];
    snprintf(info, sizeof(info), "PRS:%-9s | D%u%% R%u%%",
             omx_preset_name(eng->trk_preset[ti]), (unsigned)t->send_dly, (unsigned)t->send_rev);
    omx_gfx_draw_text(g, 10u, 30u, info, AN_WHT, AN_TRANSP, 1u);

    char v0[8], v1[8], v2[8], v3[8];
    snprintf(v0, sizeof(v0), "%u%%", (unsigned)t->cutoff);
    snprintf(v1, sizeof(v1), "%u%%", (unsigned)t->reso);
    snprintf(v2, sizeof(v2), "%u%%", (unsigned)t->tone);
    snprintf(v3, sizeof(v3), "%u%%", (unsigned)t->decay);
    omx_gfx_acid_knob(g,  62,  94, 17, t->cutoff, col, "K1 CUTOFF", v0);
    omx_gfx_acid_knob(g, 178,  94, 17, t->reso,   col, "K2 RESO",   v1);
    omx_gfx_acid_knob(g,  62, 166, 17, t->tone,   col, "K3 TONE",   v2);
    omx_gfx_acid_knob(g, 178, 166, 17, t->decay,  col, "K4 DECAY",  v3);
    draw_footer(ui, eng);
}

static void render_fx_page(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    draw_header(g, eng, "FX & TEXTURE", AN_CYN, ui->anim_ms);
    char v0[8], v1[8], v2[8];
    snprintf(v0, sizeof(v0), "%d%%", (int)eng->live.p[AP_DELAY]);
    snprintf(v1, sizeof(v1), "%d%%", (int)eng->live.p[AP_REVERB]);
    snprintf(v2, sizeof(v2), "%d%%", (int)eng->live.p[AP_DIST]);
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)eng->live.p[AP_DELAY],  AN_CYN, "K1 DELAY",  v0);
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)eng->live.p[AP_REVERB], AN_EMR, "K2 REVERB", v1);
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)eng->live.p[AP_DIST],   AN_ORG, "K3 WARM",   v2);
    omx_gfx_acid_knob(g, 178, 166, 17, (uint8_t)((eng->live.tex_mode * 100u) / 3u), AN_MAG, "K4 TEXTUR",
                      omx_tex_mode_name(eng->live.tex_mode));
    draw_footer(ui, eng);
}

static void render_rom_page(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *t = &eng->live.trk[ti];
    uint8_t rm = OMX_ROM_CFG_MODE(t->rom_cfg);
    uint8_t wb = OMX_ROM_CFG_BANK(t->rom_cfg);

    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "ROM T%u:%s", (unsigned)(ti + 1u), omx_engine_name(t->engine));
    draw_header(g, eng, hdr, AN_EMR, ui->anim_ms);

    const char *st_nm = (eng->live.stab_bank == 0u)
        ? "OFF" : omx_rom_chops[(eng->live.stab_bank - 1u) % OMX_VC_COUNT].name;
    char vp[8]; snprintf(vp, sizeof(vp), "%+d", (int)t->pan);
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)((rm * 100u) / 2u), AN_GLD, "K1 ROM MD", omx_rom_mode_name(rm));
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)((wb * 100u) / 7u), AN_CYN, "K2 WTABLE", omx_wt_bank_name(wb));
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)((eng->live.stab_bank * 100u) / 12u), AN_MAG, "K3 STAB", st_nm);
    omx_gfx_acid_knob(g, 178, 166, 17, (uint8_t)(t->pan + 50), AN_YEL, "K4 PAN", vp);
    draw_footer(ui, eng);
}

static void render_arp_page(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    draw_header(g, eng, "ARPEGGIATOR", AN_YEL, ui->anim_ms);
    uint8_t am = (eng->play_mode >= OMX_PMODE_ARP_UP) ? (uint8_t)(eng->play_mode - OMX_PMODE_ARP_UP + 1u) : 0u;
    char vo[8]; snprintf(vo, sizeof(vo), "%+d", (int)eng->rec_oct);
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)((am * 100u) / 4u), AN_YEL, "K1 MODE", k_arp_mode[am % 5u]);
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)((eng->arp_rate * 100u) / 3u), AN_CYN, "K2 RATE", k_rate[eng->arp_rate & 3u]);
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)((eng->rec_oct + 2) * 25), AN_EMR, "K3 OCT", vo);
    omx_gfx_acid_knob(g, 178, 166, 17, eng->rec_replace ? 100u : 0u, AN_MAG, "K4 REC", eng->rec_replace ? "REPL" : "OVDB");
    draw_footer(ui, eng);
}

static void render_seq_page(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *t = &eng->live.trk[ti];
    uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "SEQ T%u:%s", (unsigned)(ti + 1u), omx_engine_name(t->engine));
    draw_header(g, eng, hdr, col, ui->anim_ms);

    uint8_t len = omx_song_length_steps(&eng->live);
    for (uint8_t s = 0u; s < 16u && s < len; ++s) {
        uint16_t sx = (uint16_t)(8u + (s & 7u) * 28u);
        uint16_t sy = (s < 8u) ? 30u : 74u;
        bool on  = (t->steps[s].r_flags & OMX_RF_ON) != 0u;
        bool sel = (eng->step_cursor == s);
        bool cur = eng->playing && (eng->step == s);
        omx_gfx_fill_rect(g, sx, sy, 24u, 34u, on ? col : AN_PANEL);
        omx_gfx_draw_rect(g, sx, sy, 24u, 34u, sel ? AN_WHT : (cur ? AN_YEL : AN_GRID));
        char sb[6]; snprintf(sb, sizeof(sb), "%02u", (unsigned)(s + 1u));
        omx_gfx_draw_text(g, (uint16_t)(sx + 5u), (uint16_t)(sy + 12u), sb, on ? AN_BG : AN_WHT, AN_TRANSP, 1u);
    }

    omx_gfx_fill_rect(g, 6u, 122u, 228u, 88u, AN_PANEL2);
    omx_gfx_draw_rect(g, 6u, 122u, 228u, 88u, col);
    const omx_step_t *st = &t->steps[eng->step_cursor % len];
    char l1[36], l2[36];
    snprintf(l1, sizeof(l1), "STEP %02u/%02u  GATE:%u  %s",
             (unsigned)(eng->step_cursor + 1u), (unsigned)len, (unsigned)st->gate,
             (st->r_flags & OMX_RF_ACCENT) ? "ACC!" : "NORM");
    snprintf(l2, sizeof(l2), "K1:STEP K2:GATE K3:ACC K4:ON/OFF");
    omx_gfx_draw_text(g, 12u, 134u, l1, AN_WHT, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 12u, 152u, l2, AN_CYN, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 12u, 172u, "PRESS ANY KEY -> WRITE & ADVANCE", AN_YEL, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 12u, 190u, "HOLD SEQ: UNDO   TAP SEQ: EXIT", AN_MAG, AN_TRANSP, 1u);
    draw_footer(ui, eng);
}

static void render_global(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
#ifdef OMX_TARGET_FM1
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "CLK CPU:%u%%", (unsigned)omx_hal_cpu_load_pct());
    draw_header(g, eng, hdr, AN_GLD, ui->anim_ms);
#else
    draw_header(g, eng, "CLOCK & LOOP", AN_GLD, ui->anim_ms);
#endif
    char v0[8], v1[8], v2[8];
    snprintf(v0, sizeof(v0), "%d", (int)eng->live.p[AP_BPM]);
    snprintf(v1, sizeof(v1), "%d%%", (int)eng->live.p[AP_SWING]);
    snprintf(v2, sizeof(v2), "%u ST", (unsigned)omx_song_length_steps(&eng->live));
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)(((eng->live.p[AP_BPM] - 65) * 100) / 115), AN_GLD, "K1 BPM",   v0);
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)(((eng->live.p[AP_SWING] - 50) * 100) / 25), AN_CYN, "K2 SWING", v1);
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)(eng->live.p[AP_LENGTH] * 50), AN_EMR, "K3 LOOP",  v2);
    omx_gfx_acid_knob(g, 178, 166, 17, (uint8_t)(eng->live.metro_mode * 50u), AN_MAG, "K4 CLICK", k_metro[eng->live.metro_mode % 3u]);
    draw_footer(ui, eng);
}

static void render_slots(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    draw_header(g, eng, ui->slot_mode_load ? "LOAD SONG" : "SAVE SONG", AN_GLD, ui->anim_ms);
    for (uint8_t r = 0u; r < 2u; ++r) {
        for (uint8_t c = 0u; c < 8u; ++c) {
            uint8_t s = (uint8_t)(r * 8u + c);
            uint16_t x = (uint16_t)(6u + c * 29u);
            uint16_t y = (uint16_t)(38u + r * 54u);
            bool sel = (ui->slot_cursor == s);
            char lb[4]; fmt_slot(lb, s);
            omx_gfx_acid_cassette(g, x, y, 26u, 42u, lb, eng->bank.slots[s].used != 0u, sel,
                                  eng->bank.active_slot == s, (r == 0u) ? AN_GLD : AN_CYN);
        }
    }
    omx_gfx_draw_text(g, 12u, 174u, "16 FULL 4-TRACK LOOP PROJECTS", AN_WHT, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 12u, 192u, "SEL:PICK  SAVE:MODE  OCT+:OK", AN_GLD, AN_TRANSP, 1u);
    draw_footer(ui, eng);
}

static void render_help(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "LOOPER HELP %u/4", (unsigned)(ui->help_page + 1u));
    draw_header(g, eng, hdr, AN_CYN, ui->anim_ms);
    omx_gfx_acid_help_board(g, ui->anim_ms);
    omx_gfx_fill_rect(g, 6u, 146u, 228u, 70u, AN_PANEL2);
    omx_gfx_draw_rect(g, 6u, 146u, 228u, 70u, AN_CYN);
    if (ui->help_page == 0u) {
        omx_gfx_draw_text(g, 10u, 152u, "PLAY: PLAY/STOP  REC: OVERDUB!", AN_GLD, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "SELECT KNOB: PICK TRACK T1..T4", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "PRESETS KNOB: 18 SOUND PATCHES", AN_YEL, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "OCT-/OCT+: KEYBOARD OCTAVE", AN_EMR, AN_TRANSP, 1u);
    } else if (ui->help_page == 1u) {
        omx_gfx_draw_text(g, 10u, 152u, "HOME: LOOPER <-> 5 VISUALS!", AN_MAG, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "ENV: FILTER  FX: DELAY/REV/TEX", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "LFO: ROM MODE & 128 WAVETABLES", AN_EMR, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "SEL: MUTE TRK (HOLD: SOLO)", AN_YEL, AN_TRANSP, 1u);
    } else if (ui->help_page == 2u) {
        omx_gfx_draw_text(g, 10u, 152u, "ARP: LIVE ARPEGGIATOR REC!", AN_YEL, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "SEQ: STEP SEQ  (HOLD: UNDO!)", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "REC HOLD: CLEAR ACTIVE TRACK", AN_RED, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "GLO: INSPIRE/FILL (*:BPM/LEN)", AN_MAG, AN_TRANSP, 1u);
    } else {
        omx_gfx_draw_text(g, 10u, 152u, "FX HOLD: 27-KEY CHOP + 4 STABS", AN_ORG, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "SAVE: 16 SLOTS (HOLD: Q-SAVE)", AN_GLD, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "EDIT HOLD: FM1 SPK <-> LINE", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "ALG KNOB: TRACK FX SEND", AN_EMR, AN_TRANSP, 1u);
    }
    draw_footer(ui, eng);
}

void omx_ui_render(omx_ui_t *ui, const omx_engine_t *eng)
{
    if (!ui || !eng || !ui->gfx.fb || !ui->needs_redraw) return;
    ui->needs_redraw = false;
    switch (ui->screen) {
    case OMX_SCR_SPLASH: render_splash(ui); break;
    case OMX_SCR_LOOPER: render_looper_home(ui, eng); break;
    case OMX_SCR_VISUAL: render_visual_stage(ui, eng); break;
    case OMX_SCR_SOUND:  render_sound(ui, eng); break;
    case OMX_SCR_FX:     render_fx_page(ui, eng); break;
    case OMX_SCR_ROM:    render_rom_page(ui, eng); break;
    case OMX_SCR_ARP:    render_arp_page(ui, eng); break;
    case OMX_SCR_SEQ:    render_seq_page(ui, eng); break;
    case OMX_SCR_GLOBAL: render_global(ui, eng); break;
    case OMX_SCR_SLOTS:  render_slots(ui, eng); break;
    case OMX_SCR_HELP:   render_help(ui, eng); break;
    default:             render_looper_home(ui, eng); break;
    }
    if (eng->rec_arm) {
        uint16_t rc = ((ui->anim_ms / 180u) & 1u) ? AN_RED : AN_ORG;
        omx_gfx_draw_rect(&ui->gfx, 0u, 0u, OMX_UI_W, OMX_UI_H, rc);
        omx_gfx_draw_rect(&ui->gfx, 1u, 1u, OMX_UI_W - 2u, OMX_UI_H - 2u, rc);
    }
}

uint8_t omx_ui_btn_led(const omx_ui_t *ui, const omx_engine_t *eng, uint16_t btn_id)
{
    if (!ui || !eng) return 0u;
    bool blink = ((ui->anim_ms / 180u) & 1u) != 0u;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    switch (btn_id) {
    case OMX_BTN_PLAY:      return eng->playing ? (((eng->step & 3u) == 0u) ? 3u : 2u) : 1u;
    case OMX_BTN_REC:       return eng->rec_arm ? (blink ? 3u : 1u) : 1u;
    case OMX_BTN_OCT_MINUS: return (eng->rec_oct < 0) ? 2u : 1u;
    case OMX_BTN_OCT_PLUS:  return (eng->rec_oct > 0) ? 2u : 1u;
    case OMX_BTN_HOME:      return (ui->screen == OMX_SCR_LOOPER) ? 3u : 2u;
    case OMX_BTN_FX:        return (eng->kbd_mode == OMX_KBD_CHOP) ? (blink ? 3u : 2u) : ((ui->screen == OMX_SCR_FX) ? 3u : 1u);
    case OMX_BTN_SEL:       return eng->live.trk[ti].mute ? 0u : 2u;
    case OMX_BTN_ENV:       return (ui->screen == OMX_SCR_SOUND) ? 3u : 1u;
    case OMX_BTN_LFO:       return (ui->screen == OMX_SCR_ROM)   ? 3u : 1u;
    case OMX_BTN_ARP:       return (eng->play_mode >= OMX_PMODE_ARP_UP) ? 3u : 1u;
    case OMX_BTN_SEQ:       return (ui->screen == OMX_SCR_SEQ)   ? 3u : 1u;
    case OMX_BTN_GLO:       return (ui->screen == OMX_SCR_GLOBAL)? 3u : 1u;
    case OMX_BTN_SAVE:      return (ui->save_led_ms > 0u) ? 3u : 1u;
    case OMX_BTN_EDIT:      return (ui->screen == OMX_SCR_HELP)  ? 3u : 1u;
    default: return 0u;
    }
}

uint8_t omx_ui_key_led(const omx_ui_t *ui, const omx_engine_t *eng, uint16_t key_id)
{
    if (!ui || !eng || key_id >= 27u) return 0u;
    if (eng->key_mask & (1u << key_id)) return 3u;
    if (eng->kbd_mode == OMX_KBD_CHOP && key_id >= 23u) {
        return (eng->stab_flash > 0.25f) ? 3u : 1u;
    }
    if (eng->playing) {
        uint8_t ti = eng->active_trk % OMX_TRACKS;
        uint8_t lm = eng->voices[ti].last_midi;
        if (lm > 0u && key_id == (uint16_t)(7u + (lm % 12u))) return 3u;
    }
    return 0u;
}
