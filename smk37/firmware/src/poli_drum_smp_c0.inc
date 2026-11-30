/* SPDX-License-Identifier: GPL-3.0-only */
/* Drum samples, core 0 only (included from poli_xtra.c). Prefetch from flash into the RAM ring.
 * Core 1 must not include this file and must not touch PV_SMP_DATA. */
#include "poli_drum_smp.h"
#ifndef PV_SMP_BANK
#define PV_SMP_BANK 1
#endif

/* FELUCCA_ID is set only in the firmware unity build (tools/build.py). Host tests stay in ordinary BSS.
 * The rings must live in .pool so they do not sit in COMMON next to xf_par / xf_patch. */
#if defined(FELUCCA_ID)
xf_smp_ring_t xf_smp_ring[XF_DV] __attribute__((section(".pool")));
#else
xf_smp_ring_t xf_smp_ring[XF_DV];
#endif
xf_smp_info_t xf_smp_info[XF_SMP_ALL] PV_FEAT_BSS;
volatile uint32_t xf_smp_flash_hold PV_FEAT_BSS;
volatile uint32_t xf_smp_underrun PV_FEAT_BSS;
volatile uint32_t xf_smp_flash_reads PV_FEAT_BSS;
volatile uint32_t xf_smp_c1_flash PV_FEAT_BSS;
volatile int32_t xf_oh_now PV_FEAT_BSS;
static uint8_t xt_lane_snd[17] PV_FEAT_BSS;     /* 255 = AUTO */
static uint8_t xt_snd_genre PV_FEAT_BSS;        /* last genre whose defaults were applied */
static uint8_t xt_dsnd_lane PV_FEAT_BSS;

#if PV_SMP_BANK
#include "poli_drum_smp_data.inc"
#endif

static const int32_t XF_SMP_KICK[XF_SMP_N] = {
    1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
static const int32_t XF_SMP_CH[XF_SMP_N] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0
};
static const int32_t XF_SMP_OH[XF_SMP_N] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0
};
/* send: kicks 0; hats/ride a little; others mid (same idea as the synth patches) */
static const int32_t XF_SMP_SEND[XF_SMP_N] = {
    0, 0, 0, 0, 0, 0,
    6553, 6553, 6553, 6553, 6553,
    6553, 6553,
    4915, 4915, 4915,
    6553, 6553, 6553, 6553, 6553, 6553
};

/* which sample ids (0..21) belong in genre 1..4 (bit i of word g-1) */
static const uint32_t XF_SMP_IN_GENRE[4] = {
    (1u << 0) | (1u << 3) | (1u << 11) | (1u << 13) | (1u << 14) | (1u << 15) |
        (1u << 16) | (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20),
    (1u << 2) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 12) | (1u << 11) | (1u << 13) | (1u << 14) | (1u << 15) |
        (1u << 16) | (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20),
    (1u << 3) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 13) | (1u << 14) | (1u << 15) |
        (1u << 16) | (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 21),
    (1u << 1) | (1u << 3) | (1u << 11) | (1u << 13) | (1u << 14) | (1u << 15) |
        (1u << 16) | (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20)
};
/* sample kind: 0 kick 1 snare 2 clap 3 ch 4 oh 5 tom 6 ride 7 perc */
static const uint8_t XF_SMP_KIND[XF_SMP_N] = {
    0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 3, 4, 6, 5, 5, 5, 5, 5, 7
};
static const uint8_t XF_LANE_KIND[17] = {
    0, 1, 1, 2, 3, 4, 5, 5, 5, 7, 7, 7, 5, 5, 5, 6, 7
};

void xf_smp_hold_begin(void) { xf_smp_flash_hold = 1u; }
void xf_smp_hold_end(void) { xf_smp_flash_hold = 0u; }

#if PV_SMP_BANK
static uint8_t xf_smp_rd(uint32_t src, uint32_t off)
{
    xf_smp_flash_reads++;
    if (src >= XF_SMP_N || off >= PV_SMP_DIR[src].nbytes) return 0;
    return PV_SMP_DATA[PV_SMP_DIR[src].off + off];
}
#endif

#include "poli_drum_usr.inc"                   /* v1.3k drum swap: the 8 user sounds */

