/* SPDX-License-Identifier: GPL-3.0-only */
/* Polivoks load screen (Hans, 2026-11-12, locked design): black, then ПОЛИВОКС (Terminus Bold 10x18 wordmark
 * face at 2x, cream) at the top and the FORM / HanzVolt HV logo directly underneath; both fade in together;
 * then the voice "Polivoks by Hans Volt" (Hans Volt's own recording); then Hans's P-VOX panel photograph
 * for 2 seconds while a Rough Reese (DARK slot 65) sting plays (sounding A1, a quick filter sweep); then the synth page.
 * A key or button press skips the rest of the 2 s splash. The sting does not change the loaded preset or the last-slot save.
 *
 * This code is GPL-3.0-only. The HV logo data it draws (poli_boot_logo.h) is NOT: (C) Hans Volt (HanzVolt),
 * all rights reserved, see ATTRIBUTION.txt. The voice data (poli_boot_voice.h) is Hans Volt's own recording;
 * it is not offered under GPL-3.0 (ATTRIBUTION.txt).
 *
 * Runs once, in app_main, before the main loop. Nothing here is reachable from the audio ISR
 * (fm1_alnk0_irq): the ISR source is unchanged. The fade runs with the ISR live (the synth renders silence: no
 * key or MIDI is read yet). The voice is fed from the main thread with the ALNK0 IRQ masked (route c2 of
 * polivoks-bootscreen-score-readonly-20261112/REPORT.md): poll the half-free flag, fill the free half,
 * ack it; after the clip two whole halves of zeros, then the IRQ is unmasked again (ICFG enable bit only;
 * the vector was already set in fm1_audio_init, before fm1_guard_lock_top) and the synth renders.
 * UNTESTED ON HARDWARE: whether CON2's half flag sets while the IRQ is masked, refill timing (5.8 ms a half),
 * a pending IRQ firing on unmask (harmless: the ISR renders the synth's silence) are unknown. If the flag
 * never comes, the wait gives up after the clip length + 500 ms and the synth starts (the DMA then replays the
 * last synth half: silence). */
#include "poli_boot_logo.h"
#include "poli_boot_voice.h"
#include "poli_boot_splash.h"

#define BOOT_WORD_Y 4          /* ПОЛИВОКС cell 36 rows: 4..39 (ink 10..35) */
#define BOOT_LOGO_Y 48         /* HV logo 188 rows: 48..235; 12 rows between the letters' ink and the logo */
#define BOOT_FADE_MS 600u
#define BOOT_STRIP_H 60        /* 4 strips of 240 x 60 (the device canvas is 240 x 64) */
#define BOOT_ISR_PRIO 3u       /* as platform.c fm1_audio_init */
_Static_assert(BOOT_LOGO_Y >= BOOT_WORD_Y + 2 * TB20_H, "the logo overlaps the wordmark cell");
_Static_assert(BOOT_LOGO_Y + POLI_LOGO_H <= 240, "the logo runs off the screen");
_Static_assert(POLI_LOGO_W == 240, "the logo is drawn as whole canvas rows");
_Static_assert(240u * BOOT_STRIP_H <= CV_MAX, "boot strip exceeds the canvas");

/* Host-test counters (host/test_boot.c defines POLI_BOOT_TEST). The device build keeps no boot state in RAM,
 * so no static of the synth moves (the ISR path's code stays instruction-for-instruction the same). */
#ifdef POLI_BOOT_TEST
static uint32_t boot_frames, boot_halves, boot_timeout, boot_splash_frames, boot_splash_ms, boot_splash_skipped;
static uint8_t boot_skip_req;
#define BOOT_COUNT(x) ((x)++)
#define BOOT_FLAG(x) ((x) = 1u)
#else
#define BOOT_COUNT(x) ((void)0)
#define BOOT_FLAG(x) ((void)0)
#endif

/* v1.3j: the panel photograph after the voice, and the Rough Reese sting under it. */
#define BOOT_SPLASH_MS 2000u
#define BOOT_STING_NOTE 45u         /* A2; Rough Reese footage is -1, so this sounds as A1 */
#define BOOT_STING_VEL  127u
#define BOOT_SWEEP_UP_MS 90u        /* cutoff opens quickly */
#define BOOT_SWEEP_DOWN_MS 220u     /* then settles */
#define BOOT_CUT_START 18
#define BOOT_CUT_PEAK  108
#define BOOT_CUT_HOLD  72
#define BOOT_NOTE_OFF_MS 1750u      /* release into the last 250 ms of the 2 s */
_Static_assert(POLI_SPLASH_W == 240 && POLI_SPLASH_H == 240, "splash is a full screen");
_Static_assert(240u * BOOT_STRIP_H <= CV_MAX, "splash strip exceeds the canvas");

