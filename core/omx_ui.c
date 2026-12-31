/* OMNIMATRIX v2.1.0 - Streamlined Felucca & Moon-Series Groovebox UI
 * SELECT Knob = Track T1..T4 | HOME Tap = Cycle 5 Pages | HOME Hold = Global MIXER
 * FX/SEL/ENV/LFO = Mutate L1..L4 | SAVE/ARP/SEQ/PLAY = Mute T1..T4 (Hold: Slots/Solo/Undo/Out) */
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
static const char *const k_pmode[OMX_PMODE_COUNT] = { "LIVE","STEP","ARP^","ARPv","ARP<>","ARPRN" };
static const char *const k_rate[4] = { "1/8","1/16","1/16T","1/32" };

static const omx_screen_t k_home_pages[5] = {
    OMX_SCR_MIXER, OMX_SCR_VISUAL, OMX_SCR_TRACK, OMX_SCR_GLOBAL, OMX_SCR_ROM
};
static const char *const k_page_names[5] = {
    "MIXER", "STAGE", "TRACK", "GLOBAL", "ROM/FX"
};

static void fmt_slot(char *dst, uint8_t s)
{
    s %= OMX_SLOTS;
    dst[0] = (char)('A' + (s / 8u));
    dst[1] = (char)('1' + (s % 8u));
    dst[2] = '\0';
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
    ui->return_screen = OMX_SCR_MIXER;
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

static bool any_user_track(const omx_engine_t *eng)
{
    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        if (eng->live.trk[k].origin == OMX_ORIGIN_USER) return true;
    }
    return false;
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
        if (ui->splash_ms >= 1000u) { ui->screen = OMX_SCR_MIXER; ui->needs_redraw = true; }
    }
    if (ui->toast_ms > 0u) {
        ui->toast_ms = (dt_ms >= ui->toast_ms) ? 0u : (uint16_t)(ui->toast_ms - dt_ms);
        if (ui->toast_ms == 0u) ui->needs_redraw = true;
    }
    if (ui->user_overwrite_ms > 0u) {
        ui->user_overwrite_ms = (dt_ms >= ui->user_overwrite_ms) ? 0u : (uint16_t)(ui->user_overwrite_ms - dt_ms);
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

        if (b == OMX_BTN_EDIT && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            eng->kbd_mode = (eng->kbd_mode == OMX_KBD_CHOP) ? OMX_KBD_PLAY : OMX_KBD_CHOP;
            eng->key_mask = 0u;
            (void)omx_engine_post_chop_keys(eng, 0u, 255u, 255u);
            if (eng->kbd_mode == OMX_KBD_PLAY) {
                open_screen(ui, OMX_SCR_KEYB);
                char m[30]; snprintf(m, sizeof(m), "KEYB REC -> T%u %s", (unsigned)(ti + 1u), omx_engine_name(eng->live.trk[ti].engine));
                omx_ui_toast(ui, m);
            } else {
                eng->rec_arm = false;
                ui->screen = OMX_SCR_MIXER;
                omx_ui_toast(ui, "KEYS: CHOP + TOP4 STABS");
            }
        } else if (b == OMX_BTN_REC && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            if (eng->kbd_mode == OMX_KBD_PLAY) {
                (void)omx_engine_post_cmd(eng, OMX_CMD_CLEAR_USER, ti, 0u, 0u);
                omx_ui_toast(ui, "CLEARED TRACK CANVAS");
            } else if (any_user_track(eng) && ui->user_overwrite_ms == 0u) {
                ui->user_overwrite_ms = 2600u;
                omx_ui_toast(ui, "USER LOCK! TAP REC TO WIPE");
            } else {
                ui->user_overwrite_ms = 0u;
                (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_SONG, 1u, 0u, next_seed(ui, eng));
                omx_ui_toast(ui, "NEW 4-TRACK HYBRID SONG!");
            }
        } else if (b == OMX_BTN_GLO && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_SONG, 0u, 0u, next_seed(ui, eng));
            omx_ui_toast(ui, "NEW SONG (KEEP ENGINES)");
        } else if (b == OMX_BTN_HOME && ui->btn_hold_ms[b] >= 650u) {
            /* Moon-Series Standard: Hold HOME -> Global Mixer Home! */
            ui->btn_hold_fired[b] = true;
            ui->screen = OMX_SCR_MIXER;
            omx_ui_toast(ui, "GLOBAL MIXER HOME");
        } else if (b == OMX_BTN_SAVE && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            ui->slot_cursor = eng->bank.active_slot;
            ui->slot_mode_load = false; ui->slot_confirm_overwrite = false;
            open_screen(ui, OMX_SCR_SLOTS);
            omx_ui_toast(ui, "SONG SLOTS A1..B8 OCT+:OK");
        } else if (b == OMX_BTN_ARP && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            eng->live.trk[ti].solo = eng->live.trk[ti].solo ? 0u : 1u;
            char m[26]; snprintf(m, sizeof(m), "T%u SOLO: %s", (unsigned)(ti + 1u), eng->live.trk[ti].solo ? "ON" : "OFF");
            omx_ui_toast(ui, m);
        } else if (b == OMX_BTN_SEQ && ui->btn_hold_ms[b] >= 700u) {
            ui->btn_hold_fired[b] = true;
            (void)omx_engine_post_undo(eng);
            omx_ui_toast(ui, eng->undo_count > 0u ? "UNDO!" : "NOTHING TO UNDO");
        } else if (b == OMX_BTN_PLAY && ui->btn_hold_ms[b] >= 750u) {
            ui->btn_hold_fired[b] = true;
            uint8_t nm = eng->bank.speaker_mode ? 0u : 1u;
            (void)omx_engine_post_speaker(eng, nm);
            omx_ui_toast(ui, nm ? "OUT: LINE / PHONES" : "OUT: FM1 SPEAKER");
        }
    }

    if (eng->step != ui->last_step || eng->playing != ui->last_playing) {
        if (eng->playing && (eng->step % 16u) == 0u && eng->step != ui->last_step) ui->beat1_flash_ms = 90u;
        ui->last_step = eng->step; ui->last_playing = eng->playing;
        ui->needs_redraw = true;
    }
    /* Only animate continuously on live animated screens (saves SPI bandwidth on static pages!) */
    if (ui->screen == OMX_SCR_VISUAL || ui->screen == OMX_SCR_MIXER || ui->screen == OMX_SCR_KEYB) {
        ui->needs_redraw = true;
    }
}

