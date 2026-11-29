/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3d: the EXTRAS ARPEGGIO on the shared 24 ppqn grid. Every arp step sits on tick % RATE == 0 (the sequencer's rule),
 * PLAY / MIDI Start start it again on beat 1 in every mode, Stop does not move it, the first key waits for the grid
 * (up to one 16th; slower rates sound at once), a key let go before its step still sounds, and the arp's onsets are
 * the sequencer's onsets (ticks and ms, swing included). Internal clock and external F8 / Start / Stop / Continue.
 * Host only. The same file runs for the FM-1 and (smk37/host) the Elite. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"

#define MAXEV 8000
typedef struct { uint32_t ms, tn, tot; int run, note, key; } ev_t;
static ev_t ev[MAXEV];
static int nev, in_key;
static uint32_t now_ms;
static uint32_t hm_tn(void); static uint32_t hm_tot(void); static int hm_run(void);
static void hm_midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    if ((st & 0xF0u) == 0x90u && d2 && nev < MAXEV) {
        ev_t *e = &ev[nev++];
        e->ms = now_ms; e->tn = hm_tn(); e->tot = hm_tot(); e->run = hm_run(); e->note = d1; e->key = in_key;
    }
    polivoks_midi(st, d1, d2);
}
#define polivoks_midi hm_midi
#include "poli_nav.c"
static uint32_t hm_tn(void) { return xt.tick_n; }
static uint32_t hm_tot(void) { return xt.ticks_total; }
static int hm_run(void) { return xt.run; }

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
enum { ARPN = 72, ARPN2 = 76, SEQN = 48 };
static const int RCLK[7] = { 24, 16, 12, 8, 6, 4, 3 };
static void tick1(void) { now_ms++; xtra_tick(now_ms); }
static void run_ms(uint32_t ms) { uint32_t e = now_ms + ms; while (now_ms < e) tick1(); }
static void rt(uint8_t st) { poli_nav_tick_ms(now_ms); xtra_rt(st, now_ms); poli_nav_midi(st, 0, 0); }
static void setk(int w, int i, int v) { xtra_knob(w, i, v - xtra_get(w, i)); }
static void reset(int bpm, int rate)
{
    poli_nav_init(); xtra_init(); polivoks_init();
    now_ms = 0; nev = 0; in_key = 0;
    xtra_set_c2(3, 0);
    setk(0, 0, 0); setk(0, 1, rate); setk(0, 2, 1); setk(0, 3, 10);
    setk(1, 0, bpm); setk(1, 2, rate); setk(7, 0, 50);
}
static void key_down(int n) { in_key = 1; (void)xtra_midi(0x90u, (uint8_t)n, 100, now_ms); in_key = 0; }
static void key_up(int n)   { in_key = 1; (void)xtra_midi(0x80u, (uint8_t)n, 0, now_ms); in_key = 0; }
static void seq_fill(void) { int i; for (i = 0; i < 16; i++) xtra_set_seq_note(i, SEQN); setk(1, 1, 16); }
static void ext_clocks(int bpm, int n0, int n, uint32_t t0)
{
    int i;
    for (i = n0; i < n0 + n; i++) {
        uint32_t t = t0 + (uint32_t)((i * 2500) / bpm);
        while (now_ms < t) tick1();
        rt(0xF8u); xtra_tick(now_ms);
    }
}
/* off-grid count: note-ons made inside a clock (not by a key press) while running whose tick % rc != 0 */
static int count_on(int note, int only_run) { int i, n = 0; for (i = 0; i < nev; i++) if (ev[i].note == note && !ev[i].key && (!only_run || ev[i].run)) n++; return n; }
static int off_grid(int note, int rc, int from) { int i, n = 0; for (i = from; i < nev; i++) if (ev[i].note == note && !ev[i].key && ev[i].run && ev[i].tn % (uint32_t)rc) n++; return n; }
static int first_ev(int note, int from) { int i; for (i = from; i < nev; i++) if (ev[i].note == note) return i; return -1; }

