# P-Vox v1.3m: core 2 guard for flash saves, fuller CORE 2 OFF report, cutoff glide (FM-1 and SMK-37 Elite, EN and RU)

LOCAL TEST BUILD, 30 Nov 2026, about 1:40 AM ET. Built from v1.3l in a fresh copy at
/workspace/scratch/pvox-v1.3m-c2guard-20261130. The v1.3l tree and artifacts were not changed (the v1.3l SHA256SUMS still
check OK). **Nothing was flashed, committed, pushed or released.**

Tags: [M] measured on the host or the build, [E] estimate, [U] unknown until it runs on hardware.

## 1. In plain words
1. **Saving to flash now pauses the second core first.** Before any flash erase or write (the "last used" save about 3 s
   after a preset change, preset/sequence saves, drum sound loads, updates) the sound fades out over one 5.8 ms block,
   the second core gets no new work, and the save waits until the second core has finished its current block (at most
   8 ms; if it never finishes it is switched off as before). Then the save runs. 0.1 s after the last write the second
   core starts again, and once fresh reverb/delay sound is ready the sound fades back in. A run of writes (a drum sound
   load) is one pause, not one per write.
2. **If the second core still stops, everything it does from then on runs from RAM** (the crash stubs, the handler and
   the park loop), so it can't run flash code while the flash is switched off. It now reads its own EMU register
   (v1.3l read the main core's by mistake).
3. **CORE 2 OFF now tells you more.** On the REVERB and DELAY pages a report replaces the bars (shown only while core 2
   is off): PC, return address, stack pointer, vector, DBG and EMU registers, the last 4 branch addresses (ETM), number of
   faults, job number, seconds since power-on, stack bytes used, and FLASH WRITING / FLASH n MS BEFORE / FLASH NONE. A hang
   (no fault) shows HUNG IN JOB or HUNG WAITING and its PC. Bad mailbox reads, if any, show as BAD READS n. The first fault
   is kept, later ones only counted. Other pages keep the short "CORE 2 OFF F…" line.
4. **Automatic restart of the second core: built, OFF** (PV_C2_RESTART 0). Not chosen because it is not "clean": a restart
   would hide the very fault we want you to photograph, and restarting a core that misread at 360 MHz is not tested on
   hardware. The ON variant (3 tries, 2 s apart, re-runs the self-test, empties the effect lines first) compiles and passes
   the build checks on both boards (proof-and-tools/build-restart-variant-ON.log) but is not packaged.
5. **Cutoff glide.** Turning CUTOFF or sending CC 74 glides to the new value (one pole, 23 ms), stepped once a real ms by the
   1 kHz timer, not in the audio. Preset loads, patch sets and power-on set the cutoff at once. Envelope, LFO, key tracking
   and resonance untouched. The Elite's cutoff fader keeps its own ramp (the knob glide stops if the fader takes over).
6. No sound change apart from the glide: all 63 factory presets bit-identical to v1.3l.

## 2. Measured results
| | FM-1 v1.3l | FM-1 v1.3m | Elite v1.3l | Elite v1.3m |
|---|---|---|---|---|
| volt.bin | 364,224 B | **368,540 B** (+4,316) | 370,428 B | **374,452 B** (+4,024) |
| Spare in app slot (measure_flash.py) | 217,340 B | **213,024 B** | 249,092 B | **245,068 B** |
| RAM .data+.bss | 49,176 | **49,312** (+136) | 51,492 | **51,724** (+232) |
| Core 2 code (.c1_text, RAM) | 3,139 insns / 9,208 B | **3,596 / 10,644 B** | 3,142 / 9,212 B | **3,600 / 10,652 B** |
| FORM score (original target_budget.py) | 632 | **632** | 635 | **635** |
| make test | 721 PASS | **755 PASS, 0 FAIL** (+21 guard, +13 glide) | 904 PASS | **939 PASS, 0 FAIL** (+21, +13, +1 split CC 74 check) |
| make test-san | 734 PASS | **768 PASS, 0 FAIL** | 917 PASS | **952 PASS, 0 FAIL** |
| Boot suite (make test_boot) | 35 | **35 PASS** | 35 | **35 PASS** |
| Flash page checks | 35/35 | **35/35** | 35/35 | **35/35** |

* Size split [M]: core 2 changes alone (scoring tree without the glide) FM-1 368,356 B / Elite 374,204 B, i.e. +4,132 / +3,776
  over v1.3l; the glide adds +184 / +248 B. Spare ≥ 512 B: yes (213,024 / 245,068).
* **FORM score, separately** [M] (score-v1.3m.txt; checker sha 80f18ee7…e424): core 2 changes alone 632 / 635 (+0), glide
  alone +0, together 632 / 635. Why +0: the score counts fm1_alnk0_irq + uac_render_start + polivoks_render. The core 2
  change in the audio interrupt is one test-and-return ("no new job while a save is on"), not a loop, so the checker's loop
  term is unchanged (41); the glide runs in the 1 kHz timer interrupt, which the score does not count, and polivoks_render
  is untouched (581 / 584).
* build.py checks all pass on both boards: .ram_text no calls; .c1_text every direct call inside it, no XIP address, now **2**
  indirect calls (the job call, as before, plus the RAM handler's call to the flash report for a MAIN-core fault, through a
  pointer in RAM); register access in hal/ only.
* **Audio**: 63 factory preset renders sha256-identical to v1.3l on both boards (render-compare.txt); the 9 make-test WAVs per
  board byte-identical to the v1.3l tree (host-wav-compare.txt). Static knobs = identical; only a moving cutoff knob/CC differs.
* **UI unchanged while core 2 runs**: FM-1 shot_xtra, 28 frames EN+RU, byte-identical to v1.3l (ui-unchanged-compare.txt).
* **Stress harness** (v1.3l stress.c unchanged; reverb+arp+drums; 4 configs × optimised/UBSan × 2 boards = 16 runs): all rc=0,
  late 0, badidx 0, limited 0, underrun 0, no UBSan traps; every deterministic field identical to v1.3l (stress/).
* **New host tests** (both boards, in make test and make test-san):
  * test_c2guard (21 checks): a write starting while core 2 is busy → output faded to 0 and core 2 idle before the write; no
    job handed during the write or the 0.1 s pause; fade-in only after 2 fresh mixed halves; **0 late halves**, core 2 still
    running; largest sample step 32 on an 8000 signal (no click; a hard mute would be 8000); silent while held; 20 writes 40 ms
    apart → one fade-out (one pause); nested save = one guard; a preset-load mute stays on; no wait before the audio runs;
    a hang during the wait → core 2 held, output restored.
  * test_cutglide (13 checks): 63.2 % reached after 24 ms (one pole, 23 ms); lands exactly; resonance/drive untouched; one
    7-bit step (196 units = 57.4 cents) now arrives as ≤ 8 units (2.3 cents) per ms; knob turn glides; preset load snaps and
    drops the glide; same value starts nothing; a new value mid-glide continues smoothly.
* **Tests changed because behaviour changed** (the glide): test_nav k1_cutoff and the 4 encoder-acceleration checks now read
  the cutoff after the glide lands (polivoks_cut_settle); Elite test_fader_cut "cc74_snaps"/"cc74_zero_snaps" became
  cc74_glides + cc74_reaches + cc74_zero_reaches; Elite test_pad_spectrum "cc74_still_snaps" became cc74_reaches. Same values
  checked, after the 23 ms glide.

## 3. Glide before/after (Acid 303, resonance 127, cutoff 0 → 127 over 4 s, E3 held) [M, host]
proof-and-tools/glide/: acid303-res127-sweep-before-v1.3l-{fm1,elite}.wav and -after-v1.3m-{fm1,elite}.wav (render_sweep_v13m.c,
256-frame halves as the device, the 1-ms glide tick between halves).
| | cutoff changes the engine saw | per change (median) | largest |
|---|---|---|---|
| v1.3l | 126 | 196 units = 57.4 cents | 392 units = 114.8 cents |
| v1.3m | 700 | 34 units = 10.0 cents | 90 units = 26.4 cents |
(4096 units = 1 octave; same on both boards.)

## 4. Screens (host frames from the real UI code, SIMULATED report values — no fault was run)
screens/fm1, screens/elite: EN and RU × REVERB and DELAY × 3 cases: c1 = a fault at PC 00000002 three seconds after a save
(the case you saw), c2 = a fault during a write with 3 faults and 2 bad reads, c3 = a hang inside a job; c0 = REVERB with
core 2 running (unchanged). Sheets: fm1-c2panel-sheet.png, elite-c2panel-sheet.png. The panel uses the 5×7 font without the
bold (the bold face fills Ж, Ш, Щ and Ф solid). screens/page: the flash pages and their new v1.3m facts row.

## 5. How the guard works (technical)
* fm1_flash.h: fl_erase4k / fl_write call FL_C2_BEGIN / FL_C2_END (no-ops in the loader). platform.c defines them →
  fl_c2_guard.h fl_c2_begin / fl_c2_end, with a nesting depth (area_save's erase+writes = one guard). platform_poll calls
  fl_c2_poll for the delayed resume.
* poli_c2fx.c: xf_jobs_hold (checked in xf_isr_mix right after `if (!xf_run) return;` — no job, no late count);
  xf_flash_quiet (hold jobs, wait ≤ 8 ms for fm1_cpu1_idle, else hang snapshot + hold = HELD); xf_flash_resume.
* Fault path: fm1_vec.S .c1_text.fault: 128 RAM stubs (trigger; push rets; call), fm1_fatal_common_ram → fm1_fault_ram
  (fm1_cpu1.h, .c1_text). fm1_irq_vec_ram() switches the 128 vectors to the RAM stubs right after .ram_text/.c1_text are
  copied (before the top of RAM is locked and before core 2 starts). Core 1 (sp inside its stacks): first fault recorded
  (ETM_PC0..3 read first, vec, pc=reti, rets, rete, retx, psr, sp, DBG_MSG, EMU_MSG 0x1EEF2D4, ms, flash busy/ms-since,
  job), count, csync, park in RAM. Core 0: on to fm1_fault_c (flash) as before, through a RAM pointer. Core 1's ETM is
  enabled at its entry (ETM_CON 0x1EEF3C0 |= 1). Core 1's whole 3,072-B stack area is marked at start; the stack used is
  counted from the marks. A hang records PCRS (0x1EEF27C) and the mailbox state before core 0 holds it.
* Not guarded: flash READS (st_read, used by the drum-sample prefetch during playback). Guarding them would stall drum
  playback; core 2's code and handler are RAM-only now, so a read with XIP off can no longer send a core-2 fault into
  flash code. Listed as an unknown below.

## 6. Hardware unknowns [U]
1. Whether the v1.3l CORE 2 OFF F00000002 was caused by the flash save at all (rank 2 of the diagnosis). The guard removes
   that path; a 360 MHz misread (rank 1) or an outside writer (rank 3) would still show — the new report should tell them apart.
2. Core 1's own register addresses (EMU_MSG 0x1EEF2D4, PCRS 0x1EEF27C, ETM_CON 0x1EEF3C0, ETM_PC0..3 0x1EEF3C4..) come
   from the SDK's per-core layout (+0x200); not read back on the unit.
3. Whether `trigger` freezes core 1's ETM before the stub's own branches, i.e. whether ETM shows the 4 branches before
   the fault or the handler's own. Whether core 1's ETM keeps running after it is enabled at its entry.
4. How long the sound dip at a save lasts on the unit [E ≈ 0.2 s: fade 6–12 ms + core-2 wait ≤ 8 ms + the erase/write
   (~45 ms per 4 KiB erase [E]) + 0.1 s + fresh wet ≤ 12 ms + fade-in 6 ms], and whether it is less noticeable than the
   v1.3l behaviour (interrupts were already off during an erase).
5. Whether flash reads with XIP off (drum-sample prefetch) can disturb core 1 in some other way.
6. The glide's feel on the panel knob and CC 74 (23 ms), and whether 23 ms is long enough to hide the steps on the real
   filter at high resonance.
7. Automatic restart (OFF): untested on hardware; not recommended until runs 1–4 are back.

## 7. Files
* Polivoks-Flash-FM1-7869-v1.3m.html, Polivoks-Flash-SMK37-Elite-900-v1.3m.html (in-page checks 35/35 / 35/35; 23/23
  simulations; 12/12 drum-sound checks)
* Polivoks-FM1-7869-v1.3m.fwsc, Polivoks-SMK37-Elite-900-v1.3m.fwsc, volt-fm1-7869-v1.3m.bin, volt-smk37-900-v1.3m.bin
* TEST-PLAN-for-Hans.md (4 runs)
* source-changes-v1.3l-to-v1.3m.diff (HAL ×2: fm1_vec.S, fm1_irq.h, fm1_cpu1.h, fm1_flash.h; src ×2: fl_c2_guard.h new,
  platform.c, poli_c2fx.c, poli_xtra.c/.h, poli_ui.c, polivoks_limited.c, polivoks.h, poli_nav.c, volt.c; Elite poli_smk.h;
  host tests and Makefiles)
* proof-and-tools/: build logs (and the restart-ON variant), flash accounting, score_v13m.py + score-v1.3m.txt, make test /
  test-san / test_boot logs, render shas, host WAV compare, stress/, glide/, shot_c2panel.c, page maker / checks / shots.
* LICENSE, NOTICE.txt, ATTRIBUTION.txt kept (all new code is original; no third-party code added).
* Scratch: scoring tree without the glide /workspace/scratch/pvox-v1.3m-c2only-score-20261130; restart-ON compile check
  /workspace/scratch/pvox-v1.3m-restart-variant-20261130 (neither packaged).
