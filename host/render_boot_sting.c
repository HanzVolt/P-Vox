/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3j host render (not firmware): the boot-splash sting, played through the real DARK
 * preset 65 Rough Reese (PRESETS bar turn + SEL, the same path as on the unit). MIDI note
 * A2 (45): the preset's footage is -1, so it sounds as A1. Cutoff starts closed, opens
 * in 90 ms, settles in 220 ms, note off at 1.75 s, 2.00 s total. Mono duplicated to
 * stereo, 44.1 kHz. Host simulation only; nobody has listened on hardware.
 *   render_boot_sting OUT.wav
 */
#define DINGHY_HOST 1
#define XT_HOLD_DEFAULT 0
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#include "poli_preset.c"
#include "wav_write.h"
#define FS 44100
#define TOTAL (FS * 2)
#define NOTE 45
#define VEL 127
#define SWEEP_UP (FS * 90 / 1000)
#define SWEEP_DOWN (FS * 220 / 1000)
#define NOTE_OFF (FS * 1750 / 1000)
#define CUT_START 18
#define CUT_PEAK 108
#define CUT_HOLD 72

static int lerp(int a, int b, int num, int den)
{
    if (den <= 0 || num >= den) return b;
    return a + (int)(((int32_t)(b - a) * (int32_t)num) / (int32_t)den);
}
static int cut_of(int k)
{
    int p;
    if (k < SWEEP_UP) p = lerp(CUT_START, CUT_PEAK, k, SWEEP_UP);
    else if (k < SWEEP_UP + SWEEP_DOWN) p = lerp(CUT_PEAK, CUT_HOLD, k - SWEEP_UP, SWEEP_DOWN);
    else p = CUT_HOLD;
    return p;
}
int main(int argc, char **argv)
{
    static int32_t L[TOTAL], o[512];
    poli_preset_view_t v;
    int k = 0, i, on = 0, off = 0, clamps = 0;
    int32_t pk = 0;
    double ss = 0;
    if (argc < 2) { fprintf(stderr, "usage: render_boot_sting OUT.wav\n"); return 2; }
    poli_nav_init();
    poli_preset_init(0);
    poli_preset_turn(PV_BOOT_STING_SLOT, 0);
    poli_preset_sel();
    poli_preset_view(&v);
    if (v.cur != PV_BOOT_STING_SLOT) { fprintf(stderr, "load failed, cur=%d\n", v.cur); return 1; }
    polivoks_set_output(32768);   /* same as the firmware sting: full output, preset stores 74 */
    poli_cut = poli_cut_of_knob(CUT_START);
    while (k < TOTAL) {
        int m = TOTAL - k > 256 ? 256 : TOTAL - k;
        memset(o, 0, sizeof o);
        if (!on) { polivoks_midi(0x90, NOTE, VEL); on = 1; }
        if (!off && k >= NOTE_OFF) { polivoks_midi(0x80, NOTE, 0); off = 1; }
        poli_cut = poli_cut_of_knob(cut_of(k));
        polivoks_panel(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        polivoks_render(o, (uint32_t)m);
        for (i = 0; i < m; i++) L[k + i] = o[2 * i];
        k += m;
    }
    for (i = 0; i < TOTAL; i++) {
        int32_t a = L[i] < 0 ? -L[i] : L[i];
        if (a > pk) pk = a;
        if (a >= 30000) clamps++;
        ss += (double)L[i] * L[i];
    }
    poli_wav_write(argv[1], L, L, TOTAL);
    printf("boot-sting Rough Reese slot 65, MIDI 45 (sounding A1), 2.00 s\n");
    printf("peak %d  headroom %.2f dB vs 30000  clamped %d  rms %.1f dB re 30000\n",
           pk, 20 * log10(30000.0 / (pk > 0 ? pk : 1)), clamps, 10 * log10(ss / TOTAL + 1e-9) - 20 * log10(30000.0));
    return clamps ? 1 : 0;
}
