/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3q (SMK-37 Elite): a knob or MIDI CC edit of cutoff, resonance or an amp A/D/S/R value releases the matching
 * fader. Runs the real board layer (board_smk37/poli_smk.h: poli_smk_poll, smk_fader_ms_tick, smk_fader_release)
 * against the real poli_nav.c and polivoks_limited.c; only the pad LEDs and the clock are stubbed.
 *
 * Built two ways (same source):
 *   default     the board hook is on (what v1.3q ships): the knob value must stay, the fader must take over again
 *               only after a real move.
 *   -DNO_HOOK   the hook is not wired (this is v1.3p's behaviour): the test then PROVES the old bug, i.e. an armed
 *               fader writes its own position over the knob value within 1 ms. In this mode the "bug" lines must
 *               hold; it is a before-measurement, not a pass/fail of the fix. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#ifndef NO_HOOK
static void smk_fader_release(int kind);
#define POLI_NAV_USER_EDIT(k) smk_fader_release(k)
#endif
#include "poli_nav.c"
#include "poli_preset.c"
#define BTN_FADER_BANK SMK_BTN_FADER_BANK
#define BTN_KNOB_BANK SMK_BTN_KNOB_BANK
#define BTN_LEFT SMK_BTN_LEFT
#define BTN_RIGHT SMK_BTN_RIGHT
static uint32_t fm1_ms;
static void padled_set(uint32_t i, uint8_t r, uint8_t g, uint8_t b) { (void)i; (void)r; (void)g; (void)b; }
static void padled_flush(void) {}
#include "../firmware/board_smk37/poli_smk.h"

#ifdef NO_HOOK
#define MODE "before(v1.3p behaviour, hook off)"
#else
#define MODE "after(v1.3q, hook on)"
#endif

static int fail;
static const uint16_t FAD2[4] = { 800, 700, 100, 900 };   /* (used only in the hook-on mode) */
#ifdef NO_HOOK
static const uint16_t *fad2_unused(void) { return FAD2; }
#endif
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++;
}

/* one main-loop pass + n real milliseconds (1 kHz tick: fader follower, cutoff glide) */
static void run_ms(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        fm1_ms++;
        polivoks_cut_ms_tick();
        smk_fader_ms_tick();
        if ((i & 3) == 0) poli_smk_poll();
    }
    poli_smk_poll();
}
static void set_faders(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
    fm1_in.fad_med[0] = a; fm1_in.fad_med[1] = b; fm1_in.fad_med[2] = c; fm1_in.fad_med[3] = d;
}
static void press_fader_bank(void)
{
    fm1_in.buttons |= (uint8_t)(1u << BTN_FADER_BANK);
    poli_smk_poll();
    fm1_in.buttons &= (uint8_t)~(1u << BTN_FADER_BANK);
    poli_smk_poll();
}

int main(void)
{
    int k;
    char line[300];
    int32_t tgt[4], want[4], got[4];
    int allok;
    static const uint16_t FAD1[4] = { 200, 300, 400, 500 };
    fail = 0;
    printf("mode: %s\n", MODE);

    poli_nav_init();
    poli_smk_init();
    set_faders(0, 0, 0, 0);
    press_fader_bank();                          /* bank B (amp A/D/S/R), faders at rest, nothing armed */
    expect("bankB", smk_fader_bank == SMK_FADER_BANK_B, "");
    poli_nav_section(NAV_SEC_AMP);

    /* 1. the faders move: all four arm and the engine follows them */
    set_faders(FAD1[0], FAD1[1], FAD1[2], FAD1[3]);
    run_ms(60);
    allok = 1;
    for (k = 0; k < 4; k++) {
        tgt[k] = poli_env_of_fader_adc(k, FAD1[k]);
        got[k] = polivoks_adsr_stage_q(1, k);
        if (!smk_fad_arm[k] || got[k] != tgt[k]) allok = 0;
    }
    snprintf(line, sizeof line, "engine A=%d D=%d S=%d R=%d, fader targets %d %d %d %d", got[0], got[1], got[2], got[3], tgt[0], tgt[1], tgt[2], tgt[3]);
    expect("faders_arm_and_drive_amp_eg", allok, line);

    /* 2. a knob turn on each amp stage (+40 detents each; the screen value moves) */
    for (k = 0; k < 4; k++) poli_nav_knob(k, 40);
    for (k = 0; k < 4; k++) want[k] = poli_env_of_knob(k, poli_nav_pos(SLOT_ATK_A + k));
    allok = 1;
    for (k = 0; k < 4; k++) if (polivoks_adsr_stage_q(1, k) != want[k]) allok = 0;
    snprintf(line, sizeof line, "just after the turn: engine %d %d %d %d, knob values %d %d %d %d", polivoks_adsr_stage_q(1,0), polivoks_adsr_stage_q(1,1), polivoks_adsr_stage_q(1,2), polivoks_adsr_stage_q(1,3), want[0], want[1], want[2], want[3]);
    expect("knob_value_written_at_once", allok, line);
    run_ms(1);
    for (k = 0; k < 4; k++) got[k] = polivoks_adsr_stage_q(1, k);
    snprintf(line, sizeof line, "after 1 ms: engine %d %d %d %d (knob %d %d %d %d, fader %d %d %d %d)", got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3], tgt[0], tgt[1], tgt[2], tgt[3]);
