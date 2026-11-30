/* SPDX-License-Identifier: GPL-3.0-only */
/* Drum-sample bank (v1.3): 22 unique one-shots, 16 kHz IMA-ADPCM, -50 dBFS trim, mid fold with makeup.
 * The encoded audio is NOT GPL (Hans-supplied licensed one-shots; see ATTRIBUTION.txt). This header is GPL.
 * Bank lives in flash. Core 0 prefetches into a RAM ring. Core 1 decodes and mixes from RAM only. */
#ifndef POLI_DRUM_SMP_H
#define POLI_DRUM_SMP_H

#ifndef PV_FEAT_BSS
#define PV_FEAT_BSS
#endif
#ifndef POLI_DRUMSND
#define POLI_DRUMSND 1
#endif
#include <stdint.h>

#define XF_SMP_BASE 26u
#define XF_SMP_N    22u
#define XF_SMP_RING 4096u           /* bytes per voice slot; 6 * 4096 = 24576, in .pool */
/* v1.3k drum swap: 8 user sounds loaded from the flash page (poli_drum_usr.inc), ids 48..55, after the bank */
#define XF_USR_N    8u
#define XF_USR_BASE (XF_SMP_BASE + XF_SMP_N)    /* 48 */
#define XF_SMP_ALL  (XF_SMP_N + XF_USR_N)       /* bank + user: the sample ids core 1 plays */
#define XF_SMP_LIST (1u + 26u + XF_SMP_ALL)     /* AUTO + 26 synth + 22 samples + 8 user: K2 range */

/* short on-screen names: 26 synth (ids 0..25), then 22 samples (ids 26..47) */
static const char *const XF_SND_NAME[26 + 22] = {
    "808K", "808L", "808S", "808CP", "808CH", "808OH", "808LT", "808MT", "808HT",
    "808CB", "808CL", "808RS", "808LC", "808MC", "808HC",
    "909K", "909S", "909CP", "909CH", "909OH", "909LT", "909MT", "909HT", "909RS", "909RD", "909CR",
    "HOUSE", "TRANCE", "MDL", "U808", "U808B", "STOMP",
    "VRIOT", "STARK", "SIZZL", "TIGHT", "BAMBO",
    "VCI", "SSBR", "HAT", "OPEN", "RIDE",
    "TOM1", "TOM5", "TOM26", "TOM52", "EK", "TAIKO"
};
static const char *const XF_LANE_NAME[17] = {
    "KICK", "SNARE", "GHOST", "CLAP", "CH", "OH", "LT", "MT", "HT",
    "RIM", "COWB", "CLAVE", "LC", "MC", "HC", "RIDE", "CRASH"
};

/* v2 preview defaults per genre pack (1 house .. 4 techno); 255 = AUTO (kit flavour). */
static const uint8_t XF_SMP_DEF[5][17] = {
    /* generic 1-8: all AUTO */
    { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 },
    /* house */
    { 26, 255, 255, 37, 39, 40, 42, 44, 46, 255, 255, 255, 255, 255, 255, 41, 255 },
    /* dubstep */
    { 28, 32, 255, 38, 39, 40, 42, 44, 46, 255, 255, 255, 255, 255, 255, 41, 255 },
    /* dNb */
    { 29, 33, 255, 37, 39, 40, 42, 44, 46, 255, 255, 255, 255, 255, 255, 41, 255 },
    /* techno */
    { 27, 255, 255, 37, 39, 40, 42, 44, 46, 255, 255, 255, 255, 255, 255, 41, 255 }
};

typedef struct {
    uint8_t buf[XF_SMP_RING];
    volatile uint32_t filled;    /* IMA bytes copied from the start of this playback */
    volatile uint32_t consumed;  /* IMA bytes the decoder has fully used */
    volatile uint32_t nbytes, nsamp, gen;
    volatile int32_t inst;       /* -1 free, else instrument id */
    uint32_t src;                /* sample index 0..21, user 22..29 (core 0) */
} xf_smp_ring_t;

typedef struct {
    int32_t kick, send, is_ch, is_oh;
} xf_smp_info_t;

extern xf_smp_ring_t xf_smp_ring[6];
extern xf_smp_info_t xf_smp_info[XF_SMP_ALL];
extern volatile uint32_t xf_smp_flash_hold;     /* 1 = core 0 must not read the bank (preset / PAD REC save) */
extern volatile uint32_t xf_smp_underrun;       /* core 1: a decode needed a byte that was not in the ring */
extern volatile uint32_t xf_smp_flash_reads;    /* core 0 bank reads (tests) */
extern volatile uint32_t xf_smp_c1_flash;       /* stays 0: core 1 has no flash path */
extern volatile int32_t xf_oh_now;              /* instrument currently on the open-hat lane */

void xf_smp_init(void);
void xf_smp_prefetch(void);                     /* core 0, main loop: fill rings from flash */
void xf_smp_prepare(uint32_t inst);             /* core 0, before a sample hit is written to the ring */
int xtra_lane_snd(int lane);                    /* 255 = AUTO */
void xtra_set_lane_snd(int lane, int inst);     /* inst 0..47 or 255 */
int xtra_dsnd_lane(void);
int xtra_dsnd_sound(void);                      /* 0 = AUTO, 1..56 = inst+1 */
void xtra_dsnd_knob(int i, int steps);
const char *xtra_snd_name(int inst);            /* inst 0..47, or NULL (user sounds: xtra_usr_name) */
/* v1.3k drum swap (poli_drum_usr.inc). The flash access comes from the app (volt.c); without it there are no user sounds */
typedef struct {
    uint32_t at;                                                /* flash offset of user sound 1; sound k at at + k * XF_USR_ROOM */
    int (*read)(uint32_t off, void *p, uint32_t n);
    int (*erase)(uint32_t off);                                 /* one 4 KiB sector */
    int (*write)(uint32_t off, const void *p, uint32_t n);      /* p in RAM */
    void (*send)(const uint8_t *p, uint32_t n);                 /* a SysEx reply F0 .. F7 */
} xf_usr_io_t;
#define XF_USR_ROOM 16384u                      /* 4 sectors a sound, the 64-byte header included: 2.04 s at 16 kHz */
void xtra_usr_attach(const xf_usr_io_t *io);    /* once at boot: read the 8 sounds, set the lanes they were loaded for */
void xtra_usr_sysex(const uint8_t *p, uint32_t n);   /* a frame 7D 'P' 'V' 'D' cmd ... (between F0 and F7) */
const char *xtra_usr_name(int k);               /* user sound k 0..7: its name, or NULL when the slot is empty */
int xtra_usr_last(void);                        /* the sound of the last event (the message box) */
int xtra_usr_event(int *k);                     /* 0 none, else 1 loaded, 2 played, 3 cleared, 4 failed (k: the sound); clears it */
void xf_smp_hold_begin(void);
void xf_smp_hold_end(void);
int xtra_snd_in_genre(int g, int lane, int inst);


#ifdef DINGHY_HOST
void xf_host_render_half(int32_t *o);           /* one 256-frame half through xf_isr_mix (real DSP path) */
int xf_host_voice_inst(int j);
int xf_host_voice_sample(int j);
uint32_t xf_host_underrun(void);
#endif
#endif
