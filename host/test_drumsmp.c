/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3 drum samples: playback, flash-off underrun, voice steal, choke, in-genre random, and
 * host render of each genre's first ROM pattern through the real firmware DSP path. */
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
#include "wav_write.h"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}

static void boot(void)
{
    xf_core2_boot();
    xtra_init();
    xtra_set_c2(3, 0);
    xf_service();
}

static void half_out(int32_t *o)
{
    uint32_t i;
    for (i = 0; i < 2u * XF_N; i++) o[i] = 0;
    xf_smp_prefetch();
    xf_host_render_half(o);
}

static int32_t half_peak(const int32_t *o)
{
    int32_t p = 0, x;
    uint32_t i;
    for (i = 0; i < XF_N; i++) {
        x = o[2u * i];
        if (x < 0) x = -x;
        if (x > p) p = x;
    }
    return p;
}

static void fire(uint32_t inst, uint32_t vel)
{
    uint32_t w = xf_par.trw;
    if (inst >= XF_SMP_BASE) xf_smp_prepare(inst);
    xf_par.trq[w & (XF_TRQ - 1u)] = inst | vel << 8 | 4096u << 16;
    xf_par.trw = w + 1u;
}

static int voices_playing(void)
{
    int n = 0, j;
    for (j = 0; j < (int)XF_DV; j++)
        if (xf_host_voice_inst(j) >= 0) n++;
    return n;
}

static void test_playback(void)
{
    int32_t o[2 * XF_N];
    int32_t pk = 0;
    uint32_t i;
    char d[128];
    boot();
    xf_par.drm_lvl = 32767;
    xf_par.mix_on = 0;
    fire(XF_SMP_BASE + 0, 127);                  /* house kick */
    for (i = 0; i < 20u; i++) {
        half_out(o);
        if (half_peak(o) > pk) pk = half_peak(o);
    }
    snprintf(d, sizeof d, "peak %d after house kick, voices %d, underrun %u", pk, voices_playing(), xf_host_underrun());
    expect("playback_kick", pk > 1000 && xf_host_underrun() == 0, d);
}

static void test_flash_off(void)
{
    int32_t o[2 * XF_N];
    uint32_t reads0, und0, i, saw_under = 0, quiet = 0;
    char d[160];
    boot();
    xf_par.drm_lvl = 32767;
    fire(XF_SMP_BASE + 15, 127);                 /* ride, 37,996 IMA bytes, longer than one ring */
    xf_smp_prefetch();
    reads0 = xf_smp_flash_reads;
    und0 = xf_smp_underrun;
    xf_smp_flash_hold = 1u;                      /* preset / PAD REC save window */
    for (i = 0; i < 200u; i++) {                 /* ~1.16 s, ring holds ~0.51 s */
        half_out(o);
        if (xf_smp_underrun > und0) saw_under = 1;
        if (saw_under && half_peak(o) < 80) quiet++;
    }
    snprintf(d, sizeof d, "reads %u->%u (must not rise), c1_flash %u, underrun %u->%u, quiet halves %u",
             reads0, xf_smp_flash_reads, xf_smp_c1_flash, und0, xf_smp_underrun, quiet);
    expect("flash_off_no_c1_flash", xf_smp_flash_reads == reads0 && xf_smp_c1_flash == 0 && saw_under && quiet > 0, d);
    xf_smp_flash_hold = 0u;
}

static void test_steal(void)
{
    int32_t o[2 * XF_N];
    uint32_t s;
    char d[128];
    boot();
    xf_par.drm_lvl = 32767;
    /* seven long/different samples; cap is 6 */
    for (s = 0; s < 7u; s++) fire(XF_SMP_BASE + (s == 6 ? 21 : s + 15), 127);
    half_out(o);
    snprintf(d, sizeof d, "voices %d (cap 6)", voices_playing());
    expect("voice_steal_cap", voices_playing() <= 6 && voices_playing() >= 5, d);
}

