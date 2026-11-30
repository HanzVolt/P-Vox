/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* 128 fatal-vector stubs, 6 bytes each: VEC[n] = fm1_fatal_stubs + 6*n.
 * The call leaves rets = stub + 6, so common code recovers n. */
	.section .text.fm1vec,"ax",@progbits
	.globl fm1_fatal_stubs
	.balign 2
fm1_fatal_stubs:
	.rept 128
	[--sp] = {rets}
	call fm1_fatal_common
	.endr

	.section .text.fm1vec_common,"ax",@progbits
	.globl fm1_fatal_common
fm1_fatal_common:
	trigger
	[--sp] = {sp, ssp, usp, icfg, psr, rets, retx, rete, reti}
	[--sp] = {r15-r0}
	r0 = sp				/* frame: r0..r15, reti, rete, retx, rets(stub+6), psr, icfg, usp, ssp, sp, rets(orig) */
	call fm1_fault_c
1:	goto 1b

/* v1.3m (c2guard, 30 Nov 2026): the same 128 stubs and the common entry again, in RAM (.c1_text, copied with
 * .ram_text by fm1_cstart). After that copy fm1_irq_vec_ram() points all 128 vectors here, so a fault on either
 * core runs no flash code until fm1_fault_ram (fm1_cpu1.h, also RAM) has told the cores apart: core 1 records and
 * parks in RAM; core 0 goes on to fm1_fault_c (flash) as before. Each stub starts with the ETM trigger (it freezes
 * the branch trace before the stub's own call is traced), so 10 bytes a stub: VEC[n] = fm1_fatal_stubs_ram + 10*n,
 * the call leaves rets = stub + 10. */
	.section .c1_text.fault,"ax",@progbits
	.globl fm1_fatal_stubs_ram
	.balign 2
fm1_fatal_stubs_ram:
	.rept 128
	trigger
	[--sp] = {rets}
	call fm1_fatal_common_ram
	.endr
	.globl fm1_fatal_common_ram
fm1_fatal_common_ram:
	[--sp] = {sp, ssp, usp, icfg, psr, rets, retx, rete, reti}
	[--sp] = {r15-r0}
	r0 = sp				/* frame as fm1_fatal_common's: r0..r15, reti, rete, retx, rets(stub+10), psr, icfg, usp, ssp, sp, rets(orig) */
	call fm1_fault_ram
1:	goto 1b
