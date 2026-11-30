/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FM-1 interrupt / exception HAL.
 *
 *   fm1_irq_init()        first thing in cstart: all ICFG off, pendings and
 *                         exception causes cleared, all 128 vectors -> fatal
 *                         stubs (fm1_vec.S), vector 1 (CPU
 *                         exception) enabled at prio 7, ETM on, div0 trap
 *                         off (see below).
 *   fm1_irq_attach(n, h, prio)   h = asm wrapper (fm1_isr.S), prio 0..7
 *   fm1_irq_mask(n) / fm1_irq_unmask(n)   ICFG enable bit only; unmask does
 *                         not write the vector table (safe after lock_top)
 *   fm1_irq_enable_all()  icfg bit 8 + sti, after every source is set up
 *
 * The application supplies fm1_fault(const fm1_crash_t *) which reports the
 * crash (LCD) and resets; the record survives in .noinit for the next boot.
 */
#pragma once
#include <stdint.h>

#define FM1_VEC ((volatile uint32_t *)0x01C7FE00u)
#define FM1_ICFG(n) (*(volatile uint32_t *)(0x1EEF100u + 4u * ((n) >> 3)))
#define FM1_IPND(i) (*(volatile uint32_t *)(0x1EEF180u + 4u * (i)))
#define FM1_ILAT_SET (*(volatile uint32_t *)0x1EEF1A0u)
#define FM1_ILAT_CLR (*(volatile uint32_t *)0x1EEF1A4u)
#define FM1_EMU_CON (*(volatile uint32_t *)0x1EEF0D0u)
#define FM1_EMU_MSG (*(volatile uint32_t *)0x1EEF0D4u)
#define FM1_ETM_CON (*(volatile uint32_t *)0x1EEF1C0u)
#define FM1_ETM_PC(i) (*(volatile uint32_t *)(0x1EEF1C4u + 4u * (i)))
#define FM1_DBG_WR_EN (*(volatile uint32_t *)0x1EEE240u)
#define FM1_DBG_MSG (*(volatile uint32_t *)0x1EEE244u)
#define FM1_DBG_MSG_CLR (*(volatile uint32_t *)0x1EEE248u)
#define FM1_DBG_EN (*(volatile uint32_t *)0x1EEE340u)

enum { FM1_IRQ_EXCEPTION = 1, FM1_IRQ_ALNK0 = 11, FM1_IRQ_SPI1 = 16, FM1_IRQ_UART1 = 20,
       FM1_IRQ_SARADC = 24, FM1_IRQ_SPI2 = 37, FM1_IRQ_TIMER5 = 63, FM1_IRQ_SOFT0 = 120 };

static inline uint32_t fm1_icfg(void) { uint32_t v; __asm__ volatile("%0 = icfg" : "=r"(v)); return v; }
static inline void fm1_icfg_set(uint32_t v) { __asm__ volatile("icfg = %0" ::"r"(v) : "memory"); }
static inline void fm1_irq_off(void) { __asm__ volatile("cli" ::: "memory"); }
static inline void fm1_irq_on(void) { __asm__ volatile("csync\n\tsti" ::: "memory"); }

#define FM1_CRASH_MAGIC 0x43525348u          /* "CRSH" */
typedef struct {
    uint32_t magic, count, vec, pc, rets, emu, dbg, sp, psr, icfg, uptime_ms;
    uint32_t etm[4];
    uint32_t early;                          /* consecutive crashes < 3 s after boot */
} fm1_crash_t;
/* Not static: .noinit holds whatever the last run (or power-on) left, and a
 * file-local object would let the compiler assume its zero initial value and
 * fold the magic check away. */
fm1_crash_t fm1_crash __attribute__((section(".noinit")));

extern const char fm1_fatal_stubs[];
extern const char fm1_fatal_stubs_ram[];       /* v1.3m: the RAM copy (fm1_vec.S, .c1_text), 10 B a stub */
#define FM1_STUB_RAM_STRIDE 10u
static void fm1_fault(const fm1_crash_t *c);   /* application: report, then reset */

static void fm1_irq_init(void)
{
    uint32_t i;
    for (i = 0; i < 32u; i++)
        *(volatile uint32_t *)(0x1EEF100u + 4u * i) = 0;   /* every source off (CPU0 bank) */
    FM1_ILAT_CLR = 0xFFu;
    FM1_EMU_MSG = 0xFFFFFFFFu;
    if (!(FM1_DBG_WR_EN & 1u))
        FM1_DBG_WR_EN = 0xE7u;                              /* unlock */
    FM1_DBG_MSG_CLR = 0xFFFFFFFFu;
    for (i = 0; i < 128u; i++)
        FM1_VEC[i] = (uint32_t)(uintptr_t)(fm1_fatal_stubs + 6u * i);
    FM1_ICFG(1) = (FM1_ICFG(1) & ~0xF0u) | 0xF0u;           /* exception: enable, prio 7 */
    /* div0 trap off (cleared, in case a reset kept it from a build that armed it), as SLOOP 2.4 / Felucca 1.0.3.1 (#61,
     * after PR #111 by spinkham): this compiler treats a divide as harmless and may run a loop-invariant one ahead of the
     * test that guards it. Off, such a divide gives a value nobody uses; the cost: a real divide by 0 gives a wrong value
     * instead of a crash report (the host tests run with -fsanitize=integer-divide-by-zero to catch one) */
    FM1_EMU_CON &= ~(1u << 2);
    FM1_ETM_CON |= 1u;                                      /* branch trace for the report */
}