static uint16_t boot_dim(uint16_t c, uint32_t k)   /* brightness k 0..256, as FORM splash_dim */
{
    uint32_t r = (uint32_t)(c >> 11), g = (uint32_t)((c >> 5) & 63u), b = (uint32_t)(c & 31u);
    if (k >= 256u)
        return c;
    return (uint16_t)((r * k >> 8) << 11 | (g * k >> 8) << 5 | (b * k >> 8));
}

/* ПОЛИВОКС at 2x from the TB20 bitmaps, centred, into the canvas strip that starts at screen row origin */
static void boot_word(int origin, uint16_t c)
{
    static const uint16_t CP[8] = {0x041F, 0x041E, 0x041B, 0x0418, 0x0412, 0x041E, 0x041A, 0x0421};
    int i, row, col, x0 = 120 - (7 * 2 * TB20_W + 2 * TB20_W) / 2;
    for (i = 0; i < 8; i++) {
        int gi = glyph_at(F_T20, CP[i]);
        if (gi < 0)
            continue;
        for (row = 0; row < TB20_H; row++) {
            unsigned m = TB20_BITS[gi][row];
            int y = BOOT_WORD_Y + 2 * row - origin;
            if (!m || y + 1 < 0 || y >= BOOT_STRIP_H)
                continue;
            for (col = 0; col < TB20_W; col++)
                if (m & (1u << (TB20_W - 1 - col))) {
                    int x = x0 + i * 2 * TB20_W + 2 * col;
                    cv_pset(x, y, c); cv_pset(x + 1, y, c); cv_pset(x, y + 1, c); cv_pset(x + 1, y + 1, c);
                }
        }
    }
}

/* the logo rows inside the strip [origin, origin + BOOT_STRIP_H), palette dimmed once a frame */
static void boot_logo(int origin, const uint16_t *pal)
{
    int32_t y0 = origin > BOOT_LOGO_Y ? origin : BOOT_LOGO_Y;
    int32_t y1 = origin + BOOT_STRIP_H < BOOT_LOGO_Y + POLI_LOGO_H ? origin + BOOT_STRIP_H : BOOT_LOGO_Y + POLI_LOGO_H;
    uint32_t lo, hi, pos = 0, i, at;
    if (y0 >= y1)
        return;
    lo = (uint32_t)(y0 - BOOT_LOGO_Y) * POLI_LOGO_W;
    hi = (uint32_t)(y1 - BOOT_LOGO_Y) * POLI_LOGO_W;
    at = (uint32_t)(y0 - origin) * POLI_LOGO_W;   /* canvas index of logo pixel lo */
    for (i = 0; i < sizeof POLI_LOGO_RLE && pos < hi; i++) {
        uint32_t run = (POLI_LOGO_RLE[i] >> 4) + 1u, c = POLI_LOGO_RLE[i] & 15u, p;
        if (c && pos + run > lo)
            for (p = pos < lo ? lo : pos; p < pos + run && p < hi; p++)
                cv_px[p - lo + at] = pal[c];
        pos += run;
    }
}

static void boot_draw(uint32_t k)
{
    uint16_t pal[16];
    uint32_t ci;
    int origin;
    for (ci = 0; ci < 16u; ci++)
        pal[ci] = swap16(boot_dim(POLI_LOGO_PAL[ci], k));
    for (origin = 0; origin < 240; origin += BOOT_STRIP_H) {
        cv_begin(240, BOOT_STRIP_H, C_BLACK);
        if (origin < BOOT_WORD_Y + 2 * TB20_H)
            boot_word(origin, boot_dim(COL_CREAM, k));
        boot_logo(origin, pal);
        cv_blit(0, (uint32_t)origin);
    }
    BOOT_COUNT(boot_frames);
}

/* ---- the voice: IMA-ADPCM 16 kHz, linear interpolation to 44.1 kHz (exact rational step 16000 / 44100) */
static const int16_t BOOT_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
    97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
    4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
    18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t BOOT_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

typedef struct {
    int32_t pred, idx;         /* decoder state */
    uint32_t n;                /* 16 kHz samples decoded so far */
    uint32_t acc;              /* 44.1 kHz phase: 0..44099 between s0 and s1 */
    int32_t s0, s1;
    uint32_t out;              /* 44.1 kHz frames produced (voice, before the zeros) */
    uint8_t done;
} boot_voice_t;

