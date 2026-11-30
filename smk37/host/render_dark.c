/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3f host renders (not firmware): the 10 DARK bass presets and a dark sequenced bass demo.
 *   render_dark table            : the render_presets.c method (load, A3 = MIDI 57 held 1.5 s, 2.0 s more), DARK 64-73
 *                                  and, for comparison, the factory bass presets, same method, SUB as stored
 *   render_dark wavs DIR         : DIR/dark-64-<name>.wav ... a low figure, keys E3 E3 G3 D3: the DARK footage is -1,
 *                                  so the saws sound at E2 (82 Hz) and the SUB at E1 (41 Hz)
 *   render_dark demo DIR i [REFDIR]: (REFDIR: also the drums alone, as a level reference)
 *                                  DIR/demo-dark-sequence-*.wav, 140 BPM, 8 bars, written bass line (not an arp)
 * The demo "with drums" runs the real drum path (poli_c2fx.c: dubstep pack, first pattern, 140 BPM) beside the
 * voice the way the board mixes them (voice = dry half, drums = the second core's wet half). Levels are the
 * engine's own, no normalising. Host simulation only; nobody has listened on hardware. */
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

static void load(int slot) { poli_nav_init(); poli_preset_init(0); pv_load(slot, 0); }
static void stats(const int32_t *L, int n, int hold, char *out, size_t m)
{
    int i, clamps = 0; int32_t pk = 0; double ss = 0; long last_nz = -1;
    for (i = 0; i < n; i++) { int32_t a = L[i] < 0 ? -L[i] : L[i]; if (a > pk) pk = a; if (a >= 30000) clamps++; ss += (double)L[i] * L[i]; if (L[i]) last_nz = i; }
    snprintf(out, m, "%d\t%.2f\t%d\t%.1f\t%s\t%.0f", pk, pk ? 20 * log10(30000.0 / pk) : 99.0, clamps,
             10 * log10(ss / n + 1e-9) - 20 * log10(30000.0), last_nz < n - FS / 2 ? "yes" : "NO", last_nz < 0 ? 0.0 : (last_nz - hold) * 1000.0 / FS);
}
/* the render_presets.c method */
static void method_a(int slot, int32_t *L, int n)
{
    int k = 0; static int32_t st[512];
    load(slot);
    polivoks_midi(0x90, 57, 100);
    while (k < n) {
        int m = n - k > 256 ? 256 : n - k, i;
        if (k >= FS * 3 / 2 && k - m < FS * 3 / 2) polivoks_midi(0x80, 57, 0);
        memset(st, 0, sizeof st);
        polivoks_panel(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        polivoks_render(st, (uint32_t)m);
        for (i = 0; i < m; i++) L[k + i] = st[2 * i];
        k += m;
    }
}
/* a list of notes on a sample timeline, MIDI velocity 110 (velocity amount is 0 in every DARK preset) */
typedef struct { uint8_t note; int on, off; } ev_t;
static void voice_block(int32_t *o, int n, const ev_t *ev, int nev, int pos)
{
    int e;
    for (e = 0; e < nev; e++) {
        if (ev[e].off >= pos && ev[e].off < pos + n) polivoks_midi(0x80, ev[e].note, 0);
        if (ev[e].on >= pos && ev[e].on < pos + n) polivoks_midi(0x90, ev[e].note, 110);
    }
    polivoks_panel(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    polivoks_render(o, (uint32_t)n);
}
static int name_utf8(int slot, char *nb)
{
    int i; char *p;
    poli_preset_name_utf8(pv_rec_at(slot)->b + 4, nb, 1);
    for (p = nb, i = 0; *p; p++) if (*p == ' ') *p = '_';
    return i;
}

/* demo line: E phrygian, written per 16th (start, length); keys are +12, the presets' footage -1 brings the
 * saws down to E2..A#2 (65-117 Hz) and the SUB one octave under that (33-58 Hz) */
static const int16_t LINE[][3] = {
    {40,0,3},{40,3,2},{43,6,2},{41,8,4},{40,12,3},
    {40,16,3},{40,19,2},{46,22,2},{43,24,4},{41,28,3},
    {40,32,3},{40,35,2},{43,38,2},{41,40,4},{40,44,3},
    {40,48,3},{38,51,2},{36,54,2},{38,56,4},{41,60,3},
};
#define NLINE ((int)(sizeof LINE / sizeof LINE[0]))
static int build_line(ev_t *ev, int bars, double bpm)
{
    double s16 = FS * 60.0 / bpm / 4.0; int b, i, n = 0;
    for (b = 0; b < bars; b += 4)
        for (i = 0; i < NLINE; i++) {
            int st = (int)lrint((b * 16 + LINE[i][1]) * s16), len = (int)lrint(LINE[i][2] * s16) - (int)lrint(s16 * 0.25);
            ev[n].note = (uint8_t)(LINE[i][0] + 12); ev[n].on = st; ev[n].off = st + len; n++;
        }
    return n;
}

static int demo(const char *dir, int slot, int with_drums, const char *tag)
{
    const double bpm = 140.0; const int bars = 8;
    ev_t ev[NLINE * 4]; int nev = build_line(ev, bars, bpm);
    int pat = (int)lrint(bars * FS * 4 * 60.0 / bpm), total = pat + FS, pos = 0, i;
    int32_t *pcm = calloc((size_t)total, sizeof *pcm), o[2 * XF_N];
    uint32_t now = 0; char path[400], nb[64], s[200];
    if (with_drums) { xf_core2_boot(); xtra_init(); xtra_set_c2(3, 0); xf_service(); }
    load(slot);
    if (with_drums == 2) nev = 0;                                /* the drums alone, as the level reference */
    if (with_drums) {
        xf_par.drm_lvl = 32767; xf_par.mix_on = 0;
        xtra_knob(XW_GEN, 3, -10);
        xtra_knob(XW_DRUM, 0, 21 - xtra_get(XW_DRUM, 0));        /* dubstep pack, first pattern (as test_drumsmp);
                                                                   xtra_push then sets the drum level from the default knob */
        xt.on[XW_DRUM] = 1;
        xtra_set_c2(3, 0); xf_service(); xtra_push();
        xf_oh_now = (int32_t)(xtra_lane_snd(5) == 255 ? 19 : xtra_lane_snd(5));
        /* the pack tempo is 140; the transport clock below follows the sample count */
        xtra_transport(1);
    }
    while (pos + (int)XF_N <= total) {
        memset(o, 0, sizeof o);
        if (with_drums) {
            uint32_t target = (uint32_t)((uint64_t)(pos + XF_N) * 1000u / 44100u);
            while (now < target) { xtra_tick(++now); xf_smp_prefetch(); }
            xf_smp_prefetch(); xf_service();
        }
        voice_block(o, XF_N, ev, nev, pos);
        if (with_drums) { xf_smp_prefetch(); xf_host_render_half(o); }
        for (i = 0; i < (int)XF_N; i++) { int32_t v = o[2 * i]; if (v > 32767) v = 32767; if (v < -32768) v = -32768; pcm[pos + i] = v; }
        pos += XF_N;
    }
    if (with_drums) xtra_transport(0);
    name_utf8(slot, nb);
    if (with_drums == 2) snprintf(path, sizeof path, "%s/drums-only-dubstep-140.wav", dir);
    else snprintf(path, sizeof path, "%s/demo-dark-sequence-%s-%s.wav", dir, nb, tag);
    poli_wav_write(path, pcm, pcm, pos);
    stats(pcm, pos, pat, s, sizeof s);
    printf("demo\t%s\t%s\t%d samples\t%s\n", path, tag, pos, s);
    free(pcm);
    return 0;
}

int main(int argc, char **argv)
{
    static int32_t L[FS * 4];
    char s[200], nb[64], path[400];
    int i, j;
    if (argc >= 2 && !strcmp(argv[1], "table")) {
        static const int cmp[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 46, 54, 59, 61 };   /* factory bass slots (0-based) */
        printf("slot\tname\tpeak\theadroom_dB\tclamped\trms_dB\tend_silent\tsilent_after_ms\tSUB\n");
        for (j = 0; j < PV_NDARK; j++) {
            method_a(PV_NSLOT + j, L, FS * 7 / 2); stats(L, FS * 7 / 2, FS * 3 / 2, s, sizeof s);
            poli_preset_name_utf8(pv_rec_at(PV_NSLOT + j)->b + 4, nb, 1);
            printf("%02d\t%s\t%s\t%d\n", PV_NSLOT + j + 1, nb, s, pos[SLOT_SUB]);
        }
        printf("# factory bass presets, same method, for level comparison\n");
        for (j = 0; j < (int)(sizeof cmp / sizeof cmp[0]); j++) {
            method_a(cmp[j], L, FS * 7 / 2); stats(L, FS * 7 / 2, FS * 3 / 2, s, sizeof s);
            poli_preset_name_utf8(pv_rec_at(cmp[j])->b + 4, nb, 1);
            printf("%02d\t%s\t%s\t%d\n", cmp[j] + 1, nb, s, pos[SLOT_SUB]);
        }
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "wavs")) {
        static const ev_t fig[] = { {52, 0, 17640}, {52, 22050, 39690}, {55, 44100, 61740}, {50, 66150, 105840} };
        for (j = 0; j < PV_NDARK; j++) {
            int k = 0, n = FS * 7 / 2;
            static int32_t o[512];
            load(PV_NSLOT + j);
            while (k < n) {
                int m = n - k > 256 ? 256 : n - k;
                memset(o, 0, sizeof o);
                voice_block(o, m, fig, 4, k);
                for (i = 0; i < m; i++) L[k + i] = o[2 * i];
                k += m;
            }
            name_utf8(PV_NSLOT + j, nb);
            snprintf(path, sizeof path, "%s/dark-%02d-%s.wav", argv[2], PV_NSLOT + j + 1, nb);
            poli_wav_write(path, L, L, n);
            stats(L, n, 105840, s, sizeof s);
            printf("wav\t%s\t%s\n", path, s);
        }
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "demo")) {
        int slot = PV_NSLOT + atoi(argv[3]);
        demo(argv[2], slot, 0, "bass-only");
        demo(argv[2], slot, 1, "with-dubstep-drums");
        if (argc >= 5) demo(argv[4], slot, 2, "drums-only-reference");
        return 0;
    }
    fprintf(stderr, "usage: render_dark table | wavs DIR | demo DIR dark_index(0..9)\n");
    return 2;
}