void omx_ui_on_button(omx_ui_t *ui, omx_engine_t *eng, uint16_t btn_id, bool pressed)
{
    if (!ui || !eng || btn_id >= OMX_BTN_COUNT) return;
    if (ui->screen == OMX_SCR_SPLASH && pressed) { ui->screen = OMX_SCR_MIXER; ui->needs_redraw = true; }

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
                        omx_ui_toast(ui, msg); ui->screen = OMX_SCR_MIXER;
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
                        omx_ui_toast(ui, msg); ui->screen = OMX_SCR_MIXER;
                    }
                }
                ui->needs_redraw = true; return;
            }
            if (btn_id == OMX_BTN_OCT_MINUS) {
                ui->screen = OMX_SCR_MIXER; omx_ui_toast(ui, "CANCELLED"); ui->needs_redraw = true; return;
            }
        }

        if (btn_id == OMX_BTN_OCT_PLUS) {
            (void)omx_engine_post_play(eng, true);
            ui->needs_redraw = true;
        } else if (btn_id == OMX_BTN_OCT_MINUS) {
            (void)omx_engine_post_play(eng, false);
            ui->needs_redraw = true;
        }
        return;
    }

    bool held = ui->btn_hold_fired[btn_id];
    ui->btn_down[btn_id] = false; ui->btn_hold_ms[btn_id] = 0u; ui->btn_hold_fired[btn_id] = false;
    if (held) return;

    uint8_t ti = eng->active_trk % OMX_TRACKS;

    switch (btn_id) {
    /* FX/SEL/ENV/LFO: Consistent Progressive Pattern Mutators L1..L4 on Active Track! */
    case OMX_BTN_FX: case OMX_BTN_SEL: case OMX_BTN_ENV: case OMX_BTN_LFO: {
        uint8_t lvl = (uint8_t)(btn_id - OMX_BTN_FX + 1u);
        uint8_t cmd = (eng->live.trk[ti].engine >= OMX_ENG_BEAT) ? OMX_CMD_ALTER_RHYTHM : OMX_CMD_ALTER_MELODY;
        (void)omx_engine_post_cmd(eng, cmd, ti, lvl, next_seed(ui, eng));
        char msg[28];
        snprintf(msg, sizeof(msg), "T%u %s MUTATE L%u", (unsigned)(ti + 1u),
                 omx_engine_name(eng->live.trk[ti].engine), (unsigned)lvl);
        omx_ui_toast(ui, msg);
        break;
    }
    /* SAVE/ARP/SEQ/PLAY Tap: Moon-Series 1-to-1 Track Mutes T1..T4! */
    case OMX_BTN_SAVE:
        if (ui->screen == OMX_SCR_SLOTS) {
            ui->slot_mode_load = !ui->slot_mode_load;
            ui->slot_confirm_overwrite = false;
            omx_ui_toast(ui, ui->slot_mode_load ? "MODE: LOAD SONG" : "MODE: SAVE SONG");
            break;
        }
        /* FALLTHROUGH */
    case OMX_BTN_ARP: case OMX_BTN_SEQ: case OMX_BTN_PLAY: {
        uint8_t k = (uint8_t)(btn_id - OMX_BTN_SAVE);
        eng->live.trk[k].mute = eng->live.trk[k].mute ? 0u : 1u;
        char msg[24]; snprintf(msg, sizeof(msg), "T%u %s: %s", (unsigned)(k + 1u),
                               omx_engine_name(eng->live.trk[k].engine),
                               eng->live.trk[k].mute ? "MUTED" : "LIVE");
        omx_ui_toast(ui, msg);
        break;
    }
    /* HOME Tap: Moon-Series 4-Knob Page Cycler (MIXER -> STAGE -> TRACK -> GLOBAL -> ROM)! */
    case OMX_BTN_HOME: {
        int cur = -1;
        for (int i = 0; i < 5; ++i) {
            if (ui->screen == k_home_pages[i]) { cur = i; break; }
        }
        int nxt = (cur < 0) ? 0 : ((cur + 1) % 5);
        ui->screen = k_home_pages[nxt];
        char msg[26];
        snprintf(msg, sizeof(msg), "PAGE %d/5: %s", nxt + 1, k_page_names[nxt]);
        omx_ui_toast(ui, msg);
        break;
    }
    case OMX_BTN_GLO:
        eng->live.automix = eng->live.automix ? 0u : 1u;
        omx_ui_toast(ui, eng->live.automix ? "AUTOMIX ON (TAP GLO OFF)" : "AUTOMIX OFF (MANUAL)");
        break;
    case OMX_BTN_REC:
        if (eng->kbd_mode == OMX_KBD_PLAY) {
            eng->rec_arm = !eng->rec_arm;
            omx_ui_toast(ui, eng->rec_arm ? "REC ARMED ON TRACK!" : "REC DISARMED");
        } else if (ui->user_overwrite_ms > 0u) {
            ui->user_overwrite_ms = 0u;
            (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_SONG, 1u, 0u, next_seed(ui, eng));
            omx_ui_toast(ui, "NEW 4-TRACK SONG [GEN]");
        } else if (eng->live.trk[ti].origin == OMX_ORIGIN_USER || eng->live.trk[ti].origin == OMX_ORIGIN_INSPIRED) {
            (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_INSPIRE, ti, 0u, next_seed(ui, eng));
            char msg[26]; snprintf(msg, sizeof(msg), "T%u INSPIRE POLISH!", (unsigned)(ti + 1u));
            omx_ui_toast(ui, msg);
        } else {
            (void)omx_engine_post_cmd(eng, OMX_CMD_GEN_TRACK, ti, 0u, next_seed(ui, eng));
            char msg[26]; snprintf(msg, sizeof(msg), "NEW T%u %s PATTERN!", (unsigned)(ti + 1u), omx_engine_name(eng->live.trk[ti].engine));
            omx_ui_toast(ui, msg);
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
    if (ui->screen == OMX_SCR_SPLASH) ui->screen = OMX_SCR_MIXER;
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
    if (ui->screen == OMX_SCR_SPLASH) ui->screen = OMX_SCR_MIXER;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    int dir = (delta > 0) ? 1 : -1;

    /* SELECT KNOB = Direct Active Track Selector T1 <-> T2 <-> T3 <-> T4! */
    if (enc_id == OMX_ENC_SELECT) {
        if (ui->screen == OMX_SCR_SLOTS) {
            ui->slot_cursor = (uint8_t)((ui->slot_cursor + OMX_SLOTS + dir) % OMX_SLOTS);
            ui->slot_confirm_overwrite = false;
        } else if (ui->screen == OMX_SCR_HELP) {
            ui->help_page = (uint8_t)((ui->help_page + 4 + dir) % 4);
        } else {
            eng->active_trk = (uint8_t)((eng->active_trk + OMX_TRACKS + dir) % OMX_TRACKS);
            const omx_trk_t *nt = &eng->live.trk[eng->active_trk];
            char msg[30];
            snprintf(msg, sizeof(msg), "TRK %u: %s [%s]",
                     (unsigned)(eng->active_trk + 1u),
                     omx_engine_name(nt->engine),
                     omx_rom_mode_name(OMX_ROM_CFG_MODE(nt->rom_cfg)));
            omx_ui_toast(ui, msg);
        }
        ui->needs_redraw = true; return;
    }

    if (enc_id == OMX_ENC_PRESETS) {
        uint8_t ne = (uint8_t)((eng->live.trk[ti].engine + OMX_ENG_COUNT + dir) % OMX_ENG_COUNT);
        (void)omx_engine_post_cmd(eng, OMX_CMD_SWAP_ENGINE, ti, ne, next_seed(ui, eng));
        char msg[26]; snprintf(msg, sizeof(msg), "T%u ENGINE -> %s!", (unsigned)(ti + 1u), omx_engine_name(ne));
        omx_ui_toast(ui, msg);
        ui->needs_redraw = true; return;
    }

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
        if (ui->screen == OMX_SCR_VISUAL) {
            if (enc_id == 0u) {
                eng->live.vis_mode = (uint8_t)((eng->live.vis_mode + OMX_VIS_MODE_COUNT + dir) % OMX_VIS_MODE_COUNT);
                char msg[28];
                snprintf(msg, sizeof(msg), "SCENE: %s", omx_vis_mode_name(eng->live.vis_mode));
                omx_ui_toast(ui, msg);
            } else if (enc_id == 1u) {
                t->cutoff = (uint8_t)omx_clampi((int)t->cutoff + delta * 2, 0, 100);
            } else if (enc_id == 2u) {
                t->tone = (uint8_t)omx_clampi((int)t->tone + delta * 2, 0, 100);
            } else {
                eng->live.stab_bank = (uint8_t)((eng->live.stab_bank + (OMX_VC_COUNT + 1u) + dir) % (OMX_VC_COUNT + 1u));
                uint8_t sid = (eng->live.stab_bank > 0u) ? (uint8_t)(eng->live.stab_bank - 1u) : 6u;
                (void)omx_engine_post_trig_stab(eng, sid, 0);
                char msg[30];
                snprintf(msg, sizeof(msg), "STAB: %s", (eng->live.stab_bank == 0u) ? "AUTO STYLE" : omx_rom_chops[sid].name);
                omx_ui_toast(ui, msg);
            }
        } else if (ui->screen == OMX_SCR_MIXER) {
            eng->live.trk[enc_id].vol = (uint8_t)omx_clampi((int)eng->live.trk[enc_id].vol + delta * 2, 0, 100);
        } else if (ui->screen == OMX_SCR_TRACK) {
            if (enc_id == 0u)      t->cutoff = (uint8_t)omx_clampi((int)t->cutoff + delta * 2, 0, 100);
            else if (enc_id == 1u) t->reso   = (uint8_t)omx_clampi((int)t->reso   + delta * 2, 0, 100);
            else if (enc_id == 2u) t->tone   = (uint8_t)omx_clampi((int)t->tone   + delta * 2, 0, 100);
            else                   t->decay  = (uint8_t)omx_clampi((int)t->decay  + delta * 2, 0, 100);
        } else if (ui->screen == OMX_SCR_GLOBAL) {
            if (enc_id == 0u) {
                eng->live.p[AP_BPM] = (int16_t)omx_clampi((int)eng->live.p[AP_BPM] + delta, 65, 180);
                omx_engine_sync_hardware(eng);
            } else if (enc_id == 1u) eng->live.p[AP_SWING]  = (int16_t)omx_clampi((int)eng->live.p[AP_SWING] + delta, 50, 75);
            else if (enc_id == 2u)   eng->live.p[AP_DELAY]  = (int16_t)omx_clampi((int)eng->live.p[AP_DELAY] + delta * 2, 0, 100);
            else                     eng->live.p[AP_REVERB] = (int16_t)omx_clampi((int)eng->live.p[AP_REVERB] + delta * 2, 0, 100);
        } else if (ui->screen == OMX_SCR_ROM) {
            uint8_t rm = OMX_ROM_CFG_MODE(t->rom_cfg);
            uint8_t wb = OMX_ROM_CFG_BANK(t->rom_cfg);
            if (enc_id == 0u) {
                rm = (uint8_t)((rm + 3 + dir) % 3);
                t->rom_cfg = OMX_ROM_CFG_PACK(rm, wb);
            } else if (enc_id == 1u) {
                wb = (uint8_t)((wb + 8 + dir) & 7);
                t->rom_cfg = OMX_ROM_CFG_PACK(rm, wb);
            } else if (enc_id == 2u) {
                eng->live.stab_bank = (uint8_t)((eng->live.stab_bank + (OMX_VC_COUNT + 1u) + dir) % (OMX_VC_COUNT + 1u));
                if (eng->live.stab_bank > 0u) (void)omx_engine_post_trig_stab(eng, (uint8_t)(eng->live.stab_bank - 1u), 0);
            } else {
                eng->live.tex_mode = (uint8_t)((eng->live.tex_mode + 4 + dir) & 3);
                if (eng->live.tex_mode > 0u && eng->live.tex_lvl < 20u) eng->live.tex_lvl = 28u;
            }
        } else if (ui->screen == OMX_SCR_KEYB) {
            if (enc_id == 0u) eng->play_mode = (uint8_t)((eng->play_mode + OMX_PMODE_COUNT + dir) % OMX_PMODE_COUNT);
            else if (enc_id == 1u) {
                if (eng->play_mode == OMX_PMODE_STEP) {
                    uint8_t len = omx_song_length_steps(&eng->live);
                    eng->step_cursor = (uint8_t)((eng->step_cursor + len + dir) % len);
                } else eng->arp_rate = (uint8_t)((eng->arp_rate + 4 + dir) % 4);
            } else if (enc_id == 2u) eng->rec_oct = (int8_t)omx_clampi((int)eng->rec_oct + dir, -2, 2);
            else eng->rec_replace = !eng->rec_replace;
        }
        ui->needs_redraw = true;
    }
}