static void test_choke(void)
{
    int32_t o[2 * XF_N];
    int i, oh_alive, oh_after, j;
    char d[160];
    boot();
    xf_par.drm_lvl = 32767;
    xtra_set_lane_snd(5, (int)(XF_SMP_BASE + 14));   /* OH = open hat sample */
    xtra_set_lane_snd(4, (int)(XF_SMP_BASE + 13));   /* CH = closed hat sample */
    xf_oh_now = (int32_t)(XF_SMP_BASE + 14);
    fire(XF_SMP_BASE + 14, 120);
    half_out(o);
    oh_alive = 0;
    for (j = 0; j < (int)XF_DV; j++)
        if (xf_host_voice_inst(j) == (int)(XF_SMP_BASE + 14)) oh_alive = 1;
    fire(XF_SMP_BASE + 13, 120);
    half_out(o);
    oh_after = 0;
    for (j = 0; j < (int)XF_DV; j++)
        if (xf_host_voice_inst(j) == (int)(XF_SMP_BASE + 14)) oh_after = 1;
    snprintf(d, sizeof d, "OH before %d after CH %d", oh_alive, oh_after);
    expect("choke_oh_by_ch", oh_alive && !oh_after, d);
    (void)i;
}

static void test_random_genre(void)
{
    int g, n, l, inst, bad = 0, okc = 0;
    char d[160];
    boot();
    for (g = 1; g <= 4; g++) {
        xtra_knob(XW_GEN, 0, g - xtra_get(XW_GEN, 0));  /* STYLE */
        xtra_knob(XW_GEN, 3, -10);                      /* LOCK off */
        for (n = 0; n < 40; n++) {
            if (!xtra_generate()) { bad++; break; }
            for (l = 0; l < 17; l++) {
                inst = xtra_lane_snd(l);
                if (inst == 255) continue;
                if (!xtra_snd_in_genre(g, l, inst)) { bad++; }
                else okc++;
            }
        }
    }
    snprintf(d, sizeof d, "ok cells %d, bad %d (40 generates x 4 genres)", okc, bad);
    expect("random_stays_in_genre", bad == 0 && okc > 100, d);
}

static void test_defaults_and_ui(void)
{
    char d[160];
    int ok;
    boot();
    /* pattern 1: AUTO */
    expect("default_generic_auto", xtra_lane_snd(0) == 255, "pattern 1 kick is AUTO");
    xtra_knob(XW_DRUM, 0, 9);                    /* HOUSE1 */
    snprintf(d, sizeof d, "house kick inst %d (want 26 HOUSE sample)", xtra_lane_snd(0));
    expect("v2_default_house_kick", xtra_lane_snd(0) == 26, d);
    expect("v2_default_house_clap", xtra_lane_snd(3) == 37, "VCI clap");
    xtra_knob(XW_DSND, 0, -20);                  /* lane = KICK */
    xtra_knob(XW_DSND, 1, -xtra_dsnd_sound());    /* back to AUTO */
    ok = xtra_lane_snd(0) == 255 && xtra_dsnd_sound() == 0;
    xtra_knob(XW_DSND, 1, 1);                     /* 808K */
    ok = ok && xtra_lane_snd(0) == 0 && xtra_dsnd_sound() == 1;
    xtra_knob(XW_DSND, 1, 26);                    /* HOUSE sample, inst 26 */
    ok = ok && xtra_lane_snd(0) == 26 && strcmp(xtra_snd_name(26), "HOUSE") == 0;
    expect("ui_lane_sound_knobs", ok, "K1 lane, K2 AUTO then 808K then HOUSE");
}

/* ---- render a genre loop through xf_isr_mix / xf_c1_job ---- */
static const uint8_t PACK_PAT[4] = { 9, 21, 33, 45 };   /* first of each 12-pack */
static const char *const GENRE[4] = { "house", "dubstep", "dNb", "techno" };

