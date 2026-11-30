/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3k drum swap (firmware/src/poli_drum_usr.inc): the flash page's frames (host/drumusr_fixture.h, made by
 * tools/pvox_drum_fixture.js from the page's own code) into a RAM model of the store's 8 slots, then playback through
 * the real core-1 decoder. Host only: no flash chip, no USB. */
#define _DEFAULT_SOURCE 1
#define DINGHY_HOST 1
#define PV_SMP_BANK 1
#define XT_HOLD_DEFAULT 0
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_c2fx.c"
#include "poli_nav.c"
#include "drumusr_fixture.h"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}

/* ---- a NOR flash model of the 8 slots: erase = 0xFF, a write can only clear bits; every access range-checked */
#define AT 0x00097000u
static uint8_t fl[XF_USR_N * XF_USR_ROOM];
static uint32_t n_erase, n_write, n_read, out_of_window;
static uint8_t rep[256];
static uint32_t rep_n, n_rep;
static int f_in(uint32_t off, uint32_t n) { return off >= AT && n <= sizeof fl && off - AT <= sizeof fl - n; }
static int f_read(uint32_t off, void *p, uint32_t n) { n_read++; if (!f_in(off, n)) { out_of_window++; return -1; } memcpy(p, fl + (off - AT), n); return 0; }
static int f_erase(uint32_t off) { n_erase++; if (!f_in(off, 4096u) || (off & 0xFFFu)) { out_of_window++; return -8; } memset(fl + (off - AT), 0xFF, 4096u); return 0; }
static int f_write(uint32_t off, const void *p, uint32_t n)
{
    uint32_t i;
    n_write++;
    if (!f_in(off, n)) { out_of_window++; return -8; }
    for (i = 0; i < n; i++) fl[off - AT + i] &= ((const uint8_t *)p)[i];
    return 0;
}
static void f_send(const uint8_t *p, uint32_t n) { n_rep++; rep_n = n < sizeof rep ? n : sizeof rep; memcpy(rep, p, rep_n); }
static const xf_usr_io_t IO = { AT, f_read, f_erase, f_write, f_send };

static void boot(int attach)
{
    xf_core2_boot();
    xtra_init();
    xtra_set_c2(3, 0);
    xf_service();
    if (attach) xtra_usr_attach(&IO);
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
    for (i = 0; i < XF_N; i++) { x = o[2u * i]; if (x < 0) x = -x; if (x > p) p = x; }
    return p;
}
/* send frames; 0 when every reply is the cmd's answer with status 0 */
static int send_all(const uint8_t *bytes, const uint16_t *len, uint32_t n, uint32_t *last_status)
{
    uint32_t i, at = 0, bad = 0;
    for (i = 0; i < n; i++) {
        n_rep = 0;
        xtra_usr_sysex(bytes + at, len[i]);
        if (n_rep != 1 || rep[0] != 0xF0 || rep[5] != (uint8_t)(bytes[at + 4] | 0x40u) || rep[6]) bad++;
        if (last_status) *last_status = n_rep ? rep[6] : 255u;
        at += len[i];
    }
    return (int)bad;
}
#define SEND(tag, st) send_all(tag##_bytes, tag##_len, sizeof tag##_len / sizeof tag##_len[0], st)

static uint32_t render_pattern(uint32_t *hash_out, int g)
{
    int32_t o[2 * XF_N];
    uint32_t i, k, h = 2166136261u, now = 0, hits0;
    xf_par.drm_lvl = 32767;
    xf_par.mix_on = 0;
    xtra_knob(XW_GEN, 3, -10);
    xtra_knob(XW_DRUM, 0, 9 + 12 * g - xtra_get(XW_DRUM, 0));   /* the genre pack's first pattern (its defaults) */
    xt.on[XW_DRUM] = 1;
    xtra_set_c2(3, 0);
    xf_service();
    xtra_push();
    xf_oh_now = (int32_t)(xtra_lane_snd(5) == 255 ? 19 : xtra_lane_snd(5));
    hits0 = xf_par.trw;
    xtra_transport(1);
    for (i = 0; i < 400u; i++) {                 /* 2.3 s */
        uint32_t target = (uint32_t)((uint64_t)((i + 1u) * XF_N) * 1000u / 44100u);
        while (now < target) { xtra_tick(++now); xf_smp_prefetch(); }
        xf_service();
        half_out(o);
        for (k = 0; k < 2u * XF_N; k++) { h ^= (uint32_t)o[k]; h *= 16777619u; }
    }
    xtra_transport(0);
    *hash_out = h ^ (xf_par.trw - hits0) * 0x9E3779B1u;
    if (xf_par.trw - hits0 < 8u) *hash_out = 0;  /* (no hits: not a test of anything) */
    return xf_host_underrun();
}