/* ==================== OMNIMATRIX v2.1 240x240 RGB565 RENDERERS ==================== */

static void draw_header(omx_gfx_t *g, const omx_engine_t *eng, omx_screen_t scr,
                        const char *title, uint16_t col, uint32_t anim_ms)
{
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, 18u, AN_PANEL2);
    omx_gfx_fill_rect(g, 0u, 18u, OMX_UI_W, 2u, col);

    if (eng->live.automix && ((anim_ms / 1100u) & 1u) == 1u) {
        omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, 18u, AN_MAG);
        omx_gfx_draw_text(g, 6u, 5u, "AUTOMIX ON -> TAP GLO TO EXIT", AN_WHT, AN_TRANSP, 1u);
        return;
    }

    omx_gfx_draw_text(g, 5u, 5u, title, col, AN_TRANSP, 1u);

    /* 5-dot page indicator (x=96..134) so user always sees current HOME page! */
    int p_idx = -1;
    for (int i = 0; i < 5; ++i) if (scr == k_home_pages[i]) p_idx = i;
    if (p_idx >= 0) {
        for (int i = 0; i < 5; ++i) {
            uint16_t dx = (uint16_t)(98 + i * 8);
            omx_gfx_fill_rect(g, dx, 7u, 5u, 5u, (i == p_idx) ? col : AN_GRID);
        }
    }

    char r[20];
    snprintf(r, sizeof(r), "%s%s %3d", k_notes[eng->live.root % 12u],
             omx_scale_name(eng->live.scale), (int)eng->live.p[AP_BPM]);
    omx_gfx_draw_text(g, 148u, 5u, r, AN_WHT, AN_TRANSP, 1u);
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
    if (eng->live.automix) {
        snprintf(line, sizeof(line), "AUTOMIX LIVE (TAP GLO=OFF) S%02u", (unsigned)(eng->step + 1u));
        omx_gfx_draw_text(g, 5u, 226u, line, AN_MAG, AN_TRANSP, 1u);
    } else {
        snprintf(line, sizeof(line), "%s %s SEL:T%u HOME:PAGE PRS:ENG",
                 eng->playing ? "PLAY" : "STOP", sb, (unsigned)(eng->active_trk + 1u));
        omx_gfx_draw_text(g, 5u, 226u, line, eng->playing ? AN_GLD : AN_CYN, AN_TRANSP, 1u);
    }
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
    omx_gfx_draw_text(g, 18u, 146u, "HYBRID ROM + 128 WAVETABLES", AN_CYN, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 22u, 162u, "5 DEMOSCENE & VAPORWAVE FX", AN_MAG, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 40u, 194u, "PROJETO PRIMATA // V2.1", AN_EMR, AN_TRANSP, 1u);
}

