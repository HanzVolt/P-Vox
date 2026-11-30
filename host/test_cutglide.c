/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3m (glide): the panel / CC 74 cutoff glide (polivoks_limited.c polivoks_cut_set / polivoks_cut_ms_tick, one tick
 * a real ms from the 1 kHz timer on the device). A turn or a CC glides (~23 ms one pole); a preset load / patch set
 * and power-on set it at once; only poli_cut moves (resonance, envelope and the rest untouched). */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#include "poli_preset.c"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}

int main(void)
{
    char d[200];
    int32_t a, b, res0, drv0, maxstep = 0, prev;
    int i, ms63 = -1, ms;
    polivoks_init();
    poli_nav_init();
    poli_preset_init(0);
    expect("power_on_not_gliding", !polivoks_cut_gliding() && poli_cut == 11556, "");

    /* 1. CC 74 0 -> 127: the time constant */
    poli_nav_cc(74, 0); polivoks_cut_settle();
    a = poli_cut; b = poli_cut_of_knob(127);
    res0 = poli_res; drv0 = poli_drv;
    poli_nav_cc(74, 127);
    expect("cc74_starts_glide", polivoks_cut_gliding() && poli_cut == a, "the value does not jump");
    for (i = 1; i <= 400 && polivoks_cut_gliding(); i++) {
        polivoks_cut_ms_tick();
        if (ms63 < 0 && (poli_cut - a) * 1000 >= (b - a) * 632) ms63 = i;
    }
    snprintf(d, sizeof d, "63.2%% after %d ms (one pole, 23 ms), at the value after %d ms", ms63, i - 1);
    expect("tau_about_23ms", ms63 >= 22 && ms63 <= 24, d);
    expect("lands_exactly", poli_cut == b && !polivoks_cut_gliding(), "");
    expect("res_drive_untouched", poli_res == res0 && poli_drv == drv0, "");

    /* 2. one 7-bit step (64 -> 65): 196 cut units (57 cents) before; now spread over ms */
    poli_nav_cc(74, 64); polivoks_cut_settle();
    prev = poli_cut;
    poli_nav_cc(74, 65);
    for (ms = 0; polivoks_cut_gliding() && ms < 400; ms++) {
        int32_t s;
        polivoks_cut_ms_tick();
        s = poli_cut - prev; if (s < 0) s = -s;
        if (s > maxstep) maxstep = s;
        prev = poli_cut;
    }
    snprintf(d, sizeof d, "step %d units in one go before; largest 1-ms change now %d units (%.1f cents)",
             (int)(poli_cut_of_knob(65) - poli_cut_of_knob(64)), (int)maxstep, maxstep * 1200.0 / 4096.0);
    expect("one_step_spread", maxstep * 10 <= (poli_cut_of_knob(65) - poli_cut_of_knob(64)) && poli_cut == poli_cut_of_knob(65), d);

    /* 3. a knob turn glides too */
    poli_nav_section(NAV_SEC_FX);
    a = poli_cut;
    poli_nav_knob(0, 1);
    expect("knob_glides", polivoks_cut_gliding() && poli_cut == a, "");
    ms = polivoks_cut_settle();
    snprintf(d, sizeof d, "%d ms", ms);
    expect("knob_lands", poli_cut > a && !polivoks_cut_gliding(), d);

    /* 4. a preset load during a glide: set at once, the glide dropped */
    poli_nav_cc(74, 0); polivoks_cut_settle();
    poli_nav_cc(74, 127);
    polivoks_cut_ms_tick();
    poli_nav_patch_set(&pv_bank.rec[3].b[18], pv_bank.rec[3].b[16]);
    snprintf(d, sizeof d, "cut %d, knob %d -> %d", (int)poli_cut, (int)pv_bank.rec[3].b[18], (int)poli_cut_of_knob(pv_bank.rec[3].b[18]));
    expect("preset_snaps", !polivoks_cut_gliding() && poli_cut == poli_cut_of_knob(pv_bank.rec[3].b[18]), d);
    for (i = 0; i < 100; i++) polivoks_cut_ms_tick();
    expect("preset_stays", poli_cut == poli_cut_of_knob(pv_bank.rec[3].b[18]), "the old glide does not come back");

    /* 5. the same value: nothing starts */
    a = poli_cut;
    poli_nav_cc(74, (uint8_t)pv_bank.rec[3].b[18]);
    expect("same_value_no_glide", !polivoks_cut_gliding() && poli_cut == a, "");

    /* 6. a new target during a glide: it goes on from where it is */
    poli_nav_cc(74, 0); polivoks_cut_settle();
    poli_nav_cc(74, 127);
    for (i = 0; i < 10; i++) polivoks_cut_ms_tick();
    a = poli_cut;
    poli_nav_cc(74, 20);
    polivoks_cut_ms_tick();
    expect("retarget_continuous", poli_cut <= a && a - poli_cut < 400, "no jump on a new value mid-glide");
    polivoks_cut_settle();
    expect("retarget_lands", poli_cut == poli_cut_of_knob(20), "");

    printf(fail ? "HOST-CUTGLIDE FAIL %d\n" : "HOST-CUTGLIDE PASS %d\n", fail ? fail : npass);
    return fail != 0;
}
