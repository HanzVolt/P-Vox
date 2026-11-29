/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3e (29 Nov 2026): during sequencer step record (REC on) the SELECT encoder moves the synth SEQ record cursor one
 * step per detent, both ways, wrapping within STEPS, and writes nothing (no note, no rest). Keys still write and
 * advance, SEQ (xtra_rest) still writes a rest and advances, REC still resets the cursor to 1, STEPS below the cursor
 * still resets it to 1. With REC off SELECT keeps its normal window walk. The SEQ window is kept up so the moved
 * cursor is on screen. Host only. The same file runs for the FM-1 and (smk37/host) the Elite. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
static uint32_t now_ms;
static uint8_t snap[XT_SEQ_N];
static void reset(void)
{
    int i;
    poli_nav_init();
    xtra_init();
    now_ms = 0;
    xtra_set_c2(3, 0);
    for (i = 0; i < XT_SEQ_N; i++) xtra_set_seq_note(i, (uint8_t)(36 + (i * 7) % 40));   /* a known pattern */
}
static void set(int w, int i, int v) { xtra_knob(w, i, v - xtra_get(w, i)); }
static void take(void) { int i; for (i = 0; i < XT_SEQ_N; i++) snap[i] = (uint8_t)xtra_seq_note(i); }
static int same_except(int s, int note)   /* every step equals the snapshot, except step s (= note); s < 0: none */
{
    int i;
    for (i = 0; i < XT_SEQ_N; i++) {
        int want = (i == s) ? note : snap[i];
        if (xtra_seq_note(i) != want) return 0;
    }
    return 1;
}
static void key(uint8_t n) { xtra_midi(0x90u, n, 100, now_ms); xtra_midi(0x80u, n, 0, now_ms); }
static void rec_on(void) { xtra_rec_toggle(); poli_nav_xtra_open(1); }   /* volt.c: REC = toggle + show SEQ */