static void render_visual_stage(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t scn = omx_vis_active_scene(&ui->vis, eng);
    char hdr[20];
    if (eng->live.vis_mode == 0u) snprintf(hdr, sizeof(hdr), "A:%s", omx_vis_mode_name(scn));
    else                          snprintf(hdr, sizeof(hdr), "%s", omx_vis_mode_name(scn));
    draw_header(g, eng, OMX_SCR_VISUAL, hdr, AN_MAG, ui->anim_ms);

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

static void render_mixer(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint16_t bg = (ui->beat1_flash_ms > 0u) ? 0x10A4u : AN_BG;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, bg);
    draw_header(g, eng, OMX_SCR_MIXER, "OMNI MIXER", AN_GLD, ui->anim_ms);

    for (uint8_t k = 0u; k < OMX_TRACKS; ++k) {
        const omx_trk_t *t = &eng->live.trk[k];
        uint16_t x = (uint16_t)(4u + k * 59u);
        uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];
        bool act = (eng->active_trk == k);

        omx_gfx_fill_rect(g, x, 24u, 55u, 148u, act ? AN_PANEL2 : AN_PANEL);
        omx_gfx_draw_rect(g, x, 24u, 55u, 148u, act ? AN_WHT : (t->mute ? AN_GRID : col));
        if (act) omx_gfx_draw_rect(g, (uint16_t)(x + 1u), 25u, 53u, 146u, AN_WHT);

        omx_gfx_fill_rect(g, (uint16_t)(x + 2u), 26u, 51u, 15u, t->mute ? AN_GRID : col);
        char hdr[10]; snprintf(hdr, sizeof(hdr), "T%u:%s", (unsigned)(k + 1u), omx_engine_name(t->engine));
        omx_gfx_draw_text(g, (uint16_t)(x + 5u), 30u, hdr, AN_BG, AN_TRANSP, 1u);

        const char *ot = (t->origin == OMX_ORIGIN_USER) ? "USR" : ((t->origin == OMX_ORIGIN_INSPIRED) ? "INS" : "GEN");
        uint16_t oc = (t->origin == OMX_ORIGIN_USER) ? AN_CYN : ((t->origin == OMX_ORIGIN_INSPIRED) ? AN_MAG : AN_GRN);
        omx_gfx_draw_text(g, (uint16_t)(x + 6u), 45u, ot, oc, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, (uint16_t)(x + 32u), 45u, t->solo ? "SOL" : (t->mute ? "MUT" : "ON"),
                          t->solo ? AN_YEL : (t->mute ? AN_RED : AN_WHT), AN_TRANSP, 1u);

        uint16_t fh = (uint16_t)((t->vol * 78u) / 100u);
        omx_gfx_fill_rect(g, (uint16_t)(x + 10u), 58u, 14u, 78u, AN_BG);
        if (fh > 0u) omx_gfx_fill_rect(g, (uint16_t)(x + 10u), (uint16_t)(136u - fh), 14u, fh, t->mute ? AN_DIM : col);
        omx_gfx_draw_rect(g, (uint16_t)(x + 10u), 58u, 14u, 78u, AN_GRID);

        uint16_t vh = (uint16_t)(eng->voices[k].vu * 78.0f);
        if (vh > 78u) vh = 78u;
        omx_gfx_fill_rect(g, (uint16_t)(x + 30u), 58u, 14u, 78u, AN_BG);
        if (vh > 0u) omx_gfx_fill_rect(g, (uint16_t)(x + 30u), (uint16_t)(136u - vh), 14u, vh, (vh > 64u) ? AN_RED : AN_GRN);
        omx_gfx_draw_rect(g, (uint16_t)(x + 30u), 58u, 14u, 78u, AN_GRID);

        char vb[10]; snprintf(vb, sizeof(vb), "K%u:%3u", (unsigned)(k + 1u), (unsigned)t->vol);
        omx_gfx_draw_text(g, (uint16_t)(x + 5u), 142u, vb, AN_WHT, AN_TRANSP, 1u);

        for (uint8_t s = 0u; s < 8u; ++s) {
            uint8_t si = (uint8_t)((eng->step / 8u) * 8u + s);
            bool on = (t->steps[si % OMX_STEPS].r_flags & OMX_RF_ON) != 0u;
            bool cur = eng->playing && (eng->step == si);
            omx_gfx_fill_rect(g, (uint16_t)(x + 4u + s * 6u), 158u, 4u, 8u, cur ? AN_WHT : (on ? col : AN_GRID));
        }
    }

    omx_gfx_fill_rect(g, 4u, 178u, 232u, 36u, AN_PANEL);
    omx_gfx_draw_rect(g, 4u, 178u, 232u, 36u, AN_GLD);
    uint32_t r0 = eng->fx.scope_w;
    int py = 196;
    for (uint32_t x = 0u; x < 224u; x += 2u) {
        uint32_t idx = (r0 + (x * 128u) / 224u) & 127u;
        int y = 196 - ((int)eng->fx.scope[idx] * 15) / 127;
        if (y < 180) y = 180;
        if (y > 211) y = 211;
        if (x > 0u) omx_gfx_draw_line(g, (int)(8u + x - 2u), py, (int)(8u + x), y, (x & 8u) ? AN_GLD : AN_CYN);
        py = y;
    }
    draw_footer(ui, eng);
}

