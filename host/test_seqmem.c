/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3h host checks: the last sequence (64 steps, STEPS, BPM, RATE, GATE) and the USER drum pattern are kept in flash
 * (two sectors written in turn) and restored at boot. A host model of the two sectors with the platform's header
 * (magic, length, CRC; header written last) and power cuts. Host only; not firmware. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#define SIM_MAGIC 0x564F4C54u
static uint8_t simf[2][4096];
static long sim_writes[2], sim_ops, sim_cut_at = -1;
static int sim_dead;
static uint32_t sim_crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu, k;
    while (n--) { c ^= *p++; for (k = 0; k < 8u; k++) c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1; }
    return ~c;
}
static int sim_step(void) { if (sim_dead) return 0; if (sim_cut_at >= 0 && sim_ops >= sim_cut_at) { sim_dead = 1; return 0; } sim_ops++; return 1; }
static void sim_reset(void) { memset(simf, 0xFF, sizeof simf); memset(sim_writes, 0, sizeof sim_writes); sim_ops = 0; sim_cut_at = -1; sim_dead = 0; }
#define PV_SEQSTORE 1
static int pv_seq_load(int ab, void *p, uint32_t n)   /* exact length, magic and CRC, as platform.c area_load */
{
    uint32_t h[3];
    memcpy(h, simf[ab], 12);
    if (h[0] != SIM_MAGIC || h[1] != n || sim_crc(simf[ab] + 12, n) != h[2]) return -1;
    memcpy(p, simf[ab] + 12, n);
    return 0;
}
static int pv_seq_save(int ab, const void *p, uint32_t n)   /* erase, bytes, header last (area_save) */
{
    uint32_t h[3] = { SIM_MAGIC, n, sim_crc((const uint8_t *)p, n) };
    sim_writes[ab]++;
    if (!sim_step()) return -1;
    memset(simf[ab], 0xFF, 4096);
    if (!sim_step()) { memcpy(simf[ab] + 12, p, n / 2); return -1; }
    memcpy(simf[ab] + 12, p, n);
    if (!sim_step()) return -1;
    memcpy(simf[ab], h, 12);
    return 0;
}
#include "poli_preset.c"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
static uint32_t now;
static void tick_for(uint32_t ms) { uint32_t end = now + ms; while (now < end) { now += 10; poli_preset_tick(now); } }
static long writes(void) { return sim_writes[0] + sim_writes[1]; }
static void boot(void) { poli_nav_init(); poli_preset_init(now); }
/* a programmed sequence and drum pattern, as a user would leave them */
static void program(int variant)
{
    int i;
    for (i = 0; i < XT_SEQ_N; i++) xtra_set_seq_note(i, (i % 5 == 3) ? -1 : 36 + ((i * 7 + variant) % 30));
    xt.k[XW_SEQ][0] = (int16_t)(97 + variant);   /* BPM */
    xt.k[XW_SEQ][1] = 23;                        /* STEPS */
    xt.k[XW_SEQ][2] = 2;                         /* RATE */
    xt.k[XW_SEQ][3] = 13;                        /* GATE */
    for (i = 0; i < 17; i++) xt.user.l[i] = (uint16_t)(0x1111u * (unsigned)(i + 1) + (unsigned)variant);
    xt.user.roll = 0x0000C030u; xt.user.bell[0] = 0x12345678u; xt.user.bell[1] = 0x9ABCDEF0u; xt.user.kit = 1;
    for (i = 0; i < 17; i++) xt.chance[i] = 0x55AA0000u ^ (uint32_t)(i * 3 + variant);
    xt.user_style = 2;
}
static int same_as(const uint8_t *img) { uint8_t b[XT_SQ_BLOB]; xtra_seqdrum_export(b, sizeof b); return memcmp(b, img, sizeof b) == 0; }

