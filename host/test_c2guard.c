/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3m (c2guard): the flash-save guard (fl_c2_guard.h + poli_c2fx.c xf_flash_quiet / xf_flash_resume) on the host
 * model of the second core. A simulated clock runs the audio half (5805 us: dry + the core-2 mix + the output fade
 * of out_mute.h) while the guard waits; core 1 finishes a job 3000 us after it was handed one (or never: a hang).
 * The flash erase itself is modelled as 45 ms with no audio interrupt (IRQs off on the device). The main loop's
 * fl_c2_poll runs once a simulated ms. */
#define DINGHY_HOST 1
#define XT_HOLD_DEFAULT 0
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_c2fx.c"
#include "poli_nav.c"
#include "out_mute.h"

static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}

/* ---- the platform the guard needs (platform.c on the device) */
#define FM1_TICKS_PER_US 24u
static uint32_t sim_us, next_half_us, hand_us, c1_busy_us = 3000u;
static int c1_never;
static uint32_t fm1_ms;
static uint32_t fm1_ticks(void) { return sim_us * FM1_TICKS_PER_US; }
static volatile uint32_t fl_busy, fl_last_ms = 0xFFFFFFFFu, fl_guards, fl_guard_timeouts;
static void fm1_wdt_feed(void);

static int32_t o[2u * XF_N], last_l;
static int32_t max_jump, held_peak, guard_on;
static uint32_t halves, fadeouts;
static int32_t g_prev = OUT_UNITY;
static void fl_c2_poll(void);

static void c1_step(void)
{
    if (!c1_never && xf_host_done != xf_host_job && sim_us - hand_us >= c1_busy_us)
        xf_host_finish();
}
static void audio_half(void)
{
    uint32_t j0 = xf_host_job, i;
    int muted;
    c1_step();
    for (i = 0; i < 2u * XF_N; i++) o[i] = 8000;   /* a steady dry signal: any jump at the output is the guard's */
    xf_host_render_half(o);
    if (xf_host_job != j0) hand_us = sim_us;
    muted = out_mute_g == 0 && out_mute_req;    /* a whole half at 0 (not the fade-out or fade-in half) */
    out_gain_block(o, 2u * XF_N, OUT_UNITY);
    if (g_prev != 0 && out_mute_g == 0) fadeouts++;
    g_prev = out_mute_g;
    for (i = 0; i < XF_N; i++) {
        int32_t d = o[2u * i] - last_l, a = o[2u * i] < 0 ? -o[2u * i] : o[2u * i];
        if (d < 0) d = -d;
        if (d > max_jump) max_jump = d;
        if (guard_on && muted && a > held_peak) held_peak = a;
        last_l = o[2u * i];
    }
    halves++;
}
static void sim_advance(uint32_t us)
{
    uint32_t t;
    for (t = 0; t < us; t += 50u) {
        sim_us += 50u;
        if (sim_us / 1000u != fm1_ms) { fm1_ms = sim_us / 1000u; fl_c2_poll(); }
        c1_step();
        if ((int32_t)(sim_us - next_half_us) >= 0) { audio_half(); next_half_us += 5805u; }
    }
}
static void fm1_wdt_feed(void) { sim_advance(50u); }
static void poll(void) { sim_advance(50u); }

#include "fl_c2_guard.h"

static void boot(void)
{
    xf_core2_boot();
    xtra_init();
    xtra_set_c2(3, 0);
    xf_host_defer = 1;
    xf_host_poll = poll;
    plat_audio_on = 1;
    next_half_us = sim_us + 5805u;
    sim_advance(5805u * 20u);                   /* 20 halves: core 2 running, its job ~half the period */
}

/* an erase (IRQs off: no audio half for 45 ms), as fl_erase4k: guard, erase, guard end */
static void flash_erase_model(void)
{
    fl_c2_begin();
    sim_us += 45000u;
    fm1_ms = sim_us / 1000u;
    next_half_us = sim_us + 5805u;
    fl_c2_end();
}

