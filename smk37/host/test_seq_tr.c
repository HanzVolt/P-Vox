/* SPDX-License-Identifier: GPL-3.0-only */
/* SMK-37 Elite sequencer key-transpose host tests. Not the target. BOARD_SMK37=1.
 * Ports the FM-1 Drums12-Transpose rules onto xtra_keys_smk (37 keys, base 60). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"

static int fail;
static uint32_t now;

static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++;
}

static void fresh(void)
{
    now = 0;
    poli_nav_init();
}

static void ms_run(uint64_t keys, uint32_t ms)
{
    uint32_t i;
    for (i = 0; i < ms; i++) {
        now++;
        (void)xtra_keys_smk(keys, 0, polivoks_kb_oct(), now);
        xtra_tick(now);
    }
}

static int seq_lo(void)
{
    int i, lo = 255, steps = xtra_get(1, 1);
    for (i = 0; i < steps; i++) {
        int q = xtra_seq_note(i);
        if (q != 255 && q < lo) lo = q;
    }
    return lo;
}

static void seq_play(void)
{
    fresh();
    xtra_toggle(1);   /* SEQ on, default line lowest F2 = 41 */
    xtra_transport(1);
}

int main(void)
{
    uint8_t before[16];
    int i, ok, oct, k0, n1, n2, r;
    uint64_t keys_back;
    char d[160];
    fail = 0;

    seq_play();
    oct = polivoks_kb_oct();
    k0 = 60 + oct * 12;
    for (i = 0; i < 16; i++) before[i] = (uint8_t)xtra_seq_note(i);
    expect("default_lo", seq_lo() == 41 && xtra_transpose() == 0, "default line lowest F2 = 41, offset 0");
    ms_run(0, 300);

    /* key 3 = D#3 at octave 0: note 63, offset = 63 - 41 = 22 */
    keys_back = xtra_keys_smk((uint64_t)1u << 3, 0, oct, now);
    r = xtra_transpose();
    snprintf(d, sizeof d, "offset %d (key %d - 41); voice sees %llu", r, k0 + 3, (unsigned long long)keys_back);
    expect("key_transposes_not_played", keys_back == 0 && r == k0 + 3 - 41, d);

    ms_run((uint64_t)1u << 3, 50);
    ms_run(0, 400);
    expect("release_latches", xtra_transpose() == r, "offset stays after release");

    for (i = 0, ok = 1; i < 16; i++) ok &= xtra_seq_note(i) == before[i];
    expect("steps_unchanged", ok, "stored steps never rewritten");

    /* last pressed wins: key 5 then key 1 while 5 is still down */
    ms_run((uint64_t)1u << 5, 20);
    ms_run(((uint64_t)1u << 5) | ((uint64_t)1u << 1), 20);
    n1 = xtra_transpose();
    ms_run(0, 20);
    snprintf(d, sizeof d, "offset %d (key %d)", n1, k0 + 1);
    expect("last_key_wins", n1 == k0 + 1 - 41, d);

    /* two keys in one scan: the higher one wins (FM-1 countdown) */
    xtra_transport(0);
    xtra_transport(1);
    keys_back = xtra_keys_smk(((uint64_t)1u << 2) | ((uint64_t)1u << 8), 0, oct, ++now);
    n1 = xtra_transpose();
    snprintf(d, sizeof d, "same scan, higher key %d, offset %d", k0 + 8, n1);
    expect("same_scan_higher_wins", keys_back == 0 && n1 == k0 + 8 - 41, d);

    /* MIDI: same lowest-note math, note-off taken, offset kept */
    xtra_transport(0);
    xtra_transport(1);
    r = xtra_midi(0x90, 60, 100, now);
    n1 = xtra_transpose();
    n2 = xtra_midi(0x80, 60, 0, now);
    snprintf(d, sizeof d, "taken %d, offset %d, off taken %d", r, n1, n2);
    expect("midi_same_rule", r == 1 && n2 == 1 && n1 == 60 - 41 && xtra_transpose() == 19, d);

    /* REC still enters a step; offset kept, not applied as a transpose */
    xtra_midi(0x90, 43, 100, now); xtra_midi(0x80, 43, 0, now);
    n2 = xtra_transpose(); /* 43 - 41 = 2 */
    xtra_rec_toggle();
    r = xtra_midi(0x90, 50, 100, now); xtra_midi(0x80, 50, 0, now);
    n1 = xtra_seq_note(0);
    /* keybed REC while playing: writes, does not transpose */
    xtra_set_seq_note(1, 41);
    keys_back = xtra_keys_smk((uint64_t)1u << 12, 0, oct, ++now); /* C4 = 72 at oct 0 */
    expect("rec_midi_enters", r == 0 && n1 == 50 && xtra_transpose() == n2,
           "MIDI 50 written to step 1, offset kept");
    expect("rec_key_enters", xtra_seq_note(1) == k0 + 12 && keys_back == 0 && xtra_transpose() == n2,
           "key writes the next step, no new offset");
    xtra_rec_toggle();
    xtra_set_seq_note(0, 41);
    xtra_set_seq_note(1, 41);

    /* STOP clears; a key then plays the voice */
    xtra_transport(0);
    n1 = xtra_transpose();
    keys_back = xtra_keys_smk((uint64_t)1u << 2, 0, oct, ++now);
    (void)xtra_keys_smk(0, 0, oct, ++now);
    snprintf(d, sizeof d, "offset %d, keys back %llu", n1, (unsigned long long)keys_back);
    expect("stop_clears_and_plays", n1 == 0 && keys_back == ((uint64_t)1u << 2) && xtra_transpose() == 0, d);

    /* SEQ off / EXTRAS ARP on / panic */
    xtra_transport(1);
    xtra_midi(0x90, 48, 100, now); xtra_midi(0x80, 48, 0, now);
    n1 = xtra_transpose();
    xtra_toggle(1);
    n2 = xtra_transpose();
    expect("seq_off_clears", n1 == 7 && n2 == 0, "SEQ off resets offset");
    xtra_toggle(1);
    xtra_midi(0x90, 48, 100, now); xtra_midi(0x80, 48, 0, now);
    n1 = xtra_transpose();
    xtra_toggle(0);
    n2 = xtra_transpose();
    expect("arp_on_clears", n1 == 7 && n2 == 0 && !xtra_on(1), "EXTRAS ARP on resets and turns SEQ off");
    xtra_toggle(0);
    xtra_toggle(1);
    xtra_midi(0x90, 48, 100, now); xtra_midi(0x80, 48, 0, now);
    xtra_panic();
    expect("panic_clears", xtra_transpose() == 0, "panic");

    /* octave: OCT+ makes key 0 = C4 = 72, offset 72-41 = 31 */
    xtra_transport(0);
    xtra_transport(1);
    polivoks_set_kb_oct(1);
    keys_back = xtra_keys_smk((uint64_t)1u << 0, 0, polivoks_kb_oct(), ++now);
    n1 = xtra_transpose();
    snprintf(d, sizeof d, "oct +1, key 0 -> note %d, offset %d", 60 + 12, n1);
    expect("octave_shifts_target", keys_back == 0 && n1 == (60 + 12) - 41, d);
    polivoks_set_kb_oct(0);

    printf("%s  %d failed\n", fail ? "FAILED" : "ALL PASSED", fail);
    return fail ? 1 : 0;
}
