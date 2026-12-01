/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3p: envelope REPEAT is shaped by the Attack/Decay/Sustain knobs (same
 * RC times as a one-shot). Host only, 44.1 kHz, engine EG levels.
 *
 * Before (v1.3n / v1.3o, measured): with RPT on and a key held, every A/D/S/R
 * knob at 0, 30, 60, 90 and 127 gave the same cycle: 10.6349 ms (94.030 Hz),
 * EG 0..28000. The knobs were stored but poli_eg ignored them and used fixed
 * steps of 180 up / 90 down. RPT off still followed the knobs.
 *
 * After: raising A or D lengthens the cycle; S raises the valley; R while
 * held does not change the cycle (it is the key-off release). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"

#define FSR 44100.0
#define HOLD 44100
#define SKIP 2000
static int fail;

static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++;
}

static int knob_pos_of(int k)
{
    poli_nav_view_t v;
    poli_nav_view(&v);
    return v.slot_pos[k];
}
static void set_knob(int k, int target)
{
    int d = target - knob_pos_of(k);
    if (d) poli_nav_knob(k, d);
}
static void open_amp(void) { poli_nav_section(NAV_SEC_AMP); }
static void open_filt(void)
{
    poli_nav_section(NAV_SEC_FX);
    poli_nav_select_turn(2);
}
static void set_adsr(int amp, int a, int d, int s, int r)
{
    if (amp) open_amp();
    else open_filt();
    set_knob(0, a);
    set_knob(1, d);
    set_knob(2, s);
    set_knob(3, r);
}

static int32_t eg_of(int amp)
{
    int32_t a2, a3, bass, cut, res, drv, ega, egf;
    uint32_t ph1, ph2;
    polivoks_read(&a2, &a3, &bass, &cut, &res, &drv, &ph1, &ph2, &ega, &egf);
    return amp ? ega : egf;
}

static void silence(void)
{
    int32_t o[2];
    int i;
    polivoks_midi(0x80, 60, 0);
    polivoks_panic();
    for (i = 0; i < 512; i++) {
        o[0] = o[1] = 0;
        polivoks_render(o, 1);
    }
}

/* period_ms = -1 if fewer than 2 peaks. */
static void meas(int amp, int rpt, double *period_ms, int32_t *eg_min, int32_t *eg_max, long *npeaks)
{
    int32_t o[2], prev = 0, e;
    long i, dir = 0, last_peak = -1, nint = 0, ivals[512];
    long np = 0;
    int32_t lo = 1 << 30, hi = -1;

    silence();                      /* panic clears the repeat latches */
    poli_rep_a = (uint8_t)(amp && rpt);
    poli_rep_f = (uint8_t)(!amp && rpt);
    polivoks_midi(0x90, 60, 100);
    *period_ms = -1;
    for (i = 0; i < HOLD; i++) {
        o[0] = o[1] = 0;
        polivoks_render(o, 1);
        e = eg_of(amp);
        if (i < SKIP) { prev = e; continue; }
        if (e < lo) lo = e;
        if (e > hi) hi = e;
        if (e > prev) dir = 1;
        else if (e < prev) {
            if (dir == 1) {
                if (last_peak >= 0 && nint < 512)
                    ivals[nint++] = i - last_peak;
                last_peak = i - 1;
                np++;
            }
            dir = -1;
        }
        prev = e;
    }
    silence();
    *eg_min = (lo == (1 << 30)) ? 0 : lo;
    *eg_max = (hi < 0) ? 0 : hi;
    *npeaks = np;
    if (nint >= 2) {
        long a, b, tmp, mid;
        /* median */
        for (a = 0; a < nint; a++)
            for (b = a + 1; b < nint; b++)
                if (ivals[b] < ivals[a]) { tmp = ivals[a]; ivals[a] = ivals[b]; ivals[b] = tmp; }
        mid = ivals[nint / 2];
        *period_ms = mid * 1000.0 / FSR;
    }
}