static void render_track_zoom(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *t = &eng->live.trk[ti];
    uint16_t col = k_eng_col[t->engine % OMX_ENG_COUNT];

    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "T%u:%s", (unsigned)(ti + 1u), omx_engine_name(t->engine));
    draw_header(g, eng, OMX_SCR_TRACK, hdr, col, ui->anim_ms);

    omx_gfx_fill_rect(g, 6u, 24u, 228u, 22u, AN_PANEL);
    omx_gfx_draw_rect(g, 6u, 24u, 228u, 22u, col);
    char info[42];
    snprintf(info, sizeof(info), "%s | WT:%s | D%u/R%u",
             omx_rom_mode_name(OMX_ROM_CFG_MODE(t->rom_cfg)),
             omx_wt_bank_name(OMX_ROM_CFG_BANK(t->rom_cfg)),
             (unsigned)t->send_dly, (unsigned)t->send_rev);
    omx_gfx_draw_text(g, 10u, 31u, info, AN_WHT, AN_TRANSP, 1u);

    char v0[8], v1[8], v2[8], v3[8];
    snprintf(v0, sizeof(v0), "%u%%", (unsigned)t->cutoff);
    snprintf(v1, sizeof(v1), "%u%%", (unsigned)t->reso);
    snprintf(v2, sizeof(v2), "%u%%", (unsigned)t->tone);
    snprintf(v3, sizeof(v3), "%u%%", (unsigned)t->decay);
    omx_gfx_acid_knob(g,  62,  94, 17, t->cutoff, col, "K1 CUT",   v0);
    omx_gfx_acid_knob(g, 178,  94, 17, t->reso,   col, "K2 RES",   v1);
    omx_gfx_acid_knob(g,  62, 166, 17, t->tone,   col, "K3 TONE",  v2);
    omx_gfx_acid_knob(g, 178, 166, 17, t->decay,  col, "K4 DECAY", v3);
    draw_footer(ui, eng);
}