void xf_smp_init(void)
{
    uint32_t i, j;
    for (j = 0; j < XF_DV; j++) {
        memset(&xf_smp_ring[j], 0, sizeof xf_smp_ring[j]);
        xf_smp_ring[j].inst = -1;
    }
    for (i = 0; i < XF_SMP_N; i++) {
        xf_smp_info[i].kick = XF_SMP_KICK[i];
        xf_smp_info[i].send = XF_SMP_SEND[i];
        xf_smp_info[i].is_ch = XF_SMP_CH[i];
        xf_smp_info[i].is_oh = XF_SMP_OH[i];
    }
    for (i = 0; i < XF_USR_N; i++) xf_usr_info(i);
    for (i = 0; i < 17u; i++) xt_lane_snd[i] = 255u;
    xf_usr_lanes();                              /* (nothing until a sound was loaded: the lanes stay AUTO) */
    xt_snd_genre = 0;
    xt_dsnd_lane = 0;
    xf_smp_flash_hold = 0;
    xf_smp_underrun = 0;
    xf_smp_flash_reads = 0;
    xf_smp_c1_flash = 0;
    xf_oh_now = 5;                               /* DI_OH8 until xtra_push names the lane */
}

void xf_smp_prefetch(void)
{
#if PV_SMP_BANK
    uint32_t j, n, room, take, k;
    if (xf_smp_flash_hold) return;
    for (j = 0; j < XF_DV; j++) {
        xf_smp_ring_t *r = &xf_smp_ring[j];
        if (r->inst < (int32_t)XF_SMP_BASE) continue;
        if (r->filled >= r->nbytes) continue;
        n = r->filled - r->consumed;
        if (n >= XF_SMP_RING) continue;
        room = XF_SMP_RING - n;
        take = r->nbytes - r->filled;
        if (take > room) take = room;
        if (take > 256u) take = 256u;            /* a short burst per slot, then the next voice */
        if (r->src >= XF_SMP_N) { xf_usr_fill(r, take); continue; }   /* v1.3k: a user sound, one flash read */
        for (k = 0; k < take; k++) {
            uint32_t pos = r->filled;
            r->buf[pos & (XF_SMP_RING - 1u)] = xf_smp_rd(r->src, pos);
            r->filled = pos + 1u;
        }
    }
#endif
}

void xf_smp_prepare(uint32_t inst)
{
#if PV_SMP_BANK
    uint32_t si, j, best_j = 0, take, k;
    int32_t best = 0x7FFFFFFF;
    xf_smp_ring_t *r = 0;
    if (inst < XF_SMP_BASE || inst >= XF_SMP_BASE + XF_SMP_ALL) return;
    si = inst - XF_SMP_BASE;
    for (j = 0; j < XF_DV; j++)
        if (xf_smp_ring[j].inst == (int32_t)inst) { r = &xf_smp_ring[j]; break; }
    if (!r)
        for (j = 0; j < XF_DV; j++)
            if (xf_smp_ring[j].inst < 0) { r = &xf_smp_ring[j]; break; }
    if (!r)
        for (j = 0; j < XF_DV; j++) {
            int32_t left = (int32_t)(xf_smp_ring[j].nbytes - xf_smp_ring[j].consumed);
            if (left < best) { best = left; best_j = j; r = &xf_smp_ring[j]; }
            (void)best_j;
        }
    r->src = si;
    r->inst = (int32_t)inst;
    if (si >= XF_SMP_N) {                        /* v1.3k: a user sound (an empty one: nothing to play) */
        uint32_t k = si - XF_SMP_N;
        r->nbytes = xf_usr_ok(k) ? xf_usr[k].nbytes : 0u;
        r->nsamp = xf_usr_ok(k) ? xf_usr[k].nsamp : 0u;
        r->filled = 0;
        r->consumed = 0;
        r->gen++;
        if (xf_smp_flash_hold) return;
        /* the first 1 KiB now (128 ms of sound), the rest from the main loop's prefetch, 256 B a pass */
        xf_usr_fill(r, r->nbytes < 1024u ? r->nbytes : 1024u);
        return;
    }
    r->nbytes = PV_SMP_DIR[si].nbytes;
    r->nsamp = PV_SMP_DIR[si].nsamp;
    r->filled = 0;
    r->consumed = 0;
    r->gen++;
    if (xf_smp_flash_hold) return;               /* core 1 will underrun until flash is back */
    take = r->nbytes;
    if (take > XF_SMP_RING) take = XF_SMP_RING;
    for (k = 0; k < take; k++)
        r->buf[k] = xf_smp_rd(si, k);
    r->filled = take;
#else
    (void)inst;
#endif
}