static int32_t boot_adpcm(boot_voice_t *v)
{
    uint32_t c, st;
    int32_t d;
    if (v->n >= POLI_VOICE_N)
        return 0;
    c = (uint32_t)(POLI_VOICE_ADPCM[v->n >> 1] >> ((v->n & 1u) * 4u)) & 15u;
    v->n++;
    st = (uint32_t)BOOT_STEP[v->idx];
    d = (int32_t)(st >> 3);
    if (c & 4u) d += (int32_t)st;
    if (c & 2u) d += (int32_t)(st >> 1);
    if (c & 1u) d += (int32_t)(st >> 2);
    v->pred += c & 8u ? -d : d;
    if (v->pred > 32767) v->pred = 32767;
    if (v->pred < -32768) v->pred = -32768;
    v->idx += BOOT_IDX[c & 7u];
    if (v->idx < 0) v->idx = 0;
    if (v->idx > 88) v->idx = 88;
    return v->pred;
}

static void boot_voice_init(boot_voice_t *v)
{
    v->pred = v->idx = 0;
    v->n = 0;
    v->acc = 0;
    v->out = 0;
    v->done = 0;
    v->s0 = boot_adpcm(v);
    v->s1 = boot_adpcm(v);
}

/* the next 44.1 kHz sample (Q15); 0 and done once the last 16 kHz sample is passed */
static int32_t boot_voice_next(boot_voice_t *v)
{
    int32_t s;
    uint32_t f;
    if (v->done)
        return 0;
    f = (v->acc << 15) / 44100u;                     /* 0..32767 */
    s = v->s0 + (((v->s1 - v->s0) * (int32_t)f) >> 15);
    v->out++;
    v->acc += POLI_VOICE_RATE;
    if (v->acc >= 44100u) {
        v->acc -= 44100u;
        if (v->n >= POLI_VOICE_N) {
            v->done = 1;                             /* s1 was the last sample (0: the clip ends in zeros) */
        } else {
            v->s0 = v->s1;
            v->s1 = boot_adpcm(v);
        }
    }
    return s;
}

/* one half: L = R = voice x MASTER (as out_gain_block's unmuted gain: v * m >> 12, clamped), Q15 -> 24 bit as
 * the ISR's << 7. Returns 1 when the half was all zeros (past the end of the clip) */
static int boot_fill(int32_t *o, uint32_t frames, boot_voice_t *v, int32_t master)
{
    uint32_t i;
    int was_done = v->done;
    for (i = 0; i < frames; i++) {
        int32_t s = (boot_voice_next(v) * master) >> 12;
        s = s > 32767 ? 32767 : s < -32767 ? -32767 : s;
        o[2u * i] = s * 128;                         /* (= the ISR's << 7, defined for negative s) */
        o[2u * i + 1u] = s * 128;
    }
    return was_done;
}

static void boot_fade_in(void)
{
    uint32_t t0 = fm1_ms, e;
    do {
        e = fm1_ms - t0;
        if (e > BOOT_FADE_MS)
            e = BOOT_FADE_MS;
        boot_draw(256u * e / BOOT_FADE_MS);
        platform_poll();                          /* watchdog, USB, MASTER knob: the ISR is live here */
    } while (e < BOOT_FADE_MS);                   /* the last frame is drawn at exactly 256 */
}

static void boot_voice_play(void)
{
    boot_voice_t v;
    uint32_t t0, zeros = 0;
    const uint32_t limit = POLI_VOICE_N * 1000u / POLI_VOICE_RATE + 500u;
    int32_t m = master_q12;                       /* MASTER as the fade left it; not re-read for the 2 s */
    boot_voice_init(&v);
    fm1_irq_off();
    fm1_irq_mask(FM1_IRQ_ALNK0);                  /* the synth stops rendering; the DMA keeps running */
    fm1_irq_on();
    t0 = fm1_ms;
    while (zeros < 2u) {
        uint8_t p;
        fm1_wdt_feed();
        if (fm1_ms - t0 > limit) {
            BOOT_FLAG(boot_timeout);
            break;
        }
        p = fm1_audio_pending();
        fm1_audio_ack_aux(p);
        if (p & FM1_AUDIO_HALF) {
            zeros += (uint32_t)boot_fill(&abuf[fm1_audio_free_half() * HALF_WORDS], HALF_FRAMES, &v, m);
            fm1_audio_ack_half();
            BOOT_COUNT(boot_halves);
        }
    }
    fm1_irq_off();
    fm1_irq_unmask(FM1_IRQ_ALNK0);           /* the synth again; ICFG only, vector already set */
    fm1_irq_on();
}

