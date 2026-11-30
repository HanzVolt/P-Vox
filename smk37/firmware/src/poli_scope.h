/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3l scope: a copy of the synth's output for the screen's oscilloscope (AMP EG and FILTER pages).
 * The audio interrupt calls poli_scope_capture() once per half, after the sound is made and before MASTER: the left
 * channel, every 2nd frame (22.05 kHz), 128 values into one of 8 rows of a 1,024-value ring (46 ms). It only reads the
 * half; the sound is not changed. All the drawing (trigger, timebase, trace) is in the main loop (poli_ui.c). */
#ifndef POLI_SCOPE_H
#define POLI_SCOPE_H
#include <stdint.h>
#ifndef POLI_SCOPE_BSS
#ifdef PV_FEAT_BSS
#define POLI_SCOPE_BSS PV_FEAT_BSS
#else
#define POLI_SCOPE_BSS
#endif
#endif
enum { PSC_ROW = 128, PSC_ROWS = 8, PSC_N = PSC_ROW * PSC_ROWS, PSC_RATE = 22050 };
static int16_t psc_ring[PSC_N] POLI_SCOPE_BSS;
static volatile uint32_t psc_seq POLI_SCOPE_BSS;   /* halves captured; row (psc_seq & 7) is written next */
/* o: one half of interleaved stereo Q15 in int32 (256 frames): only the left channel is read */
static inline __attribute__((always_inline)) void poli_scope_capture(const int32_t *o)
{
    uint32_t s = psc_seq, k;
    int16_t *d = &psc_ring[(s & (PSC_ROWS - 1u)) * PSC_ROW];
    for (k = 0; k < PSC_ROW; k++)
        d[k] = (int16_t)o[4u * k];
    psc_seq = s + 1u;
}
#endif
