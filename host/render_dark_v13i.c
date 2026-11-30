/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3i host renders (not firmware; from render_dark_v13h.c): the 10 DARK presets (808 Glide and Screech with PITCH ENV), loaded the way the device does it
 * (PRESETS bar turn + SEL: poli_preset_turn / poli_preset_sel), played with one figure that shows short and
 * long notes: keys E3 (0.20 s), E3 (0.20 s), G3 (0.40 s), F3 (0.40 s), E3 held 1.80 s, then 0.70 s of tail = 4.0 s.
 *   render_dark_v13i wavs DIR : DIR/dark-64-<name>.wav ... dark-73-<name>.wav
 *   render_dark_v13i all  DIR : DIR/dark-all-64-to-73.wav, the ten in a row (4.0 s each + 0.5 s silence), one bar step + SEL each
 *   render_dark_v13i 808ab DIR : DIR/808-before-after-pitchenv.wav = slot 69 with PITCH ENV forced off (as v1.3g), 0.5 s
 *                               silence, then slot 69 as stored (+12 st, decay 49 = 50 ms)
 *   render_dark_v13i screechab DIR : DIR/screech-before-after-pitchenv.wav = slot 71 the same way (+12 st, decay 64 = 102 ms)
 * Host simulation only; nobody has listened on hardware. Mono duplicated to stereo, 44.1 kHz. */
#define DINGHY_HOST 1
#define PV_SMP_BANK 1
#define XT_HOLD_DEFAULT 0
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_c2fx.c"
#include "poli_nav.c"
#include "poli_preset.c"
#include "wav_write.h"
#define FS 44100
#define CLIP (FS * 4)
#define GAP (FS / 2)
typedef struct { uint8_t note; int on, off; } ev_t;
static const ev_t FIG[] = { {52, 0, 8820}, {52, 11025, 19845}, {55, 22050, 39690}, {53, 44100, 61740}, {52, 66150, 145530} };
static void play(int32_t *L)
{
    static int32_t o[512];
    int k = 0, e, i;
    while (k < CLIP) {
        int m = CLIP - k > 256 ? 256 : CLIP - k;
        memset(o, 0, sizeof o);
        for (e = 0; e < 5; e++) {
            if (FIG[e].off >= k && FIG[e].off < k + m) polivoks_midi(0x80, FIG[e].note, 0);
            if (FIG[e].on >= k && FIG[e].on < k + m) polivoks_midi(0x90, FIG[e].note, 110);
        }
        polivoks_panel(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        polivoks_render(o, (uint32_t)m);
        for (i = 0; i < m; i++) L[k + i] = o[2 * i];
        k += m;
    }
}
static void stats(const char *tag, const int32_t *L, int n)
{
    int i, clamps = 0; int32_t pk = 0; double ss = 0;
    for (i = 0; i < n; i++) { int32_t a = L[i] < 0 ? -L[i] : L[i]; if (a > pk) pk = a; if (a >= 30000) clamps++; ss += (double)L[i] * L[i]; }
    printf("%s\tpeak %d\theadroom %.2f dB\tclamped %d\trms %.1f dB re 30000\n", tag, pk, 20 * log10(30000.0 / pk), clamps, 10 * log10(ss / n + 1e-9) - 20 * log10(30000.0));
}
int main(int argc, char **argv)
{
    static int32_t L[(CLIP + GAP) * PV_NDARK];
    char nb[64], path[400], *p;
    poli_preset_view_t v;
    int j;
    if (argc < 3) { fprintf(stderr, "usage: render_dark_v13i wavs|all|808ab|screechab DIR\n"); return 2; }
    if (!strcmp(argv[1], "wavs")) {
        for (j = 0; j < PV_NDARK; j++) {
            poli_nav_init(); poli_preset_init(0);
            poli_preset_turn(PV_NSLOT + j, 0); poli_preset_sel();            /* bar 1 -> 64+j, SEL */
            poli_preset_view(&v);
            if (v.cur != PV_NSLOT + j) { fprintf(stderr, "load failed %d\n", j); return 1; }
            play(L);
            poli_preset_name_utf8(pv_rec_at(PV_NSLOT + j)->b + 4, nb, 1);
            for (p = nb; *p; p++) if (*p == ' ') *p = '_';
            snprintf(path, sizeof path, "%s/dark-%02d-%s.wav", argv[2], PV_NSLOT + j + 1, nb);
            poli_wav_write(path, L, L, CLIP);
            stats(path, L, CLIP);
        }
        return 0;
    }
    if (!strcmp(argv[1], "all")) {
        poli_nav_init(); poli_preset_init(0);
        poli_preset_turn(PV_NSLOT - 1, 0); poli_preset_sel();               /* to slot 63 first */
        for (j = 0; j < PV_NDARK; j++) {
            poli_preset_turn(1, 0); poli_preset_sel();                         /* one step on the bar + SEL, as on the unit */
            poli_preset_view(&v);
            if (v.cur != PV_NSLOT + j) { fprintf(stderr, "load failed %d\n", j); return 1; }
            play(L + (size_t)j * (CLIP + GAP));
            memset(L + (size_t)j * (CLIP + GAP) + CLIP, 0, GAP * sizeof L[0]);
        }
        snprintf(path, sizeof path, "%s/dark-all-64-to-73.wav", argv[2]);
        poli_wav_write(path, L, L, (CLIP + GAP) * PV_NDARK);
        stats(path, L, (CLIP + GAP) * PV_NDARK);
        return 0;
    }
    if (!strcmp(argv[1], "808ab") || !strcmp(argv[1], "screechab")) {
        int sc = !strcmp(argv[1], "screechab"), sl = PV_NSLOT + (sc ? 7 : 5);
        int k;
        for (k = 0; k < 2; k++) {
            poli_nav_init(); poli_preset_init(0);
            poli_preset_turn(sl, 0); poli_preset_sel();            /* slot 69 808 Glide or 71 Screech */
            poli_preset_view(&v);
            if (v.cur != sl) { fprintf(stderr, "load failed\n"); return 1; }
            if (k == 0) { pos[SLOT_PENV_AMT] = 0; apply_kind(SLOT_PENV_AMT, 0); }   /* before: off, = v1.3g */
            play(L + (size_t)k * (CLIP + GAP));
            memset(L + (size_t)k * (CLIP + GAP) + CLIP, 0, GAP * sizeof L[0]);
            stats(sc ? (k ? "Screech after (+12 st, 102 ms)" : "Screech before (PITCH ENV off)") : (k ? "808 after (+12 st, 50 ms)" : "808 before (PITCH ENV off)"), L + (size_t)k * (CLIP + GAP), CLIP);
        }
        snprintf(path, sizeof path, sc ? "%s/screech-before-after-pitchenv.wav" : "%s/808-before-after-pitchenv.wav", argv[2]);
        poli_wav_write(path, L, L, 2 * (CLIP + GAP) - GAP);
        return 0;
    }
    return 2;
}