static void render_global(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    draw_header(g, eng, OMX_SCR_GLOBAL, "GLOBAL FX", AN_CYN, ui->anim_ms);
    char v0[8], v1[8], v2[8], v3[8];
    snprintf(v0, sizeof(v0), "%d",   (int)eng->live.p[AP_BPM]);
    snprintf(v1, sizeof(v1), "%d%%", (int)eng->live.p[AP_SWING]);
    snprintf(v2, sizeof(v2), "%d%%", (int)eng->live.p[AP_DELAY]);
    snprintf(v3, sizeof(v3), "%d%%", (int)eng->live.p[AP_REVERB]);
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)(((eng->live.p[AP_BPM] - 65) * 100) / 115), AN_GLD, "K1 BPM",   v0);
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)(((eng->live.p[AP_SWING] - 50) * 100) / 25), AN_CYN, "K2 SWING", v1);
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)eng->live.p[AP_DELAY],  AN_MAG, "K3 DELAY", v2);
    omx_gfx_acid_knob(g, 178, 166, 17, (uint8_t)eng->live.p[AP_REVERB], AN_EMR, "K4 REV",   v3);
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
    draw_header(g, eng, OMX_SCR_ROM, hdr, AN_EMR, ui->anim_ms);

    const char *st_nm = (eng->live.stab_bank == 0u)
        ? "AUTO" : omx_rom_chops[(eng->live.stab_bank - 1u) % OMX_VC_COUNT].name;
    omx_gfx_acid_knob(g,  62,  94, 17, (uint8_t)((rm * 100u) / 2u), AN_GLD, "K1 ROM MD", omx_rom_mode_name(rm));
    omx_gfx_acid_knob(g, 178,  94, 17, (uint8_t)((wb * 100u) / 7u), AN_CYN, "K2 WTABLE", omx_wt_bank_name(wb));
    omx_gfx_acid_knob(g,  62, 166, 17, (uint8_t)((eng->live.stab_bank * 100u) / 12u), AN_MAG, "K3 STAB", st_nm);
    omx_gfx_acid_knob(g, 178, 166, 17, (uint8_t)((eng->live.tex_mode * 100u) / 3u), AN_EMR, "K4 TEXTUR",
                      omx_tex_mode_name(eng->live.tex_mode));
    draw_footer(ui, eng);
}