static int render_genre(int g, const char *path)
{
    /* 8 bars + 1 s ring-out, pack tempo, v2 defaults, real DSP path */
    static const uint8_t BPM[4] = { 126, 140, 174, 130 };
    uint32_t bpm = BPM[g], total, smp = 0, now = 0, hits0, i, bar, pat_smp;
    int32_t *pcm, pk = 1, o[2 * XF_N], x;
    uint32_t *energy;
    int bars = 8, ok = 1;
    FILE *f;
    (void)f;
    boot();
    xf_par.drm_lvl = 32767;
    xf_par.mix_on = 0;
    xtra_knob(XW_GEN, 3, -10);
    xtra_knob(XW_DRUM, 0, PACK_PAT[g] - xtra_get(XW_DRUM, 0));
    /* defaults applied by the PATTERN knob when the genre changes */
    xt.on[XW_DRUM] = 1;
    xtra_set_c2(3, 0);
    xf_service();
    xtra_push();
    xf_oh_now = (int32_t)(xtra_lane_snd(5) == 255 ? 19 : xtra_lane_snd(5));
    hits0 = xf_par.trw;
    xtra_transport(1);
    pat_smp = (uint32_t)(bars * 44100.0 * 4.0 * 60.0 / bpm + 0.5);
    total = pat_smp + 44100u;                    /* +1 s ring-out */
    pcm = calloc(total, sizeof *pcm);
    energy = calloc((size_t)bars, sizeof *energy);
    if (!pcm || !energy) return 0;
    while (smp + XF_N <= total) {
        uint32_t target = (uint32_t)((uint64_t)(smp + XF_N) * 1000u / 44100u);
        while (now < target) { xtra_tick(++now); xf_smp_prefetch(); }
        xf_smp_prefetch();
        xf_service();
        half_out(o);
        for (i = 0; i < XF_N; i++) {
            if (smp + i >= total) break;
            x = o[2u * i];
            pcm[smp + i] = x;
            if (x < 0) x = -x;
            if (x > pk) pk = x;
            if (smp + i < pat_smp) {
                bar = (uint32_t)((smp + i) / (pat_smp / (uint32_t)bars));
                if (bar < (uint32_t)bars) energy[bar] += (uint32_t)(x > 200 ? 1 : 0);
            }
        }
        smp += XF_N;
    }
    xtra_transport(0);
    /* scale to -1 dBFS like the v2 previews */
    {
        double sc = pk > 0 ? (29203.6 / (double)pk) : 1.0;
        for (i = 0; i < total; i++) {
            int v = (int)lrint(pcm[i] * sc);
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            pcm[i] = v;
        }
        if (poli_wav_write(path, pcm, 0, (int)total) != 0) ok = 0;
    }
    printf("render %s  %s  %u samples  patterned %u  peak %d  hits %u  bar-energy",
           GENRE[g], path, total, pat_smp, pk, xf_par.trw - hits0);
    for (bar = 0; bar < (uint32_t)bars; bar++) {
        printf(" %u", energy[bar]);
        if (energy[bar] < 8) ok = 0;             /* hits must persist in every bar */
    }
    printf("  %s\n", ok ? "OK" : "FAIL");
    free(pcm);
    free(energy);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "render") == 0) {
        int g, all = 1;
        char path[512];
        fail = npass = 0;
        for (g = 0; g < 4; g++) {
            snprintf(path, sizeof path, "%s/%s_v1.3_dsp.wav", argv[2], GENRE[g]);
            if (!render_genre(g, path)) all = 0;
        }
        return all ? 0 : 1;
    }
    fail = npass = 0;
    test_playback();
    test_flash_off();
    test_steal();
    test_choke();
    test_random_genre();
    test_defaults_and_ui();
    printf("%d passed, %d failed\n", npass, fail);
    return fail ? 1 : 0;
}