static uint32_t fresh_render(int attach, int g)
{
    int fd[2], stt;
    uint32_t h = 0;
    pid_t p;
    if (pipe(fd)) return 0;
    p = fork();
    if (p == 0) {
        close(fd[0]);
        boot(attach); render_pattern(&h, g);
        if (write(fd[1], &h, sizeof h) != (ssize_t)sizeof h) _exit(1);
        _exit(0);
    }
    close(fd[1]);
    if (read(fd[0], &h, sizeof h) != (ssize_t)sizeof h) h = 0;
    close(fd[0]);
    waitpid(p, &stt, 0);
    return h;
}

int main(void)
{
    char d[256];
    int32_t o[2 * XF_N];
    uint32_t i, st, h0[4], h1[4], und;
    int g, k, ok;
    memset(fl, 0xFF, sizeof fl);

    /* 1. nothing loaded: the drums sound exactly as without the feature (same hash, every genre) */
    /* each render in a fresh process = a fresh power-on (the sequencer's random state carries over a soft boot) */
    ok = 1;
    for (g = 0; g < 4; g++) { h0[g] = fresh_render(0, g); h1[g] = fresh_render(1, g); ok = ok && h0[g] && h0[g] == h1[g]; }
    snprintf(d, sizeof d, "4 genre loops, 400 halves each: hashes %08x %08x %08x %08x (with an empty store attached: %08x %08x %08x %08x)", h0[0], h0[1], h0[2], h0[3], h1[0], h1[1], h1[2], h1[3]);
    expect("empty_store_same_sound", ok, d);
    boot(1);
    ok = 1;
    for (k = 0; k < 17; k++) ok = ok && xtra_lane_snd(k) == 255;
    expect("empty_store_lanes_auto", ok && xtra_usr_name(0) == 0, "17 lanes AUTO, user 1 empty");

    /* 2. HELLO on an empty store */
    n_rep = 0; xtra_usr_sysex(FX_HELLO, sizeof FX_HELLO);
    snprintf(d, sizeof d, "reply %u B: ver %u, %u sounds, %u KiB; sound 1 loaded %u lane %u", rep_n, rep[6], rep[7], rep[8], rep[9], rep[10]);
    expect("hello_empty", n_rep == 1 && rep_n == 7u + 3u + 8u * 11u && rep[5] == 0x41 && rep[6] == 1 && rep[7] == 8 && rep[8] == 16 && rep[9] == 0 && rep[10] == 127 && rep[rep_n - 1] == 0xF7, d);

    /* 3. the page's upload of sound A (USER 1, KICK) */
    n_erase = n_write = 0;
    ok = SEND(fx_up_a, &st) == 0;
    snprintf(d, sizeof d, "%u frames, all status 0: %d; %u erases, %u writes; slot bytes = the page's image: %d",
             FX_UP_A_N, ok, n_erase, n_write, memcmp(fl, FX_IMG_A, sizeof FX_IMG_A) == 0);
    expect("upload_a", ok && memcmp(fl, FX_IMG_A, sizeof FX_IMG_A) == 0 && n_erase == (sizeof FX_IMG_A + 4095u) / 4096u, d);
    snprintf(d, sizeof d, "lane KICK = inst %d (want 48), name %s, event %d", xtra_lane_snd(0), xtra_usr_name(0) ? xtra_usr_name(0) : "(none)", xtra_usr_event(&k));
    expect("upload_a_lane_and_name", xtra_lane_snd(0) == 48 && xtra_usr_name(0) && !strcmp(xtra_usr_name(0), "MY KICK") && xtra_usr_last() == 0, d);
    n_rep = 0; xtra_usr_sysex(FX_HELLO, sizeof FX_HELLO);
    expect("hello_loaded", rep[9] == 1 && rep[10] == 0 && rep[11] == 0 && !memcmp(rep + 12, "MY KICK", 7), "HELLO: sound 1 loaded, lane 0, kind kick, MY KICK");

    /* 4. play it through core 1: the ring holds the image's data, it sounds, no underrun, core 1 never reads flash */
    boot(1);
    xf_par.drm_lvl = 32767; xf_par.mix_on = 0;
    {
        uint32_t w = xf_par.trw, peak = 0, r0 = n_read;
        xt_hit(48u, 127u, 4096u);
        ok = xf_par.trw == w + 1u;
        for (i = 0; i < XF_DV && xf_smp_ring[i].inst != 48; i++) ;
        ok = ok && i < XF_DV && xf_smp_ring[i].filled == 1024u && !memcmp(xf_smp_ring[i].buf, FX_IMG_A + 64, 1024);
        for (k = 0; k < 60; k++) { half_out(o); if ((uint32_t)half_peak(o) > peak) peak = (uint32_t)half_peak(o); }
        snprintf(d, sizeof d, "ring first 1 KiB = image data: %d; peak %u; ring filled %u of %u; underrun %u; core-1 flash %u; flash reads %u",
                 ok, peak, i < XF_DV ? xf_smp_ring[i].filled : 0, i < XF_DV ? xf_smp_ring[i].nbytes : 0, xf_host_underrun(), xf_smp_c1_flash, n_read - r0);
        expect("play_a", ok && peak > 1000u && xf_host_underrun() == 0 && xf_smp_c1_flash == 0 && xf_smp_ring[i].filled == xf_smp_ring[i].nbytes, d);
    }
    /* the decoder's own output equals the page's decode of its PCM (core 1 xf_c1_ima on the same bytes) */
    {
        xf_smp_ring_t r; xf_smp_voice_t s;
        int32_t maxe = 0, e;
        memset(&r, 0, sizeof r); memset(&s, 0, sizeof s);
        r.nsamp = sizeof FX_PCM_A / sizeof FX_PCM_A[0]; r.nbytes = sizeof FX_IMG_A - 64u;
        memcpy(r.buf, FX_IMG_A + 64, r.nbytes < XF_SMP_RING ? r.nbytes : XF_SMP_RING); r.filled = r.nbytes < XF_SMP_RING ? r.nbytes : XF_SMP_RING;
        for (i = 0; i < r.filled * 2u && i < r.nsamp; i++) { e = xf_c1_ima(&s, &r) - FX_PCM_A[i]; if (e < 0) e = -e; if (e > maxe) maxe = e; }
        snprintf(d, sizeof d, "%u samples decoded, largest error vs the page's PCM %d (ADPCM, of 32767)", i, maxe);
        expect("decode_a_close", maxe < 3000 && i > 4000u, d);
    }

    /* 5. a genre's defaults and a random pick keep the loaded sound on its lane */
    for (g = 1; g <= 4; g++) xtra_knob(XW_DRUM, 0, 9 + 12 * (g - 1) - xtra_get(XW_DRUM, 0));
    xtra_knob(XW_GEN, 3, -10);
    xtra_generate();
    snprintf(d, sizeof d, "after 4 genre changes and a GENERATE: KICK lane %d, SNARE lane %d", xtra_lane_snd(0), xtra_lane_snd(1));
    expect("lane_kept_over_genre", xtra_lane_snd(0) == 48, d);
    /* the DRUM SOUND page: K2 reaches the user sounds (the list now ends at 56 = user 8) */
    xtra_knob(XW_DSND, 0, -20);
    xtra_knob(XW_DSND, 1, 100);
    snprintf(d, sizeof d, "K2 top: sound %d (want 56 = USER 8), K2 range %d", xtra_dsnd_sound(), (int)XF_SMP_LIST - 1);
    expect("dsnd_reaches_user", xtra_dsnd_sound() == 56 && xtra_lane_snd(0) == 55, d);
    i = xf_par.trw; xt_hit(55u, 100u, 4096u);
    expect("empty_user_sound_silent", xf_par.trw == i, "a hit on an empty user sound is dropped");

    /* 6. a power cycle: the store is read again and the lane comes back */
    boot(1);
    snprintf(d, sizeof d, "after a reboot: KICK lane %d, name %s", xtra_lane_snd(0), xtra_usr_name(0) ? xtra_usr_name(0) : "(none)");
    expect("reboot_keeps", xtra_lane_snd(0) == 48 && xtra_usr_name(0) != 0, d);

    /* 7. the longest sound (B: 2.04 s, cut, USER 3 on RIDE) plays to its end, prefetch keeping up */
    ok = SEND(fx_up_b, &st) == 0;
    boot(1);
    xf_par.drm_lvl = 32767;
    xt_hit(50u, 127u, 4096u);
    und = xf_host_underrun();
    for (k = 0; k < 400; k++) half_out(o);
    for (i = 0; i < XF_DV && xf_smp_ring[i].inst != 50; i++) ;
    snprintf(d, sizeof d, "upload ok %d (%u B, %u frames), lane RIDE %d, filled %u of %u, underrun %u",
             ok, (unsigned)sizeof FX_IMG_B, FX_UP_B_N, xtra_lane_snd(15), i < XF_DV ? xf_smp_ring[i].filled : 0, i < XF_DV ? xf_smp_ring[i].nbytes : 0, xf_host_underrun() - und);
    expect("long_sound_b", ok && sizeof FX_IMG_B == XF_USR_ROOM && xtra_lane_snd(15) == 50 && i < XF_DV && xf_smp_ring[i].filled == xf_smp_ring[i].nbytes && xf_host_underrun() == und, d);

    /* 8. refusals: a damaged byte (CRC), a frame out of order, too long, no such sound */
    {
        static uint8_t bad[sizeof fx_up_a_bytes];
        uint32_t at = 0, s_last = 0, j;
        memcpy(bad, fx_up_a_bytes, sizeof bad);
        bad[fx_up_a_len[0] + 30] ^= 0x01;        /* a data byte of the first DATA frame */
        for (j = 0; j < FX_UP_A_N; j++) { bad[at + 5] = 1; at += fx_up_a_len[j]; }   /* to USER 2 */
        at = 0;
        for (j = 0; j < FX_UP_A_N; j++) { n_rep = 0; xtra_usr_sysex(bad + at, fx_up_a_len[j]); s_last = rep[6]; at += fx_up_a_len[j]; }
        snprintf(d, sizeof d, "commit status %u (want 3 CRC), USER 2 %s, event %d", s_last, xtra_usr_name(1) ? "loaded" : "empty", xtra_usr_event(&k));
        expect("refuse_crc", s_last == 3u && xtra_usr_name(1) == 0, d);
    }
    {
        uint8_t f[12] = { 0x7D, 'P', 'V', 'D', 2, 3, 0, 0, 2 };   /* BEGIN USER 4, 32 KiB */
        uint8_t g2[12] = { 0x7D, 'P', 'V', 'D', 2, 3, 100, 1 , 0 };   /* BEGIN USER 4, 228 B */
        uint8_t dt[20] = { 0x7D, 'P', 'V', 'D', 3, 3, 7, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7 };   /* DATA at 7: out of order */
        uint8_t nos[6] = { 0x7D, 'P', 'V', 'D', 6, 9 };
        uint32_t s1, s2, s3;
        n_rep = 0; xtra_usr_sysex(f, 9); s1 = rep[6];
        xtra_usr_sysex(g2, 9);
        n_rep = 0; xtra_usr_sysex(dt, 17); s2 = rep[6];
        n_rep = 0; xtra_usr_sysex(nos, 6); s3 = rep[6];
        snprintf(d, sizeof d, "too long %u (2), out of order %u (6), sound 10 %u (1)", s1, s2, s3);
        expect("refuse_len_order_slot", s1 == 2u && s2 == 6u && s3 == 1u, d);
    }
    /* foreign data in the slot (another firmware's: HV-GTAR's "HVD1" header) is not taken */
    memcpy(fl + 4u * XF_USR_ROOM, "HVD1", 4);
    boot(1);
    expect("foreign_ignored", xtra_usr_name(4) == 0, "an HVD1 image in USER 5's place: empty");

    /* 9. PLAY from the page: status 0, a hit, core 1 kept on 2.5 s with the drums stopped */
    boot(1);
    xtra_tick(1000u);
    i = xf_par.trw; n_rep = 0;
    xtra_usr_sysex(FX_PLAY_A, sizeof FX_PLAY_A);
    ok = n_rep == 1 && rep[6] == 0 && xf_par.trw == i + 1u && xtra_fx_wanted();
    xtra_tick(1100u); xtra_tick(2000u);
    ok = ok && xtra_fx_wanted();
    xtra_tick(3700u);
    expect("play_from_page", ok && !xtra_fx_wanted() && xtra_usr_event(&k) == 2, "PLAY: status 0, one hit, the second core on for 2.5 s, then off");

    /* 10. ERASE: the slot empty, KICK back to AUTO (the kit's own kick) */
    n_rep = 0;
    xtra_usr_sysex(FX_ERASE_A, sizeof FX_ERASE_A);
    snprintf(d, sizeof d, "status %u, KICK lane %d (255 = AUTO), USER 1 %s, header %02x%02x%02x%02x", rep[6], xtra_lane_snd(0), xtra_usr_name(0) ? "loaded" : "empty", fl[0], fl[1], fl[2], fl[3]);
    expect("erase_a", rep[6] == 0 && xtra_lane_snd(0) == 255 && xtra_usr_name(0) == 0 && fl[0] == 0 && xtra_usr_event(&k) == 3, d);
    boot(1);
    expect("erase_survives_reboot", xtra_usr_name(0) == 0 && xtra_lane_snd(0) == 255 && xtra_lane_snd(15) == 50, "after a reboot: USER 1 empty, RIDE still USER 3");

    snprintf(d, sizeof d, "%u accesses outside 0x%05X..0x%05X", out_of_window, AT, AT + (unsigned)sizeof fl);
    expect("flash_window_only", out_of_window == 0, d);
    printf("HOST-DRUMUSR PASS %d PASS %d FAIL\n", npass, fail);
    return fail ? 1 : 0;
}
