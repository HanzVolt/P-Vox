/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3h host checks: PITCH ENV (an added enhancement; the original Polivoks has no envelope-to-pitch routing).
 * Off = bit-identical, start offset, decay law, both generators and the SUB, retrigger / legato, glide safety,
 * no zipper (per-sample ramp), no phase wrap, CC and preset-byte storage, UI slots. Host only; not firmware. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#define TAPN (44100 * 4)
static uint32_t tap1[TAPN], tap2[TAPN]; static int tapn;
#define POLI_INC_TAP(a, b) do { if (tapn < TAPN) { tap1[tapn] = (a); tap2[tapn] = (b); tapn++; } } while (0)
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#include "poli_preset.c"

#define FS 44100
static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
static int32_t buf[2 * 256];
static int32_t *outv; static int outn, outcap;
static uint32_t sph[TAPN / 256 + 8]; static int sphn;   /* SUB phase at each block end */
static void run(int n, int blk)
{
    while (n > 0) {
        int k = n > blk ? blk : n, i;
        memset(buf, 0, sizeof buf);
        polivoks_render(buf, (uint32_t)k);
        for (i = 0; i < k; i++) if (outn < outcap) outv[outn++] = buf[2 * i];
        if (sphn < (int)(sizeof sph / sizeof sph[0])) sph[sphn++] = poli_sub_ph;
        n -= k;
    }
}
static void voice(int amt, int dec)
{
    poli_nav_init();
    polivoks_set_adsr(1, 8000, 0, 28000, 40);
    polivoks_set_sub(8000);
    polivoks_set_penv_amt(amt);
    polivoks_set_penv_dec(dec);
    tapn = 0; outn = 0; sphn = 0;
}
static double st_of(uint32_t a, uint32_t b) { return 12.0 * log2((double)a / (double)b); }
static double T_ms(int p) { return 5.0 * pow(400.0, p / 127.0); }
static uint32_t ref1[TAPN], ref2[TAPN]; static int refn;
static int32_t refo[TAPN];
static void keep_ref(void) { memcpy(ref1, tap1, sizeof tap1); memcpy(ref2, tap2, sizeof tap2); refn = tapn; memcpy(refo, outv, (size_t)outn * 4); }