static int boot_lerp(int a, int b, uint32_t num, uint32_t den)
{
    if (den == 0u || num >= den)
        return b;
    return a + (int)(((int32_t)(b - a) * (int32_t)num) / (int32_t)den);
}

static void boot_sting_cut(uint32_t e)
{
    int p;
    if (e < BOOT_SWEEP_UP_MS)
        p = boot_lerp(BOOT_CUT_START, BOOT_CUT_PEAK, e, BOOT_SWEEP_UP_MS);
    else if (e < BOOT_SWEEP_UP_MS + BOOT_SWEEP_DOWN_MS)
        p = boot_lerp(BOOT_CUT_PEAK, BOOT_CUT_HOLD, e - BOOT_SWEEP_UP_MS, BOOT_SWEEP_DOWN_MS);
    else
        p = BOOT_CUT_HOLD;
    poli_cut = poli_cut_of_knob(p);
}

static void boot_splash_draw(void)
{
    uint16_t pal[POLI_SPLASH_NCOL];
    uint32_t ci;
    int origin, y, x;
    for (ci = 0; ci < (uint32_t)POLI_SPLASH_NCOL; ci++)
        pal[ci] = swap16(POLI_SPLASH_PAL[ci]);
    for (origin = 0; origin < 240; origin += BOOT_STRIP_H) {
        cv_begin(240, BOOT_STRIP_H, C_BLACK);
        for (y = 0; y < BOOT_STRIP_H; y++) {
            const uint8_t *row = &POLI_SPLASH_IDX[(uint32_t)(origin + y) * (uint32_t)POLI_SPLASH_W];
            uint16_t *dst = &cv_px[(uint32_t)y * 240u];
            for (x = 0; x < 240; x++)
                dst[x] = pal[row[x]];
        }
        cv_blit(0, (uint32_t)origin);
    }
    BOOT_COUNT(boot_splash_frames);
}

static int boot_splash_want_skip(void)
{
#ifdef POLI_BOOT_TEST
    extern uint8_t test_skip_now;
    return boot_skip_req || test_skip_now;
#else
    uint32_t rel = 0;
    if (fm1_in.notes || fm1_in.buttons)
        return 1;
    if (fm1_input_edges(&rel) || rel)
        return 1;
    return 0;
#endif
}

/* Photograph for 2 s, ISR live (the synth plays the sting). Watchdog is fed by platform_poll.
 * The user's loaded slot is restored before return. A new key or button press ends it early. */
static void boot_splash_run(void)
{
    uint32_t t0, e, rel;
    uint8_t released = 0;
    (void)fm1_input_edges(&rel);                  /* presses during the first load screen do not skip the splash */
    boot_splash_draw();
    poli_preset_boot_sting();                     /* DARK 65 Rough Reese; loaded slot / last-save unchanged */
    polivoks_set_output(32768);                   /* sting at full output (preset stores 74); restored after */
    boot_sting_cut(0);
    polivoks_midi(0x90, BOOT_STING_NOTE, BOOT_STING_VEL);
    t0 = fm1_ms;
    do {
        e = fm1_ms - t0;
        if (e > BOOT_SPLASH_MS)
            e = BOOT_SPLASH_MS;
        boot_sting_cut(e);
        if (!released && e >= BOOT_NOTE_OFF_MS) {
            polivoks_midi(0x80, BOOT_STING_NOTE, 0);
            released = 1u;
        }
        if (boot_splash_want_skip()) {
            BOOT_FLAG(boot_splash_skipped);
            if (!released) {
                polivoks_midi(0x80, BOOT_STING_NOTE, 0);
                released = 1u;
            }
            break;
        }
        platform_poll();                          /* watchdog, USB, MASTER; the audio ISR stays unmasked */
    } while (e < BOOT_SPLASH_MS);
    if (!released)
        polivoks_midi(0x80, BOOT_STING_NOTE, 0);
#ifdef POLI_BOOT_TEST
    boot_splash_ms = fm1_ms - t0;
#endif
    poli_preset_boot_restore();
}

static void boot_run(void)
{
    uint32_t rel;
    boot_fade_in();
    boot_voice_play();
    boot_splash_run();                            /* 2 s photograph + sting; IRQ already unmasked */
    (void)fm1_input_edges(&rel);                  /* presses and turns during the load screen do nothing afterwards */
    for (rel = 0; rel < 7u; rel++)
        (void)fm1_enc_take(rel);
}