int main(void)
{
    uint8_t want[XT_SQ_BLOB], def[XT_SQ_BLOB], b[XT_SQ_BLOB];
    char d[300];
    long w0;
    sim_reset();
    /* ---- first boot: empty flash = the built-in sequence and pattern 1, nothing written */
    boot(); xtra_seqdrum_export(def, sizeof def);
    tick_for(10000);
    expect("first_boot_defaults", pv_sq_booted == -1 && writes() == 0 && xtra_seq_note(0) == 41 && xt.k[XW_SEQ][1] == 16,
           "empty flash: the built-in 16-step sequence, no write while nothing changed");
    /* ---- the image round trip */
    program(0); xtra_seqdrum_export(want, sizeof want);
    xtra_init(); xtra_seqdrum_import(want, sizeof want);
    expect("image_round_trip", same_as(want) && xtra_seqdrum_export(b, sizeof b) == 192 && xt.seq[3] == 255u,
           "192-byte image: 64 steps (rests kept), STEPS 23, BPM, RATE, GATE, USER lanes, roll, bells, kit, chance, style");
    /* ---- trigger: 3 s after the last change, once */
    boot(); program(0); w0 = writes();
    tick_for(2500);
    {
        long a = writes() - w0;
        tick_for(1000);
        long bb = writes() - w0;
        tick_for(20000);
        sprintf(d, "writes after 2.5 s: %ld, after 3.5 s: %ld, after 23.5 s: %ld (want 0, 1, 1)", a, bb, writes() - w0);
        expect("debounce_3s_once", a == 0 && bb == 1 && writes() - w0 == 1, d);
    }
    /* ---- edits keep pushing the write back; one write per settled change */
    w0 = writes();
    {
        int i;
        for (i = 0; i < 20; i++) { xtra_set_seq_note(i, 60 + i); tick_for(1000); }
        tick_for(5000);
        sprintf(d, "20 edits 1 s apart then 5 s idle: %ld write(s) (want 1)", writes() - w0);
        expect("wear_one_write_per_burst", writes() - w0 == 1, d);
    }
    /* ---- power off and on: the last sequence and pattern come back */
    xtra_seqdrum_export(want, sizeof want);
    boot();
    expect("restore_on_boot", pv_sq_booted == 1 && same_as(want) && xtra_seq_note(5) == 65, "after a reboot the image matches the last stored one");
    /* ---- never while the transport runs or REC is on, or a note sounds */
    w0 = writes();
    xtra_set_seq_note(0, 50); xt.run = 1; tick_for(10000);
    {
        long r = writes() - w0;
        xt.run = 0; tick_for(2000);
        long s1 = writes() - w0;
        tick_for(1500);
        sprintf(d, "running 10 s: %ld writes; 2 s after STOP: %ld; 3.5 s after STOP: %ld (want 0, 0, 1)", r, s1, writes() - w0);
        expect("not_while_playing", r == 0 && s1 == 0 && writes() - w0 == 1, d);
    }
    w0 = writes();
    xtra_set_seq_note(1, 51); xt.rec = 1; tick_for(8000);
    { long r = writes() - w0; xt.rec = 0; tick_for(3500); sprintf(d, "REC on 8 s: %ld; after REC off: %ld (want 0, 1)", r, writes() - w0);
      expect("not_while_recording", r == 0 && writes() - w0 == 1, d); }
    w0 = writes();
    xtra_set_seq_note(2, 52); polivoks_midi(0x90, 60, 100); tick_for(8000);
    { long r = writes() - w0; polivoks_midi(0x80, 60, 0);
      { int32_t buf2[512]; int k; for (k = 0; k < 400; k++) { memset(buf2, 0, sizeof buf2); polivoks_render(buf2, 256); } }
      tick_for(3500);
      sprintf(d, "a held note 8 s: %ld; after release and the amp tail: %ld (want 0, 1)", r, writes() - w0);
      expect("not_while_sounding", r == 0 && writes() - w0 == 1, d); }
    /* ---- A/B: writes alternate; a cut write keeps the previous image */
    {
        long a0 = sim_writes[0], b0 = sim_writes[1];
        xtra_set_seq_note(7, 70); tick_for(3500);
        xtra_set_seq_note(8, 71); tick_for(3500);
        sprintf(d, "two changes: sector A +%ld, B +%ld (want 1 and 1)", sim_writes[0] - a0, sim_writes[1] - b0);
        expect("ab_alternate", sim_writes[0] - a0 == 1 && sim_writes[1] - b0 == 1, d);
    }
    xtra_seqdrum_export(want, sizeof want);
    {
        int cut, ok = 1;
        for (cut = 0; cut < 3; cut++) {
            sim_ops = 0; sim_cut_at = cut; sim_dead = 0;
            xtra_set_seq_note(9, 72 + cut); tick_for(3500);
            sim_cut_at = -1; sim_dead = 0;
            boot();
            if (!same_as(want) || pv_sq_booted != 1) ok = 0;
        }
        expect("power_cut_keeps_previous", ok, "power cut before the erase, mid-bytes, before the header: the boot loads the previous image");
    }
    /* ---- corrupt or foreign data: safe defaults, nothing half-loaded */
    {
        int ok = 1;
        sim_reset(); memset(simf, 0xFF, sizeof simf);
        boot(); program(3); tick_for(3500);                      /* one good image in A */
        simf[0][12 + 4 + 20] ^= 0x40;                            /* a flipped bit: CRC fails */
        boot(); if (pv_sq_booted != -1 || !same_as(def)) ok = 0;
        expect("bad_crc_defaults", ok, "a flipped bit in the only image: CRC fails, the built-in sequence and pattern 1");
        ok = 1;
        {   /* right CRC, wrong version / out-of-range STEPS / a note 200: rejected whole */
            static const int OFF[3] = { 4, 5, 12 + 10 };
            static const uint8_t VAL[3] = { 2, 0, 200 };
            int t;
            for (t = 0; t < 3; t++) {
                uint8_t rec[PV_SQ_REC]; uint32_t h[3];
                program(3); rec[0] = 1; rec[1] = rec[2] = rec[3] = 0; xtra_seqdrum_export(rec + 4, XT_SQ_BLOB);
                rec[4 + OFF[t]] = VAL[t];
                h[0] = SIM_MAGIC; h[1] = PV_SQ_REC; h[2] = sim_crc(rec, PV_SQ_REC);
                memset(simf, 0xFF, sizeof simf); memcpy(simf[0], h, 12); memcpy(simf[0] + 12, rec, PV_SQ_REC);
                boot();
                if (pv_sq_booted != -1 || !same_as(def)) ok = 0;
            }
        }
        expect("bad_fields_defaults", ok, "version 2, STEPS 0, a note 200 (valid CRC): rejected whole, defaults");
        {
            uint32_t h[3] = { SIM_MAGIC, 100u, 0 };    /* another length (an older or foreign blob) */
            memset(simf, 0xFF, sizeof simf); memcpy(simf[1], h, 12);
            boot();
            expect("foreign_length_defaults", pv_sq_booted == -1 && same_as(def), "a blob of another length: not read, defaults");
        }
    }
    /* ---- the newer of two good sectors wins */
    {
        sim_reset(); boot();
        program(1); tick_for(3500);
        program(2); tick_for(3500);
        xtra_seqdrum_export(want, sizeof want);
        boot();
        expect("newer_wins", same_as(want) && xt.k[XW_SEQ][0] == 99, "two images: the later one (BPM 99) is loaded");
    }
    printf("HOST-SEQMEM %s %d PASS %d FAIL  (image %d B, record %d B, sectors 2 x 4 KiB)\n", fail ? "FAIL" : "PASS", npass, fail,
           (int)XT_SQ_BLOB, (int)PV_SQ_REC);
    return fail ? 1 : 0;
}