int main(void)
{
    char d[200];
    uint32_t late0, job0, mix0, h0, ms0, f0;
    int k;
    boot();

    /* 1. a write while core 2 is busy with a job */
    late0 = xf_late;
    while (fm1_cpu1_idle()) sim_advance(50u);   /* just handed a job: core 1 busy */
    expect("c2_busy_at_start", !fm1_cpu1_idle() && xf_c2 == XF_C2_OK, "the write starts while core 1 runs a job");
    max_jump = 0; held_peak = 0; h0 = halves; f0 = fadeouts;
    guard_on = 1;
    fl_c2_begin();
    snprintf(d, sizeof d, "out_mute_g %d, idle %d, fl_busy %u", (int)out_mute_g, fm1_cpu1_idle(), (unsigned)fl_busy);
    expect("begin_faded_and_idle", out_mute_g == 0 && fm1_cpu1_idle() && fl_busy == 1u, d);
    job0 = xf_host_job;
    sim_advance(5805u * 4u);                    /* the guard held across 4 halves (a slow write) */
    expect("no_job_while_held", xf_host_job == job0, "no new job handed while the guard is on");
    sim_us += 45000u; fm1_ms = sim_us / 1000u; next_half_us = sim_us + 5805u;   /* the erase: IRQs off */
    fl_c2_end();
    expect("end_lingers", fl_busy == 0u && out_mute_req == 1u && xf_jobs_hold == 1, "still paused just after the write");
    sim_advance((FL_LINGER_MS - 20u) * 1000u);
    expect("linger_holds", out_mute_req == 1u && xf_host_job == job0, "no job, still silent before the linger ends");
    while (out_mute_req) sim_advance(50u);
    snprintf(d, sizeof d, "%u fresh mixed halves before the fade-in", (unsigned)(xf_mixed - fl_mix0));
    expect("resume_waits_fresh_wet", xf_mixed - fl_mix0 >= 2u && xf_jobs_hold == 0 && fl_state == 0u, d);
    mix0 = xf_mixed;
    sim_advance(5805u * 20u);
    guard_on = 0;
    snprintf(d, sizeof d, "late %u -> %u, state %u, mixed +%u", (unsigned)late0, (unsigned)xf_late, (unsigned)xf_c2,
             (unsigned)(xf_mixed - mix0));
    expect("no_late_half", xf_late == late0 && xf_late_run == 0 && xf_c2 == XF_C2_OK && xf_mixed - mix0 == 20u, d);
    snprintf(d, sizeof d, "largest sample-to-sample step %d (dry 8000; a hard mute would be 8000)", (int)max_jump);
    expect("no_click", max_jump <= 64, d);
    snprintf(d, sizeof d, "peak while muted %d", (int)held_peak);
    expect("silent_while_held", held_peak == 0, d);
    expect("output_back", out_mute_g == OUT_UNITY && o[0] == 8000, "full level again after the write");
    snprintf(d, sizeof d, "fl_last_ms %u, guards %u, timeouts %u, fade-outs %u", (unsigned)fl_last_ms, (unsigned)fl_guards,
             (unsigned)fl_guard_timeouts, (unsigned)(fadeouts - f0));
    expect("last_write_stamped", fl_last_ms != 0xFFFFFFFFu && fl_guards == 1u && fl_guard_timeouts == 0u && fadeouts - f0 == 1u, d);
    expect("halves_ran", halves > h0 + 20u, "the audio half kept running around the guard");

    /* 2. a run of writes (a drum sound load: one write per SysEx frame, ~40 ms apart): one pause, not one per write */
    f0 = fadeouts; late0 = xf_late;
    for (k = 0; k < 20; k++) {
        fl_c2_begin();
        sim_us += 2000u; fm1_ms = sim_us / 1000u; next_half_us = sim_us + 5805u;   /* a 256-B page write */
        fl_c2_end();
        sim_advance(40000u);
    }
    while (out_mute_req) sim_advance(50u);
    sim_advance(5805u * 5u);
    snprintf(d, sizeof d, "%u fade-outs for 20 writes, late %u -> %u, timeouts %u", (unsigned)(fadeouts - f0),
             (unsigned)late0, (unsigned)xf_late, (unsigned)fl_guard_timeouts);
    expect("write_run_one_pause", fadeouts - f0 == 1u && xf_late == late0 && fl_guard_timeouts == 0u, d);

    /* 3. a save: nested erase + writes are one guard */
    {
        uint32_t g0 = fl_guards;
        fl_c2_begin();
        fl_c2_begin();
        fl_c2_end();
        expect("nested_inner_end_keeps_guard", fl_busy == 1u && xf_jobs_hold == 1 && out_mute_req == 1u, "");
        fl_c2_end();
        expect("nested_outer_end", fl_busy == 0u && fl_guards == g0 + 1u, "");
        while (out_mute_req) sim_advance(50u);
        sim_advance(5805u * 10u);
        expect("nested_resumed", xf_jobs_hold == 0 && out_mute_g == OUT_UNITY, "");
    }

    /* 4. a preset-load mute already on stays on */
    out_mute_req = 1u;
    sim_advance(5805u * 3u);
    flash_erase_model();
    sim_advance((FL_LINGER_MS + 50u) * 1000u);
    expect("preset_mute_kept", out_mute_req == 1u && fl_state == 0u && xf_jobs_hold == 0, "");
    out_mute_req = 0u;
    sim_advance(5805u * 10u);

    /* 5. before the audio runs (boot, recovery): no wait, no mute */
    plat_audio_on = 0;
    ms0 = sim_us;
    fl_c2_begin();
    expect("no_audio_no_wait", sim_us == ms0 && out_mute_req == 0u && fl_busy == 1u, "");
    fl_c2_end();
    expect("no_audio_resumed", xf_jobs_hold == 0 && fl_state == 0u, "");
    plat_audio_on = 1;

    /* 6. core 1 hangs inside the job: held after the 8 ms wait, not given work again, the output restored */
    while (fm1_cpu1_idle()) sim_advance(50u);
    c1_never = 1;
    fl_c2_begin();
    snprintf(d, sizeof d, "state %u", (unsigned)xf_c2);
    expect("hang_held", xf_c2 == XF_C2_HELD && xf_run == 0, d);
    fl_c2_end();
    sim_advance((FL_LINGER_MS + 50u) * 1000u);
    expect("hang_end_restores", out_mute_req == 0u && xf_jobs_hold == 0 && fl_busy == 0u && fl_state == 0u, "");

    printf(fail ? "HOST-C2GUARD FAIL %d\n" : "HOST-C2GUARD PASS %d\n", fail ? fail : npass);
    return fail != 0;
}