static void render_keyb(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    uint8_t ti = eng->active_trk % OMX_TRACKS;
    const omx_trk_t *t = &eng->live.trk[ti];
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "REC T%u:%s", (unsigned)(ti + 1u), omx_engine_name(t->engine));
    draw_header(g, eng, OMX_SCR_KEYB, hdr, eng->rec_arm ? AN_RED : AN_CYN, ui->anim_ms);

    char v0[10], v1[10], v2[10], v3[10];
    snprintf(v0, sizeof(v0), "%s", k_pmode[eng->play_mode % OMX_PMODE_COUNT]);
    if (eng->play_mode == OMX_PMODE_STEP) snprintf(v1, sizeof(v1), "S%02u", (unsigned)(eng->step_cursor + 1u));
    else snprintf(v1, sizeof(v1), "%s", k_rate[eng->arp_rate & 3u]);
    snprintf(v2, sizeof(v2), "%+d OCT", (int)eng->rec_oct);
    snprintf(v3, sizeof(v3), "%s", eng->rec_replace ? "REPL" : "OVDB");
    const char *lbls[4] = { "K1 MODE", (eng->play_mode == OMX_PMODE_STEP) ? "K2 STEP" : "K2 RATE", "K3 OCT", "K4 REC" };
    const char *vals[4] = { v0, v1, v2, v3 };
    for (int k = 0; k < 4; ++k) {
        uint16_t bx = (uint16_t)(6u + k * 58u);
        omx_gfx_fill_rect(g, bx, 26u, 54u, 42u, AN_PANEL2);
        omx_gfx_draw_rect(g, bx, 26u, 54u, 42u, (k == 0) ? AN_GLD : AN_CYN);
        omx_gfx_draw_text(g, (uint16_t)(bx + 4u), 32u, lbls[k], AN_DIM, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, (uint16_t)(bx + 4u), 48u, vals[k], AN_WHT, AN_TRANSP, 1u);
    }
    uint8_t len = omx_song_length_steps(&eng->live);
    for (uint8_t s = 0u; s < 16u && s < len; ++s) {
        uint16_t sx = (uint16_t)(8u + s * 14u);
        bool on = (t->steps[s].r_flags & OMX_RF_ON) != 0u;
        bool cur = (eng->play_mode == OMX_PMODE_STEP) ? (eng->step_cursor == s) : (eng->playing && (eng->step % 16u) == s);
        omx_gfx_fill_rect(g, sx, 78u, 11u, 16u, cur ? AN_WHT : (on ? k_eng_col[t->engine % OMX_ENG_COUNT] : AN_GRID));
    }
    for (uint16_t w = 0u; w < 16u; ++w) {
        uint16_t kx = (uint16_t)(8u + w * 14u);
        bool lit = false;
        for (uint16_t k = 0u; k < 27u; ++k)
            if ((eng->key_mask & (1u << k)) && omx_key_to_white_idx(k) == (int8_t)w) lit = true;
        omx_gfx_fill_rect(g, kx, 108u, 12u, 62u, lit ? AN_GLD : AN_WHT);
        omx_gfx_draw_rect(g, kx, 108u, 12u, 62u, AN_BG);
    }
    omx_gfx_draw_text(g, 8u, 180u, "SELECT:TRK  REC:ARM  HOLD:CLR", AN_YEL, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 8u, 194u, "EDIT HOLD:EXIT TO MIXER/CHOP", AN_CYN, AN_TRANSP, 1u);
    draw_footer(ui, eng);
}

static void render_slots(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    draw_header(g, eng, OMX_SCR_SLOTS, ui->slot_mode_load ? "LOAD SONG" : "SAVE SONG", AN_GLD, ui->anim_ms);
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
    omx_gfx_draw_text(g, 12u, 174u, "16 FULL 4-TRACK GROOVEBOX SONGS", AN_WHT, AN_TRANSP, 1u);
    omx_gfx_draw_text(g, 12u, 192u, "SEL:PICK  SAVE:MODE  OCT+:OK", AN_GLD, AN_TRANSP, 1u);
    draw_footer(ui, eng);
}