int main(void)
{
    char d[200];
    int i, ok, c, n;
    uint32_t g;
    fail = npass = 0;

    /* ---- REC off: SELECT is the normal window walk (same result as poli_nav_select_turn), cursor and pattern kept */
    reset();
    take();
    poli_nav_xtra_open(1);
    poli_nav_select_enc(1);
    c = poli_nav_xtra();
    poli_nav_xtra_open(1);
    poli_nav_select_turn(1);
    expect("rec_off_walks_windows", c == poli_nav_xtra() && c != 1 && xtra_rec_cur() == 0 && same_except(-1, 0),
           "REC off: SELECT leaves SEQUENCER for the next window, as before; nothing written");
    reset();
    take();
    poli_nav_home();
    {
        poli_nav_view_t a, b;
        poli_nav_select_enc(-1); poli_nav_view(&a);
        poli_nav_home(); poli_nav_select_turn(-1); poli_nav_view(&b);
        expect("rec_off_section_walk", a.xtra == b.xtra && a.slot_kind[0] == b.slot_kind[0] && poli_nav_xtra() < 0 &&
               same_except(-1, 0), "REC off, synth pages: SELECT walks the section the same way as v1.3d");
    }
    xtra_rec_move(3);
    expect("move_needs_rec", xtra_rec_cur() == 0 && same_except(-1, 0), "the cursor move does nothing with REC off");

    /* ---- REC on: forward one step per detent, no write */
    reset();
    take();
    rec_on();
    g = xtra_gen();
    poli_nav_select_enc(1); poli_nav_select_enc(1); poli_nav_select_enc(1);
    snprintf(d, sizeof d, "3 detents right: cursor at step %d (want 4), window %d", xtra_rec_cur() + 1, poli_nav_xtra());
    expect("fwd_3", xtra_rec_cur() == 3 && poli_nav_xtra() == 1 && xtra_rec(), d);
    expect("fwd_no_write", same_except(-1, 0), "all 64 stored steps unchanged after the moves (no note, no rest)");
    expect("fwd_repaints", xtra_gen() != g, "the move bumps the change counter (the SEQ window repaints)");
    expect("fwd_silent", !poli_midi_on, "a move plays no note");

    /* ---- back, and the wrap within STEPS (16) */
    poli_nav_select_enc(-1);
    ok = xtra_rec_cur() == 2;
    for (i = 0; i < 3; i++) poli_nav_select_enc(-1);
    snprintf(d, sizeof d, "back 1 -> step %d; 3 more back from step 3 -> step %d (want 16)", ok ? 3 : -1, xtra_rec_cur() + 1);
    expect("back_and_wrap_down", ok && xtra_rec_cur() == 15, d);
    poli_nav_select_enc(1);
    snprintf(d, sizeof d, "one right from step 16 -> step %d (want 1)", xtra_rec_cur() + 1);
    expect("wrap_up", xtra_rec_cur() == 0, d);
    expect("wrap_no_write", same_except(-1, 0), "still nothing written");

    /* ---- several detents in one read (the encoder can report more than 1) */
    poli_nav_select_enc(5);
    c = xtra_rec_cur();
    poli_nav_select_enc(-37);                     /* 5 - 37 = -32 = 0 (mod 16) */
    snprintf(d, sizeof d, "+5 -> step %d; -37 -> step %d (want 6, 1)", c + 1, xtra_rec_cur() + 1);
    expect("multi_detent", c == 5 && xtra_rec_cur() == 0, d);

    /* ---- a key after a move writes at the moved step and advances; the others are untouched */
    poli_nav_select_enc(7);
    key(90);
    snprintf(d, sizeof d, "moved to step 8, key 90: step 8 = %d, cursor now step %d", xtra_seq_note(7), xtra_rec_cur() + 1);
    expect("key_writes_at_moved_step", xtra_seq_note(7) == 90 && xtra_rec_cur() == 8 && same_except(7, 90), d);

    /* ---- SEQ (rest) after a move writes the rest there and advances */
    take();
    poli_nav_select_enc(-6);                      /* step 9 -> step 3 */
    xtra_rest();
    snprintf(d, sizeof d, "moved to step 3, SEQ: step 3 = %d (rest 255), cursor now step %d", xtra_seq_note(2), xtra_rec_cur() + 1);
    expect("rest_writes_at_moved_step", xtra_seq_note(2) == 255 && xtra_rec_cur() == 3 && same_except(2, 255), d);

    /* ---- skip over steps to keep them: move past 4 steps, then key, then key */
    take();
    poli_nav_select_enc(4);                       /* step 4 -> step 8 */
    key(70); key(71);
    expect("skip_keeps_steps", same_except(-1, 0) == 0 && xtra_seq_note(7) == 70 && xtra_seq_note(8) == 71 &&
           xtra_seq_note(3) == snap[3] && xtra_seq_note(4) == snap[4] && xtra_seq_note(5) == snap[5] && xtra_seq_note(6) == snap[6],
           "steps 4..7 skipped are kept; steps 8 and 9 recorded");

    /* ---- STEPS below the moved cursor still sends it to step 1 */
    poli_nav_select_enc(3);                       /* step 10 -> step 13 */
    c = xtra_rec_cur();
    set(1, 1, 12);
    snprintf(d, sizeof d, "cursor step %d, STEPS 16 -> 12: cursor step %d (want 1)", c + 1, xtra_rec_cur() + 1);
    expect("steps_below_cursor", c == 12 && xtra_rec_cur() == 0, d);
    poli_nav_select_enc(-1);
    snprintf(d, sizeof d, "STEPS 12, one left from step 1 -> step %d (want 12)", xtra_rec_cur() + 1);
    expect("wrap_follows_steps", xtra_rec_cur() == 11, d);

    /* ---- REC off then on: cursor back to step 1 (unchanged) */
    poli_nav_select_enc(-3);
    xtra_rec_toggle();
    c = xtra_rec_cur();
    rec_on();
    expect("rec_toggle_resets", c == 0 && xtra_rec_cur() == 0 && xtra_rec(), "REC off resets, REC on starts at step 1");

    /* ---- STEPS 1: nowhere to go */
    reset(); take();
    set(1, 1, 1);
    rec_on();
    poli_nav_select_enc(1); ok = xtra_rec_cur() == 0;
    poli_nav_select_enc(-3);
    expect("steps_1", ok && xtra_rec_cur() == 0 && same_except(-1, 0), "STEPS 1: the cursor stays on step 1, nothing written");

    /* ---- STEPS 64: 64 detents right go all the way round, every step visited, nothing written */
    reset(); take();
    set(1, 1, 64);
    rec_on();
    ok = 1;
    for (i = 1; i <= 64; i++) { poli_nav_select_enc(1); if (xtra_rec_cur() != i % 64) ok = 0; }
    n = xtra_rec_cur();
    for (i = 1; i <= 64; i++) { poli_nav_select_enc(-1); if (xtra_rec_cur() != (64 - i) % 64) ok = 0; }
    snprintf(d, sizeof d, "64 right then 64 left: each detent one step, back at step %d", xtra_rec_cur() + 1);
    expect("steps_64_round", ok && n == 0 && xtra_rec_cur() == 0 && same_except(-1, 0), d);
    poli_nav_select_enc(-1);
    expect("steps_64_wrap", xtra_rec_cur() == 63, "STEPS 64: left from step 1 -> step 64");
    key(50);
    expect("steps_64_write_last", xtra_seq_note(63) == 50 && xtra_rec_cur() == 0, "key at step 64 writes it and wraps to 1");

    /* ---- REC on but another page shown (HOME): SELECT moves the cursor and brings SEQUENCER back */
    reset(); take();
    rec_on();
    poli_nav_home();
    c = poli_nav_xtra();
    poli_nav_select_enc(2);
    snprintf(d, sizeof d, "window before %d, after %d; cursor step %d", c, poli_nav_xtra(), xtra_rec_cur() + 1);
    expect("rec_shows_seq", c != 1 && poli_nav_xtra() == 1 && xtra_rec_cur() == 2 && same_except(-1, 0), d);
    {
        poli_nav_view_t v;
        poli_nav_view(&v);
        expect("view_is_seq", v.xtra == 1, "the view the screen draws from is the SEQUENCER window");
    }

    /* ---- the transport running does not change it */
    reset(); take();
    xtra_toggle(1); xtra_transport(1);
    for (i = 0; i < 300; i++) xtra_tick(++now_ms);
    rec_on();
    poli_nav_select_enc(5);
    for (i = 0; i < 300; i++) xtra_tick(++now_ms);
    expect("running_move", xtra_rec_cur() == 5 && same_except(-1, 0), "transport running: the move still writes nothing");
    xtra_transport(0);

#if BOARD_SMK37
    /* ---- Elite keybed: a key after a move records at the moved step */
    reset(); take();
    rec_on();
    poli_nav_select_enc(9);
    (void)xtra_keys_smk((uint64_t)1u << 12, 0, 0, now_ms); (void)xtra_keys_smk(0, 0, 0, now_ms);
    snprintf(d, sizeof d, "Elite key after 9 detents: step 10 = %d, cursor step %d", xtra_seq_note(9), xtra_rec_cur() + 1);
    expect("elite_keybed_after_move", xtra_seq_note(9) != snap[9] && xtra_seq_note(9) != 255 && xtra_rec_cur() == 10 &&
           same_except(9, xtra_seq_note(9)), d);
#endif
    printf("seqcursor: %d passed, %d failed\n", npass, fail);
    return fail ? 1 : 0;
}