int xtra_lane_snd(int lane)
{
    return (lane < 0 || lane > 16) ? 255 : xt_lane_snd[lane];
}
void xtra_set_lane_snd(int lane, int inst)
{
    if (lane < 0 || lane > 16) return;
    if (inst != 255 && (inst < 0 || inst >= (int)(XF_SMP_BASE + XF_SMP_ALL))) return;
    xt_lane_snd[lane] = (uint8_t)inst;
}
int xtra_dsnd_lane(void) { return xt_dsnd_lane; }
int xtra_dsnd_sound(void)
{
    uint8_t s = xt_lane_snd[xt_dsnd_lane];
    return s == 255u ? 0 : (int)s + 1;
}
const char *xtra_snd_name(int inst)
{
    if (inst < 0 || inst >= (int)(26 + (int)XF_SMP_N)) return 0;
    return XF_SND_NAME[inst];
}
void xtra_dsnd_knob(int i, int steps)
{
    int v;
    if (!steps) return;
    if (i == 0) {
        v = (int)xt_dsnd_lane + steps;
        if (v < 0) v = 0;
        if (v > 16) v = 16;
        xt_dsnd_lane = (uint8_t)v;
        return;
    }
    if (i != 1) return;
    v = xtra_dsnd_sound() + steps;
    if (v < 0) v = 0;
    if (v > (int)XF_SMP_LIST - 1) v = (int)XF_SMP_LIST - 1;
    xt_lane_snd[xt_dsnd_lane] = v == 0 ? 255u : (uint8_t)(v - 1);
}

static int xt_snd_ok(int g, uint32_t lane, uint32_t inst)
{
    uint32_t kind = XF_LANE_KIND[lane];
    if (inst < XF_DI) {
        /* synth: the flavour's instrument for this lane, plus the 808/909 pair of the same kind */
        if (kind == 0) return inst == DI_BD8 || inst == DI_BDL8 || inst == DI_BD9;
        if (kind == 1) return inst == DI_SD8 || inst == DI_SD9;
        if (kind == 2) return inst == DI_CP8 || inst == DI_CP9;
        if (kind == 3) return inst == DI_CH8 || inst == DI_CH9;
        if (kind == 4) return inst == DI_OH8 || inst == DI_OH9;
        if (kind == 5) return inst == DI_LT8 || inst == DI_MT8 || inst == DI_HT8 || inst == DI_LT9 || inst == DI_MT9 || inst == DI_HT9 ||
                              inst == DI_LC8 || inst == DI_MC8 || inst == DI_HC8;
        if (kind == 6) return inst == DI_RD9 || inst == DI_OH8 || inst == DI_OH9;
        return inst == DI_RS8 || inst == DI_RS9 || inst == DI_CB8 || inst == DI_CL8 || inst == DI_CR9 || inst == DI_OH8 || inst == DI_OH9;
    }
    if (g < 1 || g > 4) return 0;
    inst -= XF_SMP_BASE;
    if (inst >= XF_SMP_N) return 0;
    if (!(XF_SMP_IN_GENRE[g - 1] & (1u << inst))) return 0;
    if (kind == 5) return XF_SMP_KIND[inst] == 5 || XF_SMP_KIND[inst] == 7;
    if (kind == 7) return XF_SMP_KIND[inst] == 7 || XF_SMP_KIND[inst] == 5;
    return XF_SMP_KIND[inst] == kind;
}

static void xt_snd_defaults(int g)
{
    int l;
    if (g < 0 || g > 4) g = 0;
    for (l = 0; l < 17; l++) xt_lane_snd[l] = XF_SMP_DEF[g][l];
    xf_usr_lanes();                              /* v1.3k: a loaded user sound keeps its lane */
    xt_snd_genre = (uint8_t)g;
}

static void xt_snd_randomize(int g)
{
    uint32_t l, n, pick, c[80], i, inst;
    if (g < 1) return;                           /* 1-8: leave AUTO / the kit flavour */
    for (l = 0; l < 17u; l++) {
        n = 0;
        for (inst = 0; inst < XF_DI + XF_SMP_N && n < 80u; inst++)
            if (xt_snd_ok(g, l, inst)) c[n++] = inst;
        if (!n) continue;
        pick = 0;
        for (i = 0; i < n; i++) {                /* draw from the drums' own random numbers */
            if (xt_drndn((int)(n - i)) == 0) { pick = c[i]; break; }
            pick = c[i];
        }
        /* a fairer pick: */
        pick = c[xt_drndn((int)n)];
        xt_lane_snd[l] = (uint8_t)pick;
    }
    xf_usr_lanes();                              /* v1.3k: a loaded user sound keeps its lane */
}

static uint32_t xt_lane_inst(uint32_t l, int f)
{
    uint8_t s = xt_lane_snd[l];
    uint32_t in;
    if (s != 255u) return s;
    in = XT_KF_LANE[f][l];
    if (l == L_KICK && xt.wp.lng && f == KF_808) in = DI_BDL8;
    return in;
}

int xtra_snd_in_genre(int g, int lane, int inst)
{
    if (lane < 0 || lane > 16 || inst < 0) return 0;
    return xt_snd_ok(g, (uint32_t)lane, (uint32_t)inst);
}