int main(void)
{
    char d[400];
    int i, ok, p;
    outv = calloc(TAPN, 4); outcap = TAPN;
    /* ---- off is bit-identical: amount 0 with any decay = the same samples as decay 0 (and the v1.3g engine path) */
    voice(0, 0); polivoks_midi(0x90, 40, 127); run(44100, 256); keep_ref();
    {
        int same = 1, d2;
        for (d2 = 1; d2 < 128; d2 += 21) {
            voice(0, d2); polivoks_midi(0x90, 40, 127); run(44100, 256);
            if (outn != refn || memcmp(outv, refo, (size_t)outn * 4)) same = 0;
        }
        expect("off_bit_identical", same, "amount 0: output identical for decay 1..127 (the adds are 0; factory renders checked against v1.3g separately)");
    }
    /* ---- start offset, decay law, gen II follows: +12, decay knob p, compare with the same note at amount 0 */
    {
        static const int DK[5] = { 0, 40, 64, 100, 127 };
        int worst_ok = 1; double worst = 0;
        char *q = d; q += sprintf(q, "+12 st, time to 0.6 st (5 %%):");
        for (i = 0; i < 5; i++) {
            int t95 = -1; double s0, s0b;
            voice(0, DK[i]); polivoks_midi(0x90, 40, 127); run(44100 * 3, 256); keep_ref();
            voice(12, DK[i]); polivoks_midi(0x90, 40, 127); run(44100 * 3, 256);
            s0 = st_of(tap1[0], ref1[0]); s0b = st_of(tap2[0], ref2[0]);
            for (p = 0; p < tapn; p++) if (st_of(tap1[p], ref1[p]) < 0.6) { t95 = p; break; }
            {
                double ms = t95 * 1000.0 / FS, e = fabs(ms - T_ms(DK[i])) / T_ms(DK[i]);
                if (fabs(s0 - 12.0) > 0.02 || fabs(s0b - 12.0) > 0.02) worst_ok = 0;
                if (!(e < 0.15 || fabs(ms - T_ms(DK[i])) < 6.0)) worst_ok = 0;
                if (e > worst) worst = e;
                q += sprintf(q, " p%d %.1f ms (law %.1f)", DK[i], ms, T_ms(DK[i]));
            }
            if (st_of(tap1[tapn - 1], ref1[tapn - 1]) != 0.0 && DK[i] < 127) worst_ok = 0;   /* lands exactly */
        }
        expect("decay_law", worst_ok, d);
        expect("start_both_generators", worst_ok, "first sample +12.00 st on generator I and generator II (within 0.02 st)");
    }
    /* ---- SUB follows: its phase advance over the first block is inc1/2 */
    {
        uint32_t a, b;
        voice(0, 64); polivoks_midi(0x90, 40, 127); run(256 * 4, 256); a = sph[0];
        voice(12, 64); polivoks_midi(0x90, 40, 127); run(256 * 4, 256); b = sph[0];
        sprintf(d, "SUB phase over block 1: %.2f st above the amount-0 run (the mean over the first 5.8 ms block of a 102 ms decay; expect 11..12)", st_of(b, a));
        expect("sub_follows", st_of(b, a) > 11.0 && st_of(b, a) < 12.01, d);
    }
    /* ---- negative amount */
    voice(0, 64); polivoks_midi(0x90, 52, 127); run(4096, 256); keep_ref();
    voice(-24, 64); polivoks_midi(0x90, 52, 127); run(4096, 256);
    sprintf(d, "-24 st: first sample %.3f st", st_of(tap1[0], ref1[0]));
    expect("negative_amount", fabs(st_of(tap1[0], ref1[0]) + 24.0) < 0.02 && tap1[0] > 0, d);
    /* ---- no zipper: the per-sample increment changes smoothly across block edges */
    {
        double jmax_edge = 0, jmax_in = 0;
        voice(24, 40); polivoks_midi(0x90, 40, 127); run(44100 / 4, 256);
        for (p = 1; p < tapn; p++) {
            double j = fabs((double)tap1[p] - (double)tap1[p - 1]);
            if (p % 256 == 0) { if (p > 256 && j > jmax_edge) jmax_edge = j; }
            else if (j > jmax_in) jmax_in = j;
        }
        sprintf(d, "+24 st, 33 ms: largest step at a block edge %.0f, inside a block %.0f (increment units); edge <= 1.01 x inside + 256",
                jmax_edge, jmax_in);
        expect("no_zipper", jmax_edge <= jmax_in * 1.01 + 256.0, d);
    }
    /* ---- no click: the output is continuous at the note start's next blocks (phase never jumps). Proxy: no
       sample-to-sample step larger than at amount 0 by more than the pitch ratio (saw edges included). */
    {
        int32_t m0 = 0, m1 = 0;
        voice(0, 40); poli_shape = 1; polivoks_midi(0x90, 40, 127); run(44100 / 2, 256);
        for (p = 1; p < outn; p++) { int32_t j = abs(outv[p] - outv[p - 1]); if (j > m0) m0 = j; }
        voice(12, 40); poli_shape = 1; polivoks_midi(0x90, 40, 127); run(44100 / 2, 256);
        for (p = 1; p < outn; p++) { int32_t j = abs(outv[p] - outv[p - 1]); if (j > m1) m1 = j; }
        sprintf(d, "largest sample step %d at +12 st vs %d at amount 0 (saw, filter as init)", m1, m0);
        expect("no_click", m1 <= 2 * m0 + 64, d);
    }
    /* ---- retrigger on a new note; legato does not */
    {
        double a, b, c;
        voice(12, 40);
        polivoks_midi(0x90, 40, 127); run(44100, 256); a = st_of(tap1[0], NOTE_INC[40]);
        polivoks_midi(0x90, 45, 127); tapn = 0; run(512, 256); b = st_of(tap1[0], NOTE_INC[45]);   /* legato */
        polivoks_midi(0x80, 45, 0); polivoks_midi(0x80, 40, 0); run(44100, 256);
        polivoks_midi(0x90, 43, 127); tapn = 0; run(512, 256); c = st_of(tap1[0], NOTE_INC[43]);
        sprintf(d, "first note %.2f st, legato note %.2f st (no retrigger), next new note %.2f st", a, b, c);
        expect("retrigger_new_note_only", fabs(a - 12) < 0.05 && fabs(b) < 0.05 && fabs(c - 12) < 0.05, d);
    }
    /* ---- glide: the glide state is the same with and without PITCH ENV; the envelope rides on top */
    {
        int same = 1; int32_t g0[400], g1[400], ng = 0;
        for (i = 0; i < 2; i++) {
            voice(i ? 12 : 0, 50); poli_glide = 1; polivoks_set_glide_rate(30000);
            polivoks_midi(0x90, 40, 127); run(2048, 256); polivoks_midi(0x80, 40, 0); run(44100 / 2, 256);
            polivoks_midi(0x90, 64, 127);
            for (ng = 0; ng < 400; ng++) { run(256, 256); (i ? g1 : g0)[ng] = poli_glide_inc; }
        }
        for (p = 0; p < 400; p++) if (g0[p] != g1[p]) same = 0;
        expect("glide_unchanged", same, "glide 40 -> 64 with +12 st on the new note: the glide increment is identical block by block to amount 0");
    }
    /* ---- no phase wrap at the top: note 120, +2 footage, +24; compared with the same run at amount 0 */
    {
        int okw = 1; uint32_t mx = 0;
        voice(0, 127); polivoks_set_footage(0, 2); polivoks_set_footage(1, 2); polivoks_midi(0x90, 120, 127); run(4096, 256); keep_ref();
        voice(24, 127); polivoks_set_footage(0, 2); polivoks_set_footage(1, 2); polivoks_midi(0x90, 120, 127); run(4096, 256);
        for (p = 0; p < tapn; p++) {
            uint32_t c1 = ref1[p] > 0x40000000u ? ref1[p] : 0x40000000u, c2 = ref2[p] > 0x40000000u ? ref2[p] : 0x40000000u;
            if (tap1[p] > c1 + 4096u || tap2[p] > c2 + 4096u) okw = 0;
            if (tap1[p] > mx) mx = tap1[p];
        }
        sprintf(d, "note 120 at 2', +24 st: highest increment 0x%08x, never above max(played, 0x40000000 = 11 kHz)", (unsigned)mx);
        expect("no_wrap", okw, d);
    }
    /* ---- panic ends a running envelope */
    voice(12, 127); polivoks_midi(0x90, 40, 127); run(512, 256); polivoks_panic();
    expect("panic_clears", polivoks_penv_level() == 0, "all-sound-off sets the PITCH ENV level to 0");
    /* ---- CC 106 / 107 */
    poli_nav_init();
    poli_nav_cc(106, 0); i = polivoks_penv_amt();
    poli_nav_cc(106, 64); p = polivoks_penv_amt();
    poli_nav_cc(106, 127); ok = polivoks_penv_amt() == 24 && i == -24 && p == 0;
    poli_nav_cc(107, 127); ok = ok && pos[SLOT_PENV_DEC] == 127 && poli_penv_kb == POLI_PENV_KB[127];
    expect("cc_106_107", ok, "CC 106: 0 = -24, 64 = 0, 127 = +24 st; CC 107 = decay knob 0..127");
    /* ---- UI placement */
    expect("ui_mod_osc_k3_k4", WIN_SLOT[3][2] == SLOT_PENV_AMT && WIN_SLOT[3][3] == SLOT_PENV_DEC && WIN_SLOT[3][0] == SLOT_MOD_PITCH,
           "MOD->OSC (TO OSC) window: K1 MOD I, K2 MOD II, K3 PITCH ENV amount, K4 decay");
    /* ---- storage: bytes 53 (signed) and 54, old records off, bad bytes off */
    {
        pv_rec_t r; uint8_t k[31], sw, x[NAV_NX], xg[NAV_NX];
        int ok2 = 1;
        poli_nav_init(); poli_preset_init(0);
        pv_load(0, 0);
        poli_nav_patch_get(k, &sw);
        expect("factory_off", polivoks_penv_amt() == 0 && pos[SLOT_PENV_DEC] == 0, "factory slot 1 loads with PITCH ENV off");
        memset(x, 0, sizeof x); x[4] = (uint8_t)(int8_t)-12; x[5] = 33;
        pv_rec_make_x(&r, pv_rec_at(0)->b + 4, sw, k, x);
        ok2 = r.b[53] == 0xF4 && r.b[54] == 33 && r.b[55] == 0;
        pv_bank.rec[5] = r; pv_load(5, 0); poli_nav_patch_get_x(xg);
        ok2 = ok2 && polivoks_penv_amt() == -12 && pos[SLOT_PENV_DEC] == 33 && xg[4] == 0xF4 && xg[5] == 33;
        expect("record_bytes_53_54", ok2, "-12 st stores as 0xF4 in byte 53, decay 33 in byte 54, loads back; byte 55 stays 0");
        x[4] = 30; x[5] = 200;
        pv_rec_make_x(&r, pv_rec_at(0)->b + 4, sw, k, x);
        expect("bad_bytes_default", r.b[53] == 0 && r.b[54] == 0, "out-of-range bytes (30 st, decay 200) store as 0 = off");
        r = *pv_rec_at(5); r.b[53] = 0x40;   /* a corrupted byte inside an otherwise valid record */
        poli_nav_patch_set_x(&r.b[49]);
        expect("bad_byte_loads_off", polivoks_penv_amt() == 0, "an unknown amount byte loads as off");
        {
            int nonzero = 0, j;
            for (j = 0; j < PV_NSLOT; j++) if (pv_rec_at(j)->b[53] || pv_rec_at(j)->b[54]) nonzero++;
            sprintf(d, "%d of %d factory records have PITCH ENV bytes set (want 0)", nonzero - (pv_bank.rec[5].b[53] != 0), PV_NSLOT);
            expect("factory_bytes_zero", nonzero - (pv_bank.rec[5].b[53] != 0) == 0, d);
        }
        {
            int j, setn = 0;
            for (j = 0; j < PV_NDARK; j++) {
                pv_load(PV_NSLOT + j, 0);
                if (polivoks_penv_amt() != (int8_t)PV_DARK[j].x[4] || pos[SLOT_PENV_DEC] != PV_DARK[j].x[5]) ok2 = 0;
                if (PV_DARK[j].x[4]) setn++;
            }
            sprintf(d, "DARK slots load their table bytes; %d of 10 use PITCH ENV", setn);
            expect("dark_load", ok2, d);
        }
    }
    printf("HOST-PENV %s %d PASS %d FAIL\n", fail ? "FAIL" : "PASS", npass, fail);
    free(outv);
    return fail ? 1 : 0;
}