static void setup_voice(void)
{
    polivoks_init();
    poli_nav_init();
    polivoks_set_mod_cut(0);
    polivoks_set_mod_amp(0);
}

int main(void)
{
    const int kn[5] = { 0, 30, 60, 90, 127 };
    char line[256];
    int amp, i;
    printf("v1.3p envelope REPEAT knob response (host). Before (v1.3n/o, measured): "
           "RPT on, every A/D/S/R at 0/30/60/90/127 -> 10.6349 ms, EG 0..28000.\n");

    for (amp = 0; amp < 2; amp++) {
        const char *who = amp ? "amp" : "filt";
        double pa[5], pd[5], ps[5], pr[5];
        int32_t amin[5], amax[5], dmin[5], dmax[5], smin[5], smax[5], rmin[5], rmax[5];
        long np;
        setup_voice();

        /* Sweep A with D=0 S=0 so Attack dominates the period (D=60 would hide it). */
        for (i = 0; i < 5; i++) {
            set_adsr(0, kn[i], 0, 0, 60);
            set_adsr(1, kn[i], 0, 0, 60);
            poli_rep_a = (uint8_t)amp;
            poli_rep_f = (uint8_t)!amp;
            meas(amp, 1, &pa[i], &amin[i], &amax[i], &np);
            snprintf(line, sizeof line, "%s RPT on A=%d D=0 S=0: period %.3f ms  EG %d..%d  peaks %ld  (before: 10.635 ms, 0..28000)",
                     who, kn[i], pa[i], amin[i], amax[i], np);
            printf("INFO %s\n", line);
        }
        expect(amp ? "amp_A_lengthens" : "filt_A_lengthens",
               pa[0] > 0 && pa[1] > pa[0] * 1.3 && pa[2] > pa[1] * 1.5,
               "raising Attack 0->30->60 makes a clearly longer cycle");
        expect(amp ? "amp_A_slow_no_cycle" : "filt_A_slow_no_cycle",
               pa[3] < 0 && pa[4] < 0,
               "A=90 and A=127 are slower than one cycle per second (were 10.63 ms)");
        expect(amp ? "amp_A0_not_fixed_10ms" : "filt_A0_not_fixed_10ms",
               pa[0] > 0 && (pa[0] < 8.0 || pa[0] > 13.0),
               "A=0 is no longer the old fixed 10.63 ms triangle");
        expect(amp ? "amp_A_full_span" : "filt_A_full_span",
               amin[0] <= 50 && amax[0] >= 25000 && amin[2] <= 50 && amax[2] >= 25000,
               "A=0 and A=60 with S=0 still swing 0 to the 26000 peak");

        /* Sweep D with A=0 S=0 so Decay dominates the period. */
        for (i = 0; i < 5; i++) {
            set_adsr(0, 0, kn[i], 0, 60);
            set_adsr(1, 0, kn[i], 0, 60);
            poli_rep_a = (uint8_t)amp;
            poli_rep_f = (uint8_t)!amp;
            meas(amp, 1, &pd[i], &dmin[i], &dmax[i], &np);
            snprintf(line, sizeof line, "%s RPT on A=0 D=%d S=0: period %.3f ms  EG %d..%d",
                     who, kn[i], pd[i], dmin[i], dmax[i]);
            printf("INFO %s\n", line);
        }
        expect(amp ? "amp_D_lengthens" : "filt_D_lengthens",
               pd[0] > 0 && pd[1] > pd[0] * 1.3 && (pd[2] < 0 || pd[2] > pd[1] * 1.3),
               "raising Decay 0->30 lengthens the cycle; D=60 is slower still");
        expect(amp ? "amp_D_slow_no_cycle" : "filt_D_slow_no_cycle",
               pd[3] < 0 && pd[4] < 0,
               "D=90 and D=127 are slower than one cycle per second (were 10.63 ms)");

        /* Sweep S with A=0 D=0 so many cycles fit in the hold. */
        for (i = 0; i < 5; i++) {
            set_adsr(0, 0, 0, kn[i], 60);
            set_adsr(1, 0, 0, kn[i], 60);
            poli_rep_a = (uint8_t)amp;
            poli_rep_f = (uint8_t)!amp;
            meas(amp, 1, &ps[i], &smin[i], &smax[i], &np);
            snprintf(line, sizeof line, "%s RPT on A=0 D=0 S=%d: period %.3f ms  EG %d..%d  span %d",
                     who, kn[i], ps[i], smin[i], smax[i], smax[i] - smin[i]);
            printf("INFO %s\n", line);
        }
        expect(amp ? "amp_S0_floor_zero" : "filt_S0_floor_zero",
               smin[0] <= 50 && smax[0] >= 25000, "S=0 valley at 0, peak at 26000");
        expect(amp ? "amp_S_raises_floor" : "filt_S_raises_floor",
               smin[2] > smin[0] + 2000 && smin[3] > smin[2] + 2000 && smax[3] >= 25000,
               "raising Sustain raises the valley and keeps the peak");
        /* S=127: sustain at or above the peak, no cycle (or a tiny one). */
        expect(amp ? "amp_S127_holds_peak" : "filt_S127_holds_peak",
               (smax[4] - smin[4]) < 2000 && smin[4] >= 20000,
               "Sustain at 127 holds near the peak (decay has no effect)");

        /* Sweep R while held: period stays put (A=0 D=0 S=0). */
        for (i = 0; i < 5; i++) {
            set_adsr(0, 0, 0, 0, kn[i]);
            set_adsr(1, 0, 0, 0, kn[i]);
            poli_rep_a = (uint8_t)amp;
            poli_rep_f = (uint8_t)!amp;
            meas(amp, 1, &pr[i], &rmin[i], &rmax[i], &np);
            snprintf(line, sizeof line, "%s RPT on A=0 D=0 S=0 R=%d: period %.3f ms  EG %d..%d",
                     who, kn[i], pr[i], rmin[i], rmax[i]);
            printf("INFO %s\n", line);
        }
        {
            int ok = 1;
            for (i = 0; i < 5; i++) {
                if (pr[i] < 0 || fabs(pr[i] - pr[0]) > 0.2) ok = 0;
                if (rmin[i] > 50 || rmax[i] < 25000) ok = 0;
            }
            expect(amp ? "amp_R_ignored_while_held" : "filt_R_ignored_while_held",
                   ok, "Release does not change the held cycle (it is for key-off)");
        }

        /* RPT off, A still changes a one-shot (no repeating peaks). */
        {
            double p0, p127;
            int32_t lo0, hi0, lo127, hi127;
            long n0, n127;
            set_adsr(0, 0, 60, 0, 60);
            set_adsr(1, 0, 60, 0, 60);
            poli_rep_a = poli_rep_f = 0;
            meas(amp, 0, &p0, &lo0, &hi0, &n0);
            set_adsr(0, 127, 60, 0, 60);
            set_adsr(1, 127, 60, 0, 60);
            meas(amp, 0, &p127, &lo127, &hi127, &n127);
            snprintf(line, sizeof line, "%s RPT off A=0 peaks %ld EG %d..%d; A=127 peaks %ld EG %d..%d",
                     who, n0, lo0, hi0, n127, lo127, hi127);
            expect(amp ? "amp_rpt_off_no_cycle" : "filt_rpt_off_no_cycle",
                   n0 <= 2 && n127 <= 2 && p0 < 0 && p127 < 0, line);
            /* After skip, A=0 has already fallen toward 0; A=127 is still rising slowly from 0. */
            expect(amp ? "amp_rpt_off_A_still_works" : "filt_rpt_off_A_still_works",
                   hi127 < 8000 && lo127 < 2000,
                   "RPT off, A=127 still a slow one-shot attack (not the 94 Hz triangle)");
        }
    }

    printf("%s  %d failed\n", fail ? "FAIL" : "PASS", fail);
    return fail ? 1 : 0;
}