/* v1.3m (c2guard): once .ram_text / .c1_text are in RAM (fm1_cstart, right after the copy, before the top of RAM is
 * locked and before core 1 starts): every vector still on a flash stub goes to its RAM stub */
static void fm1_irq_vec_ram(void)
{
    uint32_t i;
    for (i = 0; i < 128u; i++)
        if (FM1_VEC[i] == (uint32_t)(uintptr_t)(fm1_fatal_stubs + 6u * i))
            FM1_VEC[i] = (uint32_t)(uintptr_t)(fm1_fatal_stubs_ram + FM1_STUB_RAM_STRIDE * i);
}
/* the vector number from the frame's stub return address (flash stubs before the switch, RAM stubs after) */
static uint32_t fm1_vec_of(uint32_t ret)
{
    uint32_t r0 = (uint32_t)(uintptr_t)fm1_fatal_stubs_ram;
    if (ret > r0 && ret <= r0 + FM1_STUB_RAM_STRIDE * 128u)
        return (ret - r0) / FM1_STUB_RAM_STRIDE - 1u;
    return (ret - (uint32_t)(uintptr_t)fm1_fatal_stubs) / 6u - 1u;
}

static void fm1_irq_attach(uint32_t n, void (*h)(void), uint32_t prio)   /* IRQs off */
{
    uint32_t sh = (n & 7u) * 4u;
    FM1_VEC[n] = (uint32_t)(uintptr_t)h;
    FM1_ICFG(n) = (FM1_ICFG(n) & ~(0xFu << sh)) | ((((prio & 7u) << 1) | 1u) << sh);
}
static void fm1_irq_mask(uint32_t n) { FM1_ICFG(n) &= ~(1u << ((n & 7u) * 4u)); }
static void fm1_irq_unmask(uint32_t n) { FM1_ICFG(n) |= (1u << ((n & 7u) * 4u)); }

static void fm1_irq_enable_all(void)
{
    fm1_icfg_set(fm1_icfg() | 0x100u);
    fm1_irq_on();
}

/* called from fm1_fatal_common (fm1_vec.S, flash stubs: early boot) or through fm1_fault_ram (fm1_cpu1.h, RAM
 * stubs: from fm1_irq_vec_ram on) with the saved frame:
 * f[0..15] r0..r15, f[16] reti, f[17] rete, f[18] retx, f[19] stub return,
 * f[20] psr, f[21] icfg, f[22] usp, f[23] ssp, f[24] sp, f[25] interrupted rets */
/* v1.3i-fix (c2off): a fault on the SECOND core also lands in the one vector table. v1.3m (c2guard): it is told
 * apart in RAM now (fm1_fault_ram, by its stack), recorded there and parked there, so core 1 runs no flash code even
 * while core 0 has the flash switched off. Its record: */
extern uint32_t _c1_ustack[];                   /* fm1_cpu1.S: 2816 B user + 256 B exception stack */
#define FM1_C1_STACKS_END ((uint32_t)(uintptr_t)_c1_ustack + 3072u)
#define FM1_C1_STACKS_BYTES 3072u
/* v1.3m: the FIRST fault only (n counts them all). pc = reti, rets = the rets register at the fault, vec = the stub's
 * vector, dbg = DBG_MSG (shared), emu = core 1's own EMU_MSG (0x1EEF2D4; v1.3i read core 0's), sp = the handler's,
 * psr, rete, retx; etm = core 1's ETM_PC0..3 (its last branches); up_ms = ms since power-on; fl = a flash erase /
 * write was in progress (1) or not (0); fl_ago = ms from the last finished one to the fault (0xFFFFFFFF none yet);
 * job = the job number core 0 had handed it. hpc / hstate: a hang (no fault): core 1's PCRS and mailbox state when
 * core 0 held it. Filled by core 1 (fault) or core 0 (hang), read by core 0 for the screen. */
typedef struct {
    volatile uint32_t n, vec, pc, rets, dbg, emu, sp, psr, rete, retx;
    volatile uint32_t etm[4];
    volatile uint32_t up_ms, fl, fl_ago, job, hpc, hstate, held;
} fm1_c1_crash_t;
fm1_c1_crash_t fm1_c1_crash;
void fm1_fault_c(uint32_t *f);
/* v1.3m: core 0's way from the RAM handler to this (flash) report: a pointer in RAM (.data), an indirect call */
void (*volatile fm1_fault_xip)(uint32_t *) = fm1_fault_c;
void fm1_fault_c(uint32_t *f)
{
    static volatile uint32_t in_fault;
    uint32_t i, count, early;
    count = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.count : 0;
    early = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.early : 0;
    fm1_irq_off();
    if (in_fault++)                           /* fault while reporting: reset at once */
        *(volatile uint32_t *)0x10000u |= 1u << 4;
    fm1_crash.magic = FM1_CRASH_MAGIC;
    fm1_crash.count = count + 1u;
    fm1_crash.vec = fm1_vec_of(f[19]);
    fm1_crash.pc = f[16];
    fm1_crash.rets = f[25];
    fm1_crash.emu = FM1_EMU_MSG;
    fm1_crash.dbg = FM1_DBG_MSG;
    fm1_crash.sp = f[24];
    fm1_crash.psr = f[20];
    fm1_crash.icfg = f[21];
    fm1_crash.uptime_ms = *(volatile uint32_t *)0x10804u / 24000u;   /* TIMER4 since boot */
    for (i = 0; i < 4u; i++)
        fm1_crash.etm[i] = FM1_ETM_PC(i);
    fm1_crash.early = fm1_crash.uptime_ms < 3000u ? early + 1u : 0u;
    fm1_fault(&fm1_crash);
    for (;;)
        ;
}
