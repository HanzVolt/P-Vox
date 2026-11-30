/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3f host checks: the SUB sine (one octave below generator I) and the 10 read-only DARK bass presets.
 * Host only; not firmware. Written for P-Vox; no DARK-1 code. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#include "poli_preset.c"
#include "wav_write.h"

#define FS 44100
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
static int32_t buf[2 * 256];
static int32_t *rec_buf; static int rec_n, rec_cap;
static uint32_t keys_held;   /* keybed bits passed to polivoks_panel each block */
/* render n samples (blocks of 256, as the board does), keep channel 0 */
static void run(int n)
{
    while (n > 0) {
        int k = n > 256 ? 256 : n, i;
        memset(buf, 0, sizeof buf);
        polivoks_panel(keys_held, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        polivoks_render(buf, (uint32_t)k);
        for (i = 0; i < k; i++) {
            if (buf[2 * i] != buf[2 * i + 1]) { fprintf(stderr, "L != R\n"); exit(2); }
            if (rec_n < rec_cap) rec_buf[rec_n++] = buf[2 * i];
        }
        n -= k;
    }
}
static void rec_start(int cap) { free(rec_buf); rec_buf = calloc((size_t)cap, sizeof *rec_buf); rec_cap = cap; rec_n = 0; }
/* frequency from rising zero crossings (linear interpolation) over rec_buf[a..b) */
static double freq_of(int a, int b)
{
    double t0 = -1, t1 = -1; int n = 0, i;
    for (i = a + 1; i < b; i++)
        if (rec_buf[i - 1] < 0 && rec_buf[i] >= 0) {
            double t = (i - 1) + (double)(-rec_buf[i - 1]) / (double)(rec_buf[i] - rec_buf[i - 1]);
            if (t0 < 0) t0 = t;
            t1 = t; n++;
        }
    return n < 2 ? 0.0 : (n - 1) * (double)FS / (t1 - t0);
}
static double note_hz(int note) { return (double)NOTE_INC[note] * FS / 4294967296.0; }
static double sub_hz(int note) { uint32_t si = NOTE_INC[note] >> 1; if (si < POLI_SUB_MIN_INC) si = NOTE_INC[note]; return (double)si * FS / 4294967296.0; }
/* sub only: both generators and noise at 0, square amp envelope */
static void sub_only(int level)
{
    poli_nav_init();
    polivoks_set_level(0, 0); polivoks_set_level(1, 0); polivoks_set_level(2, 0);
    polivoks_set_adsr(1, 8000, 0, 28000, 40);
    polivoks_set_sub(level);
}
static int note_on(int n) { polivoks_midi(0x90, (uint8_t)n, 127); return n; }
static void note_off(int n) { polivoks_midi(0x80, (uint8_t)n, 0); }

int main(int argc, char **argv)
{
    char d[400];
    const char *wdir = argc > 1 ? argv[1] : 0;
    int i, ok;
    /* ---- defaults */
    poli_nav_init();
    poli_preset_init(0);
    expect("sub_off_at_boot", polivoks_sub() == 0 && pos[SLOT_SUB] == 0, "SUB 0 = off after init and on the boot slot");
    expect("sub_on_filter_mod_k3", WIN_SLOT[6][2] == SLOT_SUB && WIN_SW[6] == SW_BASS && WIN_SLOT[6][0] == SLOT_MOD_CUT && WIN_SLOT[6][1] == SLOT_VEL,
           "FILTER MOD: K1 FILTER (LFO amount), K2 VELOC., K3 SUB, SEL = BASS switch");
    expect("record_byte_52", NAV_NX == 6 && X_SLOT[3] == SLOT_SUB && poli_nav_patch_max_x(3) == 127, "extras: restart, sync, velocity, SUB (0..127); v1.3h + PITCH ENV amount, decay (bytes 53, 54)");

    /* ---- K3 turns SUB 0..127, linear to POLI_SUB_MAX */
    {
        poli_nav_view_t v;
        poli_nav_init(); poli_nav_section(NAV_SEC_FX); poli_nav_select_turn(1); poli_nav_view(&v);
        ok = v.flat == 6 && v.slot_kind[2] == SLOT_SUB && v.slot_pos[2] == 0;
        poli_nav_tick_ms(1000); poli_nav_knob(2, 1);
        ok = ok && pos[SLOT_SUB] == 1 && polivoks_sub() == POLI_SUB_MAX / 127;
        for (i = 0; i < 200; i++) { poli_nav_tick_ms(2000u + (uint32_t)i * 500u); poli_nav_knob(2, 1); }
        ok = ok && pos[SLOT_SUB] == 127 && polivoks_sub() == POLI_SUB_MAX;
        for (i = 0; i < 200; i++) { poli_nav_tick_ms(200000u + (uint32_t)i * 500u); poli_nav_knob(2, -1); }
        ok = ok && pos[SLOT_SUB] == 0 && polivoks_sub() == 0;
        snprintf(d, sizeof d, "flat %d kind %d; one click = %d, top = %d (POLI_SUB_MAX %d), back to 0", v.flat, v.slot_kind[2], POLI_SUB_MAX / 127, POLI_SUB_MAX, POLI_SUB_MAX);
        expect("k3_sets_sub", ok, d);
        poli_nav_cc(86, 0); ok = !polivoks_bass_support(); poli_nav_cc(86, 127); ok = ok && polivoks_bass_support();
        expect("bass_switch_unchanged", ok, "CC 86 still switches BASS support; SUB has no CC in this build");
    }

    /* ---- level 0 = bit-identical: a long run (notes, legato, glide, bend, LFO vibrato, FM) with SUB never set
            against the same run with SUB turned on and back to 0 before it (phase moved, output must not differ) */
    {
        int32_t *a = 0, *b = 0; int na = 0, diff = 0, pass;
        for (pass = 0; pass < 2; pass++) {
            /* same pre-roll in both passes; pass 1 has SUB 9000 in it (its phase moves), then SUB back to 0 */
            poli_nav_init();
            if (pass) polivoks_set_sub(9000);
            note_on(40); run(5000); note_off(40); run(3000);
            polivoks_set_sub(0);
            poli_nav_patch_set(PV_FACTORY[4].k, PV_FACTORY[4].sw);   /* 05 Acid Polik: glide on */
            polivoks_set_fm_depth(9000); polivoks_set_mod_pitch(800);
            rec_start(FS * 3);
            note_on(45); run(9000); note_on(52); run(6000); polivoks_set_pitch_bend(3000); run(4000); note_off(52);
            polivoks_set_pitch_bend(0); note_on(33); run(12000); note_off(33); run(FS * 3);
            if (!pass) { a = rec_buf; na = rec_n; rec_buf = 0; } else b = rec_buf;
        }
        for (i = 0; i < na; i++) if (a[i] != b[i]) diff++;
        for (i = 0, ok = 0; i < na; i++) if (a[i]) ok = 1;
        snprintf(d, sizeof d, "%d samples (notes, legato, glide, bend, LFO vibrato, FM), %d differ; SUB had sounded before in one run", na, diff);
        expect("sub_0_bit_identical", diff == 0 && na == FS * 3 && ok, d);
        free(a);
        rec_buf = 0;
        /* and SUB 0 with the generators silent is exact silence */
        sub_only(0); rec_start(20000); note_on(57); run(20000);
        for (i = 0, ok = 1; i < rec_n; i++) if (rec_buf[i]) ok = 0;
        expect("sub_0_generators_0_silent", ok, "nothing but the SUB could sound: all 20000 samples 0");
    }

    /* ---- pitch: one octave below generator I */
    {
        static const int notes[] = { 33, 40, 45, 52, 57, 64, 69, 76, 84 };
        double worst = 0; int bad = 0;
        for (i = 0; i < (int)(sizeof notes / sizeof notes[0]); i++) {
            double f, want, e;
            sub_only(POLI_SUB_MAX); rec_start(FS); note_on(notes[i]); run(FS);
            f = freq_of(4000, FS); want = note_hz(notes[i]) / 2.0; e = fabs(f / want - 1.0);
            if (e > worst) worst = e;
            if (e > 0.001) bad++;
        }
        snprintf(d, sizeof d, "9 notes MIDI 33..84: measured / (generator I / 2) worst error %.5f%% (limit 0.1%%)", worst * 100);
        expect("sub_octave_below", bad == 0, d);
    }
    {   /* footage, tune, bend, keybed transpose follow; FM does not move the sub */
        double f1, f2, f3, f4, f5, w;
        sub_only(POLI_SUB_MAX); polivoks_set_footage(0, -1); rec_start(FS); note_on(57); run(FS); f1 = freq_of(4000, FS);
        sub_only(POLI_SUB_MAX); polivoks_set_pitch_bend(8192); rec_start(FS); note_on(57); run(FS); f2 = freq_of(4000, FS);
        sub_only(POLI_SUB_MAX); polivoks_set_kb_oct(-1); rec_start(FS); keys_held = 1u; run(FS); keys_held = 0; f3 = freq_of(4000, FS);
        sub_only(POLI_SUB_MAX); polivoks_set_fm_depth(30000); polivoks_set_level(1, 0); rec_start(FS); note_on(57); run(FS); f4 = freq_of(4000, FS);
        sub_only(POLI_SUB_MAX); polivoks_set_tune(16384); rec_start(FS); note_on(57); run(FS); f5 = freq_of(4000, FS);
        w = note_hz(57) / 2;
        ok = fabs(f1 / (w / 2) - 1) < 0.001 && fabs(f2 / (w * pow(2, 2 / 12.0)) - 1) < 0.002 &&
             fabs(f3 / (note_hz(65 - 12) / 2) - 1) < 0.001 && fabs(f4 / w - 1) < 0.001 &&
             fabs(f5 / (w * (1 + 3932.0 / 65536.0)) - 1) < 0.002;
        snprintf(d, sizeof d, "A3: footage -1 %.2f Hz (want %.2f); bend +2 st %.2f (want %.2f); keybed key 1 at transpose -1 %.2f (want %.2f); "
                 "FM 30000 %.2f (want %.2f, FM is not passed on); tune +half %.2f (want %.2f)",
                 f1, w / 2, f2, w * pow(2, 2 / 12.0), f3, note_hz(53) / 2, f4, w, f5, w * (1 + 3932.0 / 65536.0));
        expect("sub_follows_pitch_controls", ok, d);
    }
    {   /* glide: the sub moves with generator I, no jump */
        double fa, fb, fc; int jumps = 0;
        sub_only(POLI_SUB_MAX); poli_glide = 1; polivoks_set_glide_rate(300);
        rec_start(FS * 2); note_on(45); run(FS / 2); note_on(57); run(FS * 3 / 2);   /* MIDI legato: the gate stays on */
        fa = freq_of(FS / 4, FS / 2); fb = freq_of(FS / 2 + 2000, FS / 2 + 8000); fc = freq_of(FS * 3 / 2, FS * 2);
        for (i = 1; i < rec_n; i++) { int32_t dd = rec_buf[i] - rec_buf[i - 1]; if (abs(dd) > 600) jumps++; }
        ok = fabs(fa / (note_hz(45) / 2) - 1) < 0.002 && fb > fa * 1.02 && fb < fc * 0.98 && fabs(fc / (note_hz(57) / 2) - 1) < 0.002 && !jumps;
        snprintf(d, sizeof d, "A1->A2 legato, glide on: before %.2f Hz, during %.2f, after %.2f (want %.2f -> %.2f); steps > 600: %d",
                 fa, fb, fc, note_hz(45) / 2, note_hz(57) / 2, jumps);
        expect("sub_follows_glide", ok, d);
    }
    {   /* under 20 Hz: generator I's own octave */
        double f;
        sub_only(POLI_SUB_MAX); polivoks_set_footage(0, -2); rec_start(FS * 2); note_on(36); run(FS * 2);
        f = freq_of(FS / 4, FS * 2);
        snprintf(d, sizeof d, "C2 at footage -2: generator I %.2f Hz, SUB %.2f Hz (one octave down would be %.2f, under 20 Hz)", note_hz(12), f, note_hz(12) / 2);
        expect("sub_floor_20hz", fabs(f / note_hz(12) - 1) < 0.002 && fabs(sub_hz(12) - note_hz(12)) < 1e-9, d);
    }

    /* ---- level, DC, clean sine */
    {
        int32_t pk = 0; double sum = 0, s2 = 0, sum1 = 0; int n0 = 10000, n1;
        sub_only(POLI_SUB_MAX); rec_start(FS * 2); note_on(45); run(FS * 2);
        n1 = rec_n;
        for (i = n0; i < n1; i++) { int32_t a = abs(rec_buf[i]); if (a > pk) pk = a; sum += rec_buf[i]; s2 += (double)rec_buf[i] * rec_buf[i]; }
        {   /* DC over whole periods: first to last rising zero crossing */
            int z0 = -1, z1 = -1; double m = 0;
            for (i = n0 + 1; i < n1; i++) if (rec_buf[i - 1] < 0 && rec_buf[i] >= 0) { if (z0 < 0) z0 = i; z1 = i; }
            for (i = z0; i < z1; i++) m += rec_buf[i];
            sum = m / (z1 - z0);
        }
        {   /* fit: residual after removing the fundamental (DFT at the measured frequency) */
            double f = freq_of(n0, n1), c = 0, s = 0, r = 0;
            for (i = n0; i < n1; i++) { c += rec_buf[i] * cos(2 * M_PI * f * i / FS); s += rec_buf[i] * sin(2 * M_PI * f * i / FS); }
            c *= 2.0 / (n1 - n0); s *= 2.0 / (n1 - n0);
            for (i = n0; i < n1; i++) { double e = rec_buf[i] - (c * cos(2 * M_PI * f * i / FS) + s * sin(2 * M_PI * f * i / FS)); r += e * e; }
            sum1 = 10 * log10(r / s2);
        }
        ok = pk <= POLI_SUB_MAX && pk > POLI_SUB_MAX * 7 / 10 && fabs(sum) < 2.0 && sum1 < -40;
        snprintf(d, sizeof d, "SUB 127, sustain: peak %d (amp envelope at 26000/32768 of POLI_SUB_MAX %d), mean over whole cycles %.2f (DC; limit 2 of 30000, integer rounding), "
                 "everything that is not the sine %.1f dB", pk, POLI_SUB_MAX, sum, sum1);
        expect("sub_level_dc_purity", ok, d);
        if (wdir) { char p[300]; snprintf(p, sizeof p, "%s/v13f-sub-only-A1.wav", wdir); poli_wav_write(p, rec_buf, rec_buf, rec_n); }
    }

    /* ---- release and note-on safety: amp envelope ends it, no click */
    {
        int32_t mx = 0, last = 0; int tail_nz = 0, onstep = 0, rel0;
        sub_only(POLI_SUB_MAX); polivoks_set_adsr(1, 8000, 0, 28000, 40);
        rec_start(FS * 3); note_on(33); run(FS); note_off(33); rel0 = rec_n; run(FS); note_on(40); run(FS / 2); note_off(40); run(FS / 2);
        for (i = 1; i < rec_n; i++) { int32_t dd = abs(rec_buf[i] - rec_buf[i - 1]); if (dd > mx) mx = dd; }
        for (i = rel0 + FS * 3 / 4; i < rel0 + FS; i++) if (rec_buf[i]) tail_nz++;
        for (i = rel0 + FS; i < rel0 + FS + 400; i++) { int32_t dd = abs(rec_buf[i] - rec_buf[i - 1]); if (dd > onstep) onstep = dd; }
        last = rec_buf[rec_n - 1];
        /* largest slope of a full sine at 41 Hz (E1 / 2) is 2 pi f A / fs; the envelope adds its own step */
        ok = !tail_nz && last == 0 && mx < 400;
        snprintf(d, sizeof d, "largest sample step %d (sine alone at E1/2 %.0f); release reaches exact 0 (non-zero in 0.75..1 s after key-off: %d); "
                 "note-on step %d; last sample %d", mx, 2 * M_PI * note_hz(40) / 2 * POLI_SUB_MAX / FS, tail_nz, onstep, last);
        expect("sub_release_no_click", ok, d);
        /* panic and program change silence it at once (amp envelope to 0), as for the generators */
        sub_only(POLI_SUB_MAX); note_on(45); run(5000); polivoks_midi(0xB0, 120, 0); rec_start(1000); run(1000);
        for (i = 0, ok = 1; i < rec_n; i++) if (rec_buf[i]) ok = 0;
        expect("sub_panic_silent", ok, "CC 120 while SUB sounds: next block all 0");
    }

    /* ---- bass support + SUB: headroom on the presets that have both */
    {
        int clamps = 0, worst_slot = 0, j, nt; int32_t pk = 0;
        static const int notes[] = { 29, 36, 41, 48, 53, 60, 65, 72 };
        for (j = 0; j < PV_NTOTAL; j++) {
            for (nt = 0; nt < 8; nt++) {
                int32_t p = 0;
                poli_nav_init(); poli_preset_init(0); pv_load(j, 0);
                poli_nav_patch_set_x(&pv_rec_at(j)->b[49]);
                pos[SLOT_SUB] = 127; apply_kind(SLOT_SUB, 0);          /* worst case: SUB at the top on every preset */
                rec_start(FS); note_on(notes[nt]); run(FS * 3 / 5); note_off(notes[nt]); run(FS * 2 / 5);
                for (i = 0; i < rec_n; i++) { int32_t a = abs(rec_buf[i]); if (a > p) p = a; if (a >= 30000) clamps++; }
                if (p > pk) { pk = p; worst_slot = j; }
            }
        }
        snprintf(d, sizeof d, "all 73 presets with SUB forced to 127 (bass support as stored), MIDI 29..72: clamped samples %d, "
                 "largest peak %d of 30000 (%.1f dB headroom) at slot %d", clamps, pk, 20 * log10(30000.0 / pk), worst_slot + 1);
        expect("sub_127_no_clamp_all_presets", clamps == 0, d);
    }

    /* ---- DARK presets */
    {
        int bad_patch = 0, bad_dirty = 0, wob = 0, bass = 0, subok = 0;
        poli_nav_init(); poli_preset_init(0);
        for (i = 0; i < PV_NDARK; i++) {
            uint8_t k[31], sw, x[NAV_NX];
            pv_load(PV_NSLOT + i, 0);
            poli_nav_patch_get(k, &sw); poli_nav_patch_get_x(x);
            if (memcmp(k, PV_DARK[i].k, 31) || sw != PV_DARK[i].sw || memcmp(x, PV_DARK[i].x, NAV_NX)) bad_patch++;
            if (pv_dirty()) bad_dirty++;
            if (pos[SLOT_MOD_CUT] || pos[SLOT_MOD_AMP] || pos[SLOT_MOD_PITCH] || pos[SLOT_MOD_PITCH2] || poli_mod_cut || poli_mod_amp) wob++;
            if (polivoks_bass_support()) bass++;
            if (pos[SLOT_SUB] == PV_DARK[i].x[3] && (polivoks_sub() > 0) == (PV_DARK[i].x[3] > 0)) subok++;   /* v1.3g: SUB as stored (0 allowed) */
            if (!pv_rec_ok(&pv_dark[i])) bad_patch++;
        }
        snprintf(d, sizeof d, "10 DARK loads: patch mismatch %d, shown edited %d, LFO->cutoff/volume/pitch not 0 on %d, bass support on %d/10, SUB as stored %d/10",
                 bad_patch, bad_dirty, wob, bass, subok);
        expect("dark_presets_load", !bad_patch && !bad_dirty && !wob && bass == 10 && subok == 10, d);
    }
    {   /* the bar reaches 64..73 and wraps 73 -> 1; SEL loads */
        poli_preset_view_t v;
        poli_nav_init(); poli_preset_init(0);
        poli_preset_turn(PV_NSLOT, 0); poli_preset_view(&v); ok = v.target == PV_NSLOT && v.mode == PV_MODE_BAR;
        ok = ok && !memcmp(v.target_name, PV_DARK[0].name, PV_NAME);
        poli_preset_sel(); poli_preset_view(&v); ok = ok && v.cur == PV_NSLOT && polivoks_sub() > 0;
        poli_preset_turn(PV_NDARK - 1, 0); poli_preset_turn(1, 0); poli_preset_view(&v); ok = ok && v.target == 0;
        poli_preset_turn(-1, 0); poli_preset_view(&v); ok = ok && v.target == PV_NTOTAL - 1;
        poli_preset_cancel();
        expect("bar_reaches_dark", ok, "PRESETS: 63 -> 64 (first DARK, its name shown), SEL loads it; 73 -> 1 and 1 -> 73 wrap");
    }
    {   /* SAVE from a DARK slot writes into 1..63 (default 63); DARK stays as it is; the save screen walks 1..63 only */
        poli_preset_view_t v; pv_rec_t keep = pv_dark[2]; uint8_t x[NAV_NX];
        poli_nav_init(); poli_preset_init(0);
        pv_load(PV_NSLOT + 2, 0);
        pos[SLOT_SUB] = 33; apply_kind(SLOT_SUB, 0);
        poli_preset_save_btn(0); poli_preset_view(&v);
        ok = v.mode == PV_MODE_SAVE && v.target == PV_NSLOT - 1 && !memcmp(v.edit_name, PV_DARK[2].name, PV_NAME);
        poli_preset_turn(1, 0); poli_preset_view(&v); ok = ok && v.target == 0;
        poli_preset_turn(-1, 0); poli_preset_view(&v); ok = ok && v.target == PV_NSLOT - 1;
        poli_preset_save_btn(0);                                   /* SAVE action */
        poli_preset_view(&v);
        ok = ok && v.cur == PV_NSLOT - 1 && pv_bank.rec[PV_NSLOT - 1].b[52] == 33 && !memcmp(&pv_bank.rec[PV_NSLOT - 1].b[4], PV_DARK[2].name, PV_NAME);
        ok = ok && !memcmp(&pv_dark[2], &keep, sizeof keep) && pv_rec_ok(&pv_bank.rec[PV_NSLOT - 1]);
        pv_load(0, 0); pv_load(PV_NSLOT - 1, 0); poli_nav_patch_get_x(x);
        ok = ok && x[3] == 33 && polivoks_sub() == 33 * POLI_SUB_MAX / 127 && !pv_dirty();
        expect("save_from_dark_goes_to_bank", ok, "default target 63, name kept, PRESETS wraps 63 <-> 1 on the save screen, byte 52 = 33, reload gives SUB 33, DARK 66 unchanged");
    }
    {   /* old records (byte 52 = 0) load SUB off; an unknown value (> 127) loads 0; editing SUB marks the slot edited */
        pv_rec_t r; uint8_t k[31], sw, x0[NAV_NX] = { 0, 0, 0, 0 }, x9[NAV_NX] = { 0, 0, 0, 200 };
        poli_nav_init(); poli_preset_init(0);
        for (i = 0, ok = 1; i < PV_NSLOT; i++) if (pv_bank.rec[i].b[52] != 0) ok = 0;
        pv_load(PV_NSLOT + 0, 0); ok = ok && polivoks_sub() > 0;
        pv_load(5, 0); ok = ok && polivoks_sub() == 0 && pos[SLOT_SUB] == 0;
        poli_nav_patch_get(k, &sw);
        pv_rec_make_x(&r, PV_FACTORY[5].name, sw, k, x0); ok = ok && r.b[52] == 0 && pv_rec_ok(&r);
        memcpy(&r.b[49], x9, 4);                                     /* a byte this build does not know */
        { uint32_t c = pv_crc32(r.b, 60u); r.b[60] = (uint8_t)c; r.b[61] = (uint8_t)(c >> 8); r.b[62] = (uint8_t)(c >> 16); r.b[63] = (uint8_t)(c >> 24); }
        pv_bank.rec[9] = r; pv_load(9, 0); ok = ok && polivoks_sub() == 0 && pos[SLOT_SUB] == 0;
        pv_load(5, 0); ok = ok && !pv_dirty();
        pos[SLOT_SUB] = 1; apply_kind(SLOT_SUB, 0); ok = ok && pv_dirty();
        expect("old_records_sub_off", ok, "63 factory records byte 52 = 0 -> SUB off; 200 -> off; SUB 1 marks the slot edited");
    }
    {   /* last used: a DARK slot survives a reboot (settings record), factory reset leaves DARK alone */
        poli_nav_init(); poli_preset_init(0);
        ok = pv_rec_at(PV_NTOTAL - 1) == &pv_dark[PV_NDARK - 1] && pv_rec_at(PV_NSLOT - 1) == &pv_bank.rec[PV_NSLOT - 1];
        ok = ok && pv_rec_at(-5) == &pv_bank.rec[0] && pv_rec_at(PV_NTOTAL) == &pv_bank.rec[0];
        expect("rec_at_bounds", ok, "0..62 bank, 63..72 DARK, out of range -> slot 1 (never out of bounds)");
    }

    printf("HOST-SUB %s %d PASS %d FAIL\n", fail ? "FAIL" : "PASS", npass, fail);
    return fail ? 1 : 0;
}