int main(void)
{
    char d[200];
    int bpms[3] = { 90, 126, 174 }, bi, r, k, f, n0, n1, i;
    fail = npass = 0;

    /* ---- 1. PLAY running, key at swept moments: every grid onset on tick % RATE == 0, all seven RATEs, three tempos */
    {
        int runs = 0, onsets = 0, offs = 0;
        for (bi = 0; bi < 3; bi++)
            for (r = 0; r < 7; r++)
                for (k = 0; k < 2 * RCLK[r] * 25; k += 9) {
                    reset(bpms[bi], r); xtra_toggle(0); xtra_toggle(2); xtra_transport(1);
                    run_ms((uint32_t)k); key_down(ARPN); run_ms(1500);
                    runs++; onsets += count_on(ARPN, 1); offs += off_grid(ARPN, RCLK[r], 0);
                }
        snprintf(d, sizeof d, "%d runs, %d onsets, %d off the tick %% RATE grid", runs, onsets, offs);
        expect("internal_running_grid", runs > 300 && onsets > 5000 && offs == 0, d);
    }
    /* ---- 2. the first key: 1/16 waits for its step (never longer than 6 clocks); 1/4 sounds at once, then the grid */
    {
        int lat_max = 0, imm16 = 0, imm4 = 0, runs = 0, grid_ok = 1;
        for (k = 0; k < 400; k += 3) {
            uint32_t t; reset(120, 4); xtra_toggle(0); run_ms(300 + (uint32_t)k); t = now_ms; key_down(ARPN); run_ms(1200);
            f = first_ev(ARPN, 0); runs++;
            if (f < 0) { grid_ok = 0; continue; }
            if ((int)(ev[f].ms - t) > lat_max) lat_max = (int)(ev[f].ms - t);
            if (ev[f].key) imm16++;
            for (i = f + 1; i < nev; i++) if (ev[i].note == ARPN && (int)(ev[i].tot - ev[i - 1].tot) != 6 && !ev[i].key) grid_ok = 0;
        }
        snprintf(d, sizeof d, "120 BPM stopped: latency max %d ms (a 16th is 125), immediate %d of %d, spacing 6 ticks %s", lat_max, imm16, runs, grid_ok ? "always" : "NOT always");
        expect("stopped_first_key_1_16_waits", grid_ok && lat_max <= 150 && imm16 == 0, d);
        for (k = 0; k < 600; k += 3) {
            reset(120, 0); xtra_toggle(0); run_ms(300 + (uint32_t)k); key_down(ARPN); run_ms(100);
            f = first_ev(ARPN, 0); if (f >= 0 && ev[f].key) imm4++;
        }
        expect("stopped_first_key_1_4_pickup", imm4 > 0 && imm4 < 200, "a slow rate (1/4): the first note sounds at once when the next step is over one 16th away");
        reset(120, 0); xtra_toggle(0); run_ms(300 + 130); key_down(ARPN); run_ms(3000);
        { int a = -1, same = 1; for (i = 0; i < nev; i++) if (ev[i].note == ARPN && !ev[i].key) { int m = (int)((ev[i].tot - 1u) % 24u); if (a < 0) a = m; else if (m != a) same = 0; }
          expect("pickup_then_grid_1_4", same && count_on(ARPN, 0) >= 3, "after the immediate first note every 1/4 step sits on one 24-tick grid"); }
    }
    /* ---- 3. keys held while stopped, then PLAY: beat 1, then the grid */
    {
        int runs = 0, b1 = 0, offs = 0, onsets = 0;
        for (bi = 0; bi < 3; bi++)
            for (r = 0; r < 7; r += 2)
                for (k = 0; k < 2 * RCLK[r] * 25; k += 11) {
                    int fe;
                    reset(bpms[bi], r); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); run_ms(300 + (uint32_t)k);
                    fe = nev; xtra_transport(1); run_ms(1500);
                    f = first_ev(ARPN, fe); runs++;
                    if (f >= 0 && ev[f].run && ev[f].tn == 0) b1++;
                    onsets += count_on(ARPN, 1); offs += off_grid(ARPN, RCLK[r], fe);
                }
        snprintf(d, sizeof d, "%d runs: first arp note after PLAY on tick 0 in %d, off-grid onsets %d", runs, b1, offs);
        expect("play_snaps_to_beat_1", runs > 100 && b1 == runs && offs == 0, d);
    }
    /* ---- 4. PLAY restarts the arp pattern: two keys, UP, the first note after PLAY is the lower one, in UP / DOWN / UP-DN / ORDER */
    {
        int m, good = 0, tot = 0;
        for (m = 0; m < 5; m++) {
            if (m == 3) continue;
            reset(126, 4); setk(0, 0, m); xtra_toggle(0); xtra_toggle(2);
            key_down(ARPN); key_down(ARPN2); run_ms(700);
            { int fe = nev; xtra_transport(1); run_ms(400); f = first_ev(ARPN, fe); { int g = first_ev(ARPN2, fe); int want_low = (m == 0 || m == 2 || m == 4); int first_is_low = f >= 0 && (g < 0 || f < g);
              tot++; if (want_low ? first_is_low : (g >= 0 && (f < 0 || g < f))) good++; } }
        }
        snprintf(d, sizeof d, "%d of %d modes start their pattern again at PLAY", good, tot);
        expect("play_restarts_pattern", good == tot, d);
    }
    /* ---- 5. Stop does not move the arp: spacing of its onsets across the Stop stays one RATE step */
    {
        int runs = 0, bad = 0;
        for (bi = 0; bi < 3; bi++)
            for (r = 0; r < 7; r += 3)
                for (k = 0; k < 2 * RCLK[r] * 25; k += 13) {
                    int prev = -1;
                    reset(bpms[bi], r); xtra_toggle(0); xtra_toggle(2); xtra_transport(1); key_down(ARPN);
                    run_ms(900 + (uint32_t)k); xtra_transport(0); run_ms(1500); runs++;
                    for (i = 0; i < nev; i++) if (ev[i].note == ARPN && !ev[i].key) { if (prev >= 0 && (int)(ev[i].tot - ev[prev].tot) != RCLK[r]) bad++; prev = i; }
                }
        snprintf(d, sizeof d, "%d runs, %d irregular gaps across PLAY -> STOP", runs, bad);
        expect("stop_does_not_move_arp", runs > 40 && bad == 0, d);
    }
    /* ---- 6. external clock: Start, Stop, Continue; the TEMPO knob wrong on purpose */
    {
        int runs = 0, b1 = 0, offs = 0, onsets = 0, coffs = 0, conts = 0, stop_ok = 1;
        for (bi = 0; bi < 3; bi++)
            for (r = 0; r < 7; r += 2)
                for (k = 0; k < 2 * RCLK[r] * 25; k += 23) {
                    int fe, c0;
                    reset(100, r); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); run_ms(40 + (uint32_t)k);
                    rt(0xFAu); fe = nev; ext_clocks(bpms[bi], 0, 24 * 6, now_ms);
                    f = first_ev(ARPN, fe); runs++;
                    if (f >= 0 && ev[f].run && ev[f].tn == 0) b1++;
                    onsets += count_on(ARPN, 1); offs += off_grid(ARPN, RCLK[r], fe);
                    rt(0xFCu); ext_clocks(bpms[bi], 0, 30, now_ms);
                    if (xtra_running()) stop_ok = 0;
                    c0 = nev; rt(0xFBu); ext_clocks(bpms[bi], 0, 24 * 3, now_ms);
                    for (i = c0; i < nev; i++) if (ev[i].note == ARPN && !ev[i].key && ev[i].run) conts++;
                    coffs += off_grid(ARPN, RCLK[r], c0);
                }
        snprintf(d, sizeof d, "%d runs: Start -> tick 0 in %d, off-grid %d of %d; Continue: off-grid %d of %d; Stop stops the transport: %s",
                 runs, b1, offs, onsets, coffs, conts, stop_ok ? "yes" : "NO");
        expect("external_start_stop_continue", runs > 50 && b1 == runs && offs == 0 && coffs == 0 && conts > 100 && stop_ok, d);
    }
    /* ---- 7. arp onsets == sequencer onsets on one clock (ticks and ms), internal and external, swing 50 and 60 */
    {
        int cases = 0, allsame = 1;
        int ext, sw;
        for (ext = 0; ext < 2; ext++)
            for (sw = 50; sw <= 60; sw += 10)
                for (bi = 0; bi < 3; bi++)
                    for (r = 0; r < 7; r++) {
                        if (sw != 50 && r != 4) continue;          /* swing: 1/16 only (the sequencer also swings 1/32; the arp never did) */
                        int la[600], ls[600], ta[600], ts[600], na = 0, ns = 0, n, j;
                        reset(bpms[bi], r); setk(7, 0, sw); seq_fill(); xtra_toggle(1); xtra_toggle(2);
                        if (ext) { rt(0xFAu); ext_clocks(bpms[bi], 0, 24 * 6, now_ms); } else { xtra_transport(1); run_ms((uint32_t)(6 * 60000 / bpms[bi])); }
                        for (j = 0; j < nev; j++) if (ev[j].note == SEQN && ev[j].run && ns < 600) { ls[ns] = (int)ev[j].ms; ts[ns++] = (int)ev[j].tn; }
                        reset(bpms[bi], r); setk(7, 0, sw); xtra_toggle(0); xtra_toggle(2); key_down(ARPN);
                        if (ext) { rt(0xFAu); ext_clocks(bpms[bi], 0, 24 * 6, now_ms); } else { xtra_transport(1); run_ms((uint32_t)(6 * 60000 / bpms[bi])); }
                        for (j = 0; j < nev; j++) if (ev[j].note == ARPN && ev[j].run && !ev[j].key && na < 600) { la[na] = (int)ev[j].ms; ta[na++] = (int)ev[j].tn; }
                        n = na < ns ? na : ns; cases++;
                        if (n < 6 || na - ns > 1 || ns - na > 1) allsame = 0;
                        for (j = 0; j < n - 1; j++) if (la[j] != ls[j] || ta[j] != ts[j]) allsame = 0;
                    }
        snprintf(d, sizeof d, "%d cases (int / F8; swing 50: 7 rates, swing 60: 1/16; 3 tempos): identical onset ticks and ms: %s", cases, allsame ? "yes" : "NO");
        expect("arp_equals_sequencer", allsame && cases == 2 * 3 * (7 + 1), d);
    }
    /* ---- 8. arp 1/16 vs the drum 16ths: same ticks */
    {
        int offs = 0, n = 0;
        reset(126, 4); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); xtra_transport(1);
        run_ms(8000);
        for (i = 0; i < nev; i++) if (ev[i].note == ARPN && !ev[i].key && ev[i].run) { n++; if (ev[i].tn % 6u) offs++; }
        snprintf(d, sizeof d, "%d arp onsets at 126 BPM 1/16, %d not on a drum 16th (tick %% 6)", n, offs);
        expect("arp_on_drum_16th", n > 50 && offs == 0, d);
    }
    /* ---- 9. FROM SEQ with no key held starts on beat 1, and wander stays on the grid */
    {
        int fe, offs;
        reset(126, 4); seq_fill(); setk(0, 0, 6); xtra_toggle(0); xtra_toggle(2); fe = nev; xtra_transport(1); run_ms(1500);
        f = first_ev(SEQN, fe);
        expect("from_seq_beat_1", f >= 0 && ev[f].run && ev[f].tn == 0, "FROM SEQ, no key: first note on tick 0");
        reset(126, 4); setk(0, 0, 5); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); key_down(ARPN2); run_ms(300); fe = nev; xtra_transport(1); run_ms(4000);
        offs = off_grid(ARPN, 6, fe) + off_grid(ARPN2, 6, fe);
        f = first_ev(ARPN, fe); { int g = first_ev(ARPN2, fe); if (g >= 0 && (f < 0 || g < f)) f = g; }
        snprintf(d, sizeof d, "WANDER: first note after PLAY on tick %d, off-grid onsets %d", f >= 0 ? (int)ev[f].tn : -1, offs);
        expect("wander_on_grid", f >= 0 && ev[f].tn == 0 && offs == 0, d);
    }
    /* ---- 10. a key let go before its step still sounds (HOLD off); with HOLD on it plays on, grid-locked */
    {
        int sounded = 0, runs = 0;
        for (k = 0; k < 150; k += 5) {
            reset(120, 4); xtra_toggle(0); xtra_hold_toggle(0);            /* HOLD off */
            run_ms(300 + (uint32_t)k); key_down(ARPN); run_ms(3); key_up(ARPN); run_ms(600);
            runs++; if (count_on(ARPN, 0) + (first_ev(ARPN, 0) >= 0 && ev[first_ev(ARPN, 0)].key ? 1 : 0) >= 1) sounded++;
        }
        snprintf(d, sizeof d, "HOLD off, 3 ms tap at %d phases: the note sounded in %d", runs, sounded);
        expect("quick_tap_still_sounds", sounded == runs, d);
        reset(120, 4); xtra_toggle(0); run_ms(300); key_down(ARPN); key_up(ARPN); run_ms(2000);
        n0 = count_on(ARPN, 0); n1 = off_grid(ARPN, 6, 0);
        snprintf(d, sizeof d, "HOLD on (default), key let go: %d notes in 2 s, still stepping", n0);
        expect("hold_on_keeps_stepping", n0 >= 12 && n1 == 0 && xtra_held_n() == 1, d);
    }
    /* ---- 11. HOLD and MIDI Stop unchanged: MIDI Stop lets a latched chord go */
    {
        reset(126, 4); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); key_up(ARPN); rt(0xFAu); ext_clocks(126, 0, 48, now_ms); rt(0xFCu);
        expect("hold_midi_stop_unlatches", xtra_held_n() == 0 && xtra_hold() == 1, "HOLD on, key let go, MIDI Stop: the latched note goes");
    }
    /* ---- 12. no clock, no drift: knob tempo with a 500 ms F8 gap falls back to the internal clock on the same grid */
    {
        int offs, fe;
        reset(100, 4); xtra_toggle(0); xtra_toggle(2); key_down(ARPN); rt(0xFAu); ext_clocks(126, 0, 48, now_ms);
        run_ms(900);                                                     /* the F8s stop: after 500 ms the internal clock takes over */
        fe = nev; run_ms(1500);
        offs = off_grid(ARPN, 6, 0);
        snprintf(d, sizeof d, "%d arp onsets after the clock stopped, %d off the grid over the whole run (internal fallback)", count_on(ARPN, 1) - 0, offs);
        expect("clock_loss_stays_on_grid", fe > 0 && offs == 0, d);
    }
    printf("HOST-ARPSYNC %s %d PASS %d FAIL\n", fail ? "FAIL" : "PASS", npass, fail);
    return fail ? 1 : 0;
}
