/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef FL_C2_GUARD_H
#define FL_C2_GUARD_H
/* Included by platform.c after out_mute.h (and by the host test test_c2guard.c with its own fm1_ticks, fm1_wdt_feed,
 * fm1_ms, FM1_TICKS_PER_US and the fl_busy / fl_last_ms / fl_guards / fl_guard_timeouts words).
 *
 * v1.3m (c2guard): around every flash erase / write (fm1_flash.h FL_C2_BEGIN / FL_C2_END; nested calls, e.g. a store
 * save's erase + writes, are one guard).
 * Begin: the output fades to 0 over one half (out_mute.h, as a preset load), then core 2 gets no new job and core 0
 * waits until it is idle in its RAM loop (poli_c2fx.c xf_flash_quiet). Waits are bounded (TIMER4): 20 ms for the fade,
 * 8 ms for core 2 (then it is held, as xf_watch would).
 * End: core 2 stays without work and the output stays at 0 for FL_LINGER_MS more, so a run of writes (a drum sound
 * load: one write per SysEx frame; an update) is one pause, not a fade out and in per write. Then, from the main
 * loop (fl_c2_poll, platform_poll), core 2 gets work again and, once a fresh wet half has been mixed (the effects
 * were on; at most 15 ms), the output fades back in over one half. Nothing waits or mutes before the audio runs
 * (boot, recovery). */
#ifndef FL_LINGER_MS
#define FL_LINGER_MS 100u
#endif
static uint8_t plat_audio_on, fl_depth, fl_mute_prev, fl_fx, fl_state;   /* fl_state: 0 free, 1 held, 2 resuming */
static uint32_t fl_mix0, fl_res_ms;
int xf_flash_quiet(void);
void xf_flash_resume(void);
uint32_t xf_mixed_count(void);
static void fl_c2_begin(void)
{
    uint32_t t0;
    if (fl_depth++)
        return;
    fl_guards++;
    fl_busy = 1u;
    if (!plat_audio_on)
        return;
    if (fl_state == 0u) {
        fl_mute_prev = out_mute_req;
        out_mute_req = 1u;
        fl_fx = 0;
    }
    t0 = fm1_ticks();
    while (out_mute_g != 0) {
        fm1_wdt_feed();
        if (fm1_ticks() - t0 > 20000u * FM1_TICKS_PER_US) { fl_guard_timeouts++; break; }
    }
    fl_fx = (uint8_t)(fl_fx | (uint8_t)xf_flash_quiet());   /* (held already: returns at once) */
    fl_state = 1u;
}
static void fl_c2_end(void)
{
    if (!fl_depth || --fl_depth)
        return;
    fl_busy = 0u;
    fl_last_ms = fm1_ms;
    if (!plat_audio_on)
        xf_flash_resume();                      /* (no mute was touched) */
}
static void fl_c2_poll(void)                    /* main loop */
{
    if (fl_depth || fl_state == 0u)
        return;
    if (fl_state == 1u) {
        if (fm1_ms - fl_last_ms < FL_LINGER_MS)
            return;
        xf_flash_resume();
        fl_mix0 = xf_mixed_count();
        fl_res_ms = fm1_ms;
        fl_state = 2u;
        if (fl_fx)
            return;
    }
    if (fl_fx && xf_mixed_count() - fl_mix0 < 2u && fm1_ms - fl_res_ms < 15u)
        return;                                 /* the job handed at the next half, its wet mixed at the one after */
    out_mute_req = fl_mute_prev;
    fl_state = 0u;
}
#endif