#ifdef NO_HOOK
    {   int moved = 0;
        for (k = 0; k < 4; k++) if (got[k] != want[k]) moved++;
        expect("BUG_knob_value_overwritten_within_1ms", moved >= 3, line); }
#else
    allok = 1; for (k = 0; k < 4; k++) if (got[k] != want[k]) allok = 0;
    expect("knob_value_kept_after_1ms", allok, line);
#endif
    run_ms(60);
    for (k = 0; k < 4; k++) got[k] = polivoks_adsr_stage_q(1, k);
    snprintf(line, sizeof line, "after 61 ms: engine %d %d %d %d", got[0], got[1], got[2], got[3]);
#ifdef NO_HOOK
    allok = 1; for (k = 0; k < 4; k++) if (got[k] != tgt[k]) allok = 0;
    expect("BUG_engine_back_at_fader_values_after_60ms", allok, line);
#else
    allok = 1; for (k = 0; k < 4; k++) if (got[k] != want[k]) allok = 0;
    expect("knob_value_kept_after_60ms", allok, line);
    for (k = 0; k < 4; k++) if (smk_fad_arm[k]) allok = 0;
    expect("faders_released", allok, "smk_fad_arm all 0");

    /* 3. ADC jitter on a released fader does not take it back; the knob value stays */
    set_faders(FAD1[0] + 5, FAD1[1] - 5, FAD1[2] + 6, FAD1[3] - 6);
    run_ms(50);
    allok = 1; for (k = 0; k < 4; k++) if (polivoks_adsr_stage_q(1, k) != want[k] || smk_fad_arm[k]) allok = 0;
    expect("jitter_does_not_rearm", allok, "+-5/6 counts on every fader for 50 ms");

    /* 4. a real move re-takes control, per fader */
    set_faders(FAD2[0], FAD1[1] - 5, FAD1[2] + 6, FAD1[3] - 6);
    run_ms(60);
    snprintf(line, sizeof line, "fader A moved to %d: arm=%d engine A=%d target %d; D/S/R still knob (%d %d %d)", FAD2[0], smk_fad_arm[0], polivoks_adsr_stage_q(1,0), poli_env_of_fader_adc(0, FAD2[0]), polivoks_adsr_stage_q(1,1), polivoks_adsr_stage_q(1,2), polivoks_adsr_stage_q(1,3));
    expect("real_move_retakes_that_fader_only", smk_fad_arm[0] && polivoks_adsr_stage_q(1,0) == poli_env_of_fader_adc(0, FAD2[0])
           && !smk_fad_arm[1] && !smk_fad_arm[2] && !smk_fad_arm[3]
           && polivoks_adsr_stage_q(1,1) == want[1] && polivoks_adsr_stage_q(1,2) == want[2] && polivoks_adsr_stage_q(1,3) == want[3], line);
    set_faders(FAD2[0], FAD2[1], FAD2[2], FAD2[3]);
    run_ms(60);
    allok = 1; for (k = 0; k < 4; k++) if (!smk_fad_arm[k] || polivoks_adsr_stage_q(1, k) != poli_env_of_fader_adc(k, FAD2[k])) allok = 0;
    expect("all_four_retake", allok, "engine = fader targets after a real move of each");

    /* 5. MIDI CC 73/75/79/72 (amp A/D/S/R) also releases; CC from outside, not from the faders */
    poli_nav_cc(73, 90);
    run_ms(50);
    snprintf(line, sizeof line, "CC73=90: arm[0]=%d engine A=%d knob value %d", smk_fad_arm[0], polivoks_adsr_stage_q(1,0), poli_env_of_knob(0, poli_nav_pos(SLOT_ATK_A)));
    expect("midi_cc_releases", !smk_fad_arm[0] && polivoks_adsr_stage_q(1,0) == poli_env_of_knob(0, poli_nav_pos(SLOT_ATK_A)) && smk_fad_arm[1] && smk_fad_arm[2] && smk_fad_arm[3], line);

    /* 6. must NOT release: the faders' own poli_nav_cc_live; a knob on an unrelated slot; a preset load */
    set_faders(FAD1[0], FAD1[1], FAD1[2], FAD1[3]);       /* re-arm A by a real move; others armed already */
    run_ms(60);
    poli_nav_cc_live(79, 50);
    expect("cc_live_does_not_release", smk_fad_arm[0] && smk_fad_arm[1] && smk_fad_arm[2] && smk_fad_arm[3], "CC 79 via poli_nav_cc_live");
    poli_nav_section(NAV_SEC_FX); poli_nav_select_turn(2);                        /* FILTER EG page */
    poli_nav_knob(0, 10);
    poli_nav_knob(1, 10);
    expect("filter_eg_knob_does_not_release_amp_faders", smk_fad_arm[0] && smk_fad_arm[1] && smk_fad_arm[2] && smk_fad_arm[3], "SLOT_ATK_F / DEC_F knobs");
    {
        uint8_t kv[NAV_NKNOB]; uint8_t sw[1];
        int i, nsw = 0;
        (void)sw; (void)nsw;
        for (i = 0; i < NAV_NKNOB; i++) kv[i] = 64;
        poli_nav_patch_set(kv, 0);
    }
    run_ms(60);
    allok = 1; for (k = 0; k < 4; k++) if (!smk_fad_arm[k] || polivoks_adsr_stage_q(1, k) != poli_env_of_fader_adc(k, FAD1[k])) allok = 0;
    expect("preset_load_keeps_current_behaviour", allok, "arms stay; faders overwrite the loaded amp EG as in v1.3p");

    /* 7. bank A: cutoff and resonance knobs, and CC 74 / 71 */
    press_fader_bank();                                  /* back to bank A; arms cleared by the switch */
    expect("bankA", smk_fader_bank == SMK_FADER_BANK_A, "");
    set_faders(300, 400, 500, 600);
    run_ms(60);
    expect("A_faders_arm_cut_res", smk_fad_arm[0] && smk_fad_arm[1] && poli_cut == smk_cut_of_fader_adc(300) && poli_res == poli_res_of_fader_adc(400), "poli_cut / poli_res follow F1 / F2");
    poli_nav_section(NAV_SEC_FX);                        /* FILTER page: K1 cutoff K2 res */
    poli_nav_knob(0, -20);
    poli_nav_knob(1, +30);
    run_ms(2);
    expect("A_cut_glides_to_knob_not_fader", poli_cut < smk_cut_of_fader_adc(300) && poli_cut > poli_cut_of_knob(poli_nav_pos(SLOT_CUT)), "2 ms in, the cutoff is moving down toward the knob value (the fader's value is the start)");
    run_ms(400);                                         /* the v1.3m cutoff glide is 23 ms per e-fold */
    snprintf(line, sizeof line, "cut knob %d -> poli_cut %d (law %d); res knob %d -> poli_res %d (law %d)", poli_nav_pos(SLOT_CUT), poli_cut, poli_cut_of_knob(poli_nav_pos(SLOT_CUT)), poli_nav_pos(SLOT_RES), poli_res, poli_res_of_knob(poli_nav_pos(SLOT_RES)));
    expect("A_cut_res_knob_kept_80ms", poli_cut == poli_cut_of_knob(poli_nav_pos(SLOT_CUT)) && poli_res == poli_res_of_knob(poli_nav_pos(SLOT_RES)) && !smk_fad_arm[0] && !smk_fad_arm[1], line);
    set_faders(300 + 4, 400 - 4, 500, 600);
    run_ms(100);
    expect("A_jitter_does_not_rearm", !smk_fad_arm[0] && !smk_fad_arm[1] && poli_cut == poli_cut_of_knob(poli_nav_pos(SLOT_CUT)), "+-4 counts");
    set_faders(700, 400 - 4, 500, 600);
    run_ms(100);
    expect("A_cut_fader_retakes", smk_fad_arm[0] && poli_cut == smk_cut_of_fader_adc(700) && !smk_fad_arm[1], "F1 moved to 700");
    poli_nav_cc(74, 20);
    run_ms(400);
    expect("A_cc74_releases_cut", !smk_fad_arm[0] && poli_cut == poli_cut_of_knob(poli_nav_pos(SLOT_CUT)), "CC 74 = 20");
    poli_nav_cc(71, 10);
    run_ms(5);
    expect("A_cc71_releases_res", !smk_fad_arm[1] && poli_res == poli_res_of_knob(poli_nav_pos(SLOT_RES)), "CC 71 = 10");
#endif
    printf("%s: %d failing check(s)\n", MODE, fail);
#ifdef NO_HOOK
    return fail;
#else
    return fail != 0;
#endif
}
