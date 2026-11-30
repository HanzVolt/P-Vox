/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Charles Vestal: from X0X (github.com/charlesvestal/fm1-x0x, commit 00bff73),
 * after Melodee's dual-core audio by Kerem Kilic (github.com/keremimo/melodee). Brought into SLOOP
 * unchanged but for this notice (the SLOOP dualcore branch, github.com/andrerezemini/sloop-lab).
 * Polivoks Core2-FxSeq (15 Nov 2026): taken from FORM 1.3's hal/ unchanged but for this notice and
 * two helpers at the end: fm1_c1_ticks() (TIMER4 for core 1's own load figure) and fm1_cpu1_idle()
 * (has core 1 finished the last job? for a caller that does not wait). */
/* The AC79's second core (docs/plans/2026-10-04-dual-core-and-clock.md), with what Melodee's
 * dual-core audio (github.com/keremimo/melodee, GPL-3.0) found on the device.
 *
 * Start (the AC79 SDK's EnableOtherCpu): core 1's interrupt bank off (0x1EEF300..), its entry
 * address into the word at 0x01C7FFF8, bit 3 of 0x10008 held while it starts, C1_CON (0x1EEE004)
 * bit 3 set (enabled) and bit 1 cleared (out of hold). It boots through the chip's ROM, which the
 * PC limits refuse, so they are open until it has reported in from fm1_c1_main. Hold is bit 1
 * set, then bit 3 cleared.
 *
 * Work: one job at a time, a function and an argument; core 0 hands it over (c1_job) and waits
 * for it (c1_done), single writer each way, csync around each (the cores share the caches).
 *
 * Flash: the waiting loop is in RAM (.c1_text), so an idle core 1 never fetches from the flash;
 * it works only for the audio interrupt, which waits for it before it returns, and core 0 turns
 * the flash off only with interrupts off. So the flash is never off under it. */
#pragma once
#include <stdint.h>

#define FM1_C1_CON (*(volatile uint32_t *)0x1EEE004u)
#define FM1_C1_CLK (*(volatile uint32_t *)0x00010008u)
#define FM1_C1_T4 (*(volatile uint32_t *)0x10804u)       /* TIMER4, 24 MHz */
#define FM1_C1_SYNC() __asm__ volatile("csync" ::: "memory")

extern void fm1_c1_entry(void);
extern uint32_t _c1_ustack[];
#define FM1_C1_STACK_WORDS (2816u / 4u)
#define FM1_C1_MARK 0x43314D4Bu                  /* "C1MK": how deep core 1's stack has gone */
/* v1.3i-fix (c2off, 29 Nov 2026): the mailbox in two 64-byte blocks, one per writer (core 0 hands a job: tx; core 1
 * answers: rx), away from the main program's busy globals (in v1.3i fm1_c1_job / fm1_c1_done shared a line with
 * nav_now_ms, written every main-loop pass). Each job carries a check word over its function, argument and number;
 * core 1 runs a job only if it is exactly done + 1 with a non-null function and a matching check (Jangada dfed2cd,
 * X0X 1.0.5 / Melodee #21, fm1-x0x#10). Anything else is counted (rx.bad) and skipped, never called. */
typedef struct {
    volatile uint32_t job, arg, chk;
    void (*volatile fn)(uint32_t);
    uint32_t pad[12];
} fm1_c1_tx_t;
typedef struct {
    volatile uint32_t done, alive, bad, bad_job, state;   /* state: 2 waiting, 3 in a job */
    uint32_t pad[11];
} fm1_c1_rx_t;
static fm1_c1_tx_t fm1_c1_tx __attribute__((aligned(64), used));
static fm1_c1_rx_t fm1_c1_rx __attribute__((aligned(64), used));
#define FM1_C1_CHK(fn, arg, job) ((uint32_t)(uintptr_t)(fn) ^ (uint32_t)(arg) ^ ((uint32_t)(job) * 0x9E3779B1u) ^ 0xC1C0FFEEu)
volatile uint32_t fm1_c1_trace;                 /* breadcrumbs (fm1_cpu1.S, fm1_c1_main) */
static uint8_t fm1_c1_on;                       /* started and answering: core 0 may hand it work */

/* v1.3m (c2guard): core 1's own SFRs (the SDK's q32DSP(1), csfr.h: q32DSP(n) = 0x1EEF000 + 0x200 n) */
#define FM1_C1_EMU_MSG (*(volatile uint32_t *)0x1EEF2D4u)
#define FM1_C1_PCRS (*(volatile uint32_t *)0x1EEF27Cu)
#define FM1_C1_ETM_CON (*(volatile uint32_t *)0x1EEF3C0u)
#define FM1_C1_ETM_PC(i) (*(volatile uint32_t *)(0x1EEF3C4u + 4u * (i)))
/* what the app lends the fault record (platform.c defines them; all RAM): ms since power-on, a flash erase / write in
 * progress, the ms stamp of the last finished one (0xFFFFFFFF none) */
#ifndef FM1_C1_NOW_MS
#define FM1_C1_NOW_MS 0u
#endif
#ifndef FM1_C1_FL_BUSY
#define FM1_C1_FL_BUSY 0u
#endif
#ifndef FM1_C1_FL_LAST
#define FM1_C1_FL_LAST 0xFFFFFFFFu
#endif

/* v1.3m (c2guard): the RAM half of the fault path (fm1_vec.S's RAM stubs call it). Core 1 (its stack): the first
 * fault is recorded (fm1_irq.h fm1_c1_crash_t), every fault counted, then it parks HERE, in RAM: core 0's xf_watch
 * sees it stop answering and holds it. Core 0: on to the flash report fm1_fault_c through a RAM pointer, as before. */
void fm1_fault_ram(uint32_t *f);
void __attribute__((section(".c1_text"), noinline, used)) fm1_fault_ram(uint32_t *f)
{
    uint32_t sp = f[24];
    if (sp >= (uint32_t)(uintptr_t)_c1_ustack && sp <= FM1_C1_STACKS_END) {
        if (fm1_c1_crash.n == 0u) {
            uint32_t now = FM1_C1_NOW_MS, last = FM1_C1_FL_LAST;
            fm1_c1_crash.etm[0] = FM1_C1_ETM_PC(0);   /* first: the trace as the trigger froze it */
            fm1_c1_crash.etm[1] = FM1_C1_ETM_PC(1);
            fm1_c1_crash.etm[2] = FM1_C1_ETM_PC(2);
            fm1_c1_crash.etm[3] = FM1_C1_ETM_PC(3);
            fm1_c1_crash.vec = (f[19] - (uint32_t)(uintptr_t)fm1_fatal_stubs_ram) / FM1_STUB_RAM_STRIDE - 1u;
            fm1_c1_crash.pc = f[16];
            fm1_c1_crash.rete = f[17];
            fm1_c1_crash.retx = f[18];
            fm1_c1_crash.psr = f[20];
            fm1_c1_crash.rets = f[25];
            fm1_c1_crash.sp = sp;
            fm1_c1_crash.dbg = FM1_DBG_MSG;
            fm1_c1_crash.emu = FM1_C1_EMU_MSG;          /* core 1's own (v1.3i read core 0's at 0x1EEF0D4) */
            fm1_c1_crash.up_ms = now;
            fm1_c1_crash.fl = FM1_C1_FL_BUSY ? 1u : 0u;
            fm1_c1_crash.fl_ago = last == 0xFFFFFFFFu ? 0xFFFFFFFFu : now - last;
            fm1_c1_crash.job = fm1_c1_tx.job;
        }
        fm1_c1_crash.n = fm1_c1_crash.n + 1u;
        __asm__ volatile("csync" ::: "memory");
        for (;;)                                /* parked, in RAM */
            __asm__ volatile("" ::: "memory");
    }
    fm1_fault_xip(f);
    for (;;)
        __asm__ volatile("" ::: "memory");
}

void fm1_c1_main(void);
void __attribute__((section(".c1_text"), noreturn, used)) fm1_c1_main(void)
{
    fm1_c1_trace = 0xC1000002;
    FM1_C1_ETM_CON |= 1u;                       /* v1.3m: core 1's branch trace on (as the SDK's debug_init on each core) */
    fm1_c1_rx.alive = 1;
    FM1_C1_SYNC();
    for (;;) {
        uint32_t j = fm1_c1_tx.job, d, a, c;
        void (*f)(uint32_t);
        FM1_C1_SYNC();
        d = fm1_c1_rx.done;
        if (j != d) {
            f = fm1_c1_tx.fn;
            a = fm1_c1_tx.arg;
            c = fm1_c1_tx.chk;
            FM1_C1_SYNC();
            if (j == d + 1u && f && c == FM1_C1_CHK(f, a, j)) {
                fm1_c1_rx.state = 3u;            /* in a job (in rx: core 1 writes only its own block) */
                f(a);                           /* (the job runs from RAM, .c1_text) */
                FM1_C1_SYNC();
                fm1_c1_rx.done = j;
                fm1_c1_rx.state = 2u;            /* waiting */
                FM1_C1_SYNC();
            } else {                            /* a wrong read: counted, never run */
                fm1_c1_rx.bad = fm1_c1_rx.bad + 1u;
                fm1_c1_rx.bad_job = j;
                FM1_C1_SYNC();
            }
        }
    }
}

static void fm1_cpu1_hold(void)
{
    fm1_cpu1_halt();                            /* (2.7.1, fm1_sys.h) the bus-invalid traps off around the hold */
    FM1_C1_SYNC();
    fm1_c1_on = 0;
}

/* 0 = core 1 runs and answered; else it is held again. The top of RAM must be writable
 * (fm1_guard_unlock_top) and the PC limits open (fm1_guard_pc_open): the caller's */
static int fm1_cpu1_start(void)
{
    uint32_t saved, t0, i;
    if (fm1_c1_on)
        return 0;
    fm1_cpu1_hold();
    for (i = 0; i < FM1_C1_STACKS_BYTES / 4u; i++)   /* v1.3m: both stacks (3072 B) marked: the high-water mark */
        _c1_ustack[i] = FM1_C1_MARK;
    fm1_c1_rx.alive = 0;
    fm1_c1_trace = 0;
    fm1_c1_rx.done = fm1_c1_tx.job;
    for (i = 0; i < 32u; i++)                   /* its interrupt bank: all off (core 0's is at 0x1EEF100) */
        *(volatile uint32_t *)(0x1EEF300u + 4u * i) = 0;
    *(volatile uint32_t *)0x01C7FFF8u = (uint32_t)(uintptr_t)&fm1_c1_entry;
    saved = FM1_C1_CLK;
    FM1_C1_CLK = saved | 0x8u;
    FM1_C1_SYNC();
    FM1_C1_CON |= 0x8u;
    FM1_C1_CON &= ~0x2u;
    t0 = FM1_C1_T4;
    while (!fm1_c1_rx.alive && FM1_C1_T4 - t0 < 24000u * 20u)   /* 20 ms */
        FM1_C1_SYNC();
    FM1_C1_CLK = saved;
    if (!fm1_c1_rx.alive) {
        fm1_cpu1_hold();
        return -1;
    }
    fm1_c1_on = 1;
    return 0;
}

/* hand core 1 a job: 1 = it took it (fm1_cpu1_wait before touching what it works on) */
static inline int fm1_cpu1_run(void (*fn)(uint32_t), uint32_t arg)
{
    if (!fm1_c1_on)
        return 0;
    {
        uint32_t j = fm1_c1_tx.job + 1u;
        fm1_c1_tx.fn = fn;
        fm1_c1_tx.arg = arg;
        fm1_c1_tx.chk = FM1_C1_CHK(fn, arg, j);
        FM1_C1_SYNC();
        fm1_c1_tx.job = j;
        FM1_C1_SYNC();
    }
    return 1;
}

/* 0 = done; -1 = it did not finish in time: core 1 is held from now on (the caller does the work) */
static inline int fm1_cpu1_wait(void)
{
    uint32_t t0 = FM1_C1_T4;
    for (;;) {
        FM1_C1_SYNC();
        if (fm1_c1_rx.done == fm1_c1_tx.job)
            return 0;
        if (FM1_C1_T4 - t0 > 24000u * 8u) {     /* 8 ms: far past any stretch */
            fm1_cpu1_hold();
            return -1;
        }
    }
}

/* (Core2-FxSeq) TIMER4, 24 MHz wall clock, as core 1 reads it (the same register core 0's fm1_ticks reads) */
static inline __attribute__((always_inline)) uint32_t fm1_c1_ticks(void) { return FM1_C1_T4; }   /* (inline: core 1 code in RAM calls it) */

/* (Core2-FxSeq) 1 = core 1 finished the last job it was handed (or none is out): no waiting */
static inline int fm1_cpu1_idle(void)
{
    FM1_C1_SYNC();
    return fm1_c1_rx.done == fm1_c1_tx.job;
}
/* v1.3i-fix: wrong job reads core 1 counted (0 on a healthy unit) */
static inline uint32_t fm1_cpu1_bad(void) { return fm1_c1_rx.bad; }
static inline uint32_t fm1_cpu1_state(void) { return fm1_c1_rx.state; }

/* v1.3m (c2guard): core 1's stacks, the bytes ever used (from the top of the 3072-B block; the first mark from the
 * bottom that was overwritten) */
static uint32_t fm1_cpu1_stack_used(void)
{
    uint32_t i;
    for (i = 0; i < FM1_C1_STACKS_BYTES / 4u; i++)
        if (_c1_ustack[i] != FM1_C1_MARK)
            break;
    return FM1_C1_STACKS_BYTES - 4u * i;
}
/* v1.3m: a hang (no fault recorded): what core 1 was doing when core 0 held it */
static void fm1_cpu1_hang_snapshot(void)
{
    if (fm1_c1_crash.n)
        return;
    fm1_c1_crash.hpc = FM1_C1_PCRS;
    fm1_c1_crash.hstate = fm1_c1_rx.state;
    fm1_c1_crash.job = fm1_c1_tx.job;
    fm1_c1_crash.up_ms = FM1_C1_NOW_MS;
    fm1_c1_crash.fl = FM1_C1_FL_BUSY ? 1u : 0u;
    fm1_c1_crash.fl_ago = FM1_C1_FL_LAST == 0xFFFFFFFFu ? 0xFFFFFFFFu : FM1_C1_NOW_MS - FM1_C1_FL_LAST;
    fm1_c1_crash.held = 1u;
}