static void render_help(omx_ui_t *ui, const omx_engine_t *eng)
{
    omx_gfx_t *g = &ui->gfx;
    omx_gfx_fill_rect(g, 0u, 0u, OMX_UI_W, OMX_UI_H, AN_BG);
    char hdr[20]; snprintf(hdr, sizeof(hdr), "OMNI HELP %u/4", (unsigned)(ui->help_page + 1u));
    draw_header(g, eng, OMX_SCR_HELP, hdr, AN_CYN, ui->anim_ms);
    omx_gfx_acid_help_board(g, ui->anim_ms);
    omx_gfx_fill_rect(g, 6u, 146u, 228u, 70u, AN_PANEL2);
    omx_gfx_draw_rect(g, 6u, 146u, 228u, 70u, AN_CYN);
    if (ui->help_page == 0u) {
        omx_gfx_draw_text(g, 10u, 152u, "SELECT KNOB: PICK TRACK T1..T4!", AN_GLD, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "HOME TAP: CYCLE 5 PAGES", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "HOME HOLD: GLOBAL MIXER HOME", AN_YEL, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "PRESETS: SWAP 6 ENGINES LIVE!", AN_MAG, AN_TRANSP, 1u);
    } else if (ui->help_page == 1u) {
        omx_gfx_draw_text(g, 10u, 152u, "SAVE/ARP/SEQ/PLAY: MUTE T1..T4", AN_YEL, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "HOLD: SLOTS / SOLO / UNDO / OUT", AN_ORG, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "FX/SEL/ENV/LFO: MUTATE L1..L4", AN_CYN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "GLO TAP:AUTOMIX  HOLD:NEW SONG", AN_MAG, AN_TRANSP, 1u);
    } else if (ui->help_page == 2u) {
        omx_gfx_draw_text(g, 10u, 152u, "STAGE K1: 5 VISUALS + AUTO-SCN", AN_MAG, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "ROM PAGE: HYBRID/VINTAGE/128 WT", AN_EMR, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "TOP 4 KEYS (24..27): VOCAL STAB", AN_GLD, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "KEYS 1..23: MASTER CHOP FX", AN_CYN, AN_TRANSP, 1u);
    } else {
        omx_gfx_draw_text(g, 10u, 152u, "EDIT HOLD(0.7S): KEYB/REC/ARP!", AN_YEL, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 166u, "REC ON [USER] TRACK = INSPIRE!", AN_MAG, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 180u, "REC HOLD: FULL RANDOM BAND SONG", AN_GRN, AN_TRANSP, 1u);
        omx_gfx_draw_text(g, 10u, 194u, "ALG KNOB: TRACK DELAY+REV SEND", AN_CYN, AN_TRANSP, 1u);
    }
    draw_footer(ui, eng);
}

void omx_ui_render(omx_ui_t *ui, const omx_engine_t *eng)
{
    if (!ui || !eng || !ui->gfx.fb || !ui->needs_redraw) return;
    ui->needs_redraw = false;
    switch (ui->screen) {
    case OMX_SCR_SPLASH: render_splash(ui); break;
    case OMX_SCR_MIXER:  render_mixer(ui, eng); break;
    case OMX_SCR_VISUAL: render_visual_stage(ui, eng); break;
    case OMX_SCR_TRACK:  render_track_zoom(ui, eng); break;
    case OMX_SCR_GLOBAL: render_global(ui, eng); break;
    case OMX_SCR_ROM:    render_rom_page(ui, eng); break;
    case OMX_SCR_KEYB:   render_keyb(ui, eng); break;
    case OMX_SCR_SLOTS:  render_slots(ui, eng); break;
    case OMX_SCR_HELP:   render_help(ui, eng); break;
    default:             render_mixer(ui, eng); break;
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
    switch (btn_id) {
    case OMX_BTN_OCT_PLUS:  return eng->playing ? (((eng->step & 3u) == 0u) ? 3u : 1u) : 0u;
    case OMX_BTN_OCT_MINUS: return eng->playing ? 0u : 2u;
    case OMX_BTN_FX:  return 1u;
    case OMX_BTN_SEL: return 1u;
    case OMX_BTN_ENV: return 1u;
    case OMX_BTN_LFO: return 1u;
    case OMX_BTN_SAVE: return eng->live.trk[0].mute ? 0u : 2u;
    case OMX_BTN_ARP:  return eng->live.trk[1].mute ? 0u : 2u;
    case OMX_BTN_SEQ:  return eng->live.trk[2].mute ? 0u : 2u;
    case OMX_BTN_PLAY: return eng->live.trk[3].mute ? 0u : 2u;
    case OMX_BTN_GLO:  return eng->live.automix ? (blink ? 3u : 1u) : 1u;
    case OMX_BTN_EDIT: return (eng->kbd_mode == OMX_KBD_PLAY) ? (blink ? 3u : 2u) : 1u;
    case OMX_BTN_REC:  return eng->rec_arm ? (blink ? 3u : 1u) : 2u;
    case OMX_BTN_HOME: return (ui->screen == OMX_SCR_MIXER) ? 3u : 2u;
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
