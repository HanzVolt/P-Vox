# P-Vox v1.3n: AMP EG attack/decay/sustain/release back on screen + scope on more pages (FM-1 7869 and SMK-37 Elite 900)

LOCAL TEST BUILD, 1 Dec 2026, about 1:00 AM ET. Built from v1.3m (the released tree: repo tags v1.3m-7869-fm1 / v1.3m-smk37-900
= commit 0008830, identical sources to /workspace/scratch/pvox-v1.3m-c2guard-20261130) in a fresh copy at
/workspace/scratch/pvox-v1.3n-ampeg-20261201. v1.3m and earlier trees/artifacts not changed.
**Nothing was flashed, committed, pushed or released.** Tags: [M] measured, [E] estimate, [U] unknown until hardware.

## 1. Diagnosis (what Hans saw in v1.3m)
Measured with the host renderer and engine (proof-and-tools/diag/*.txt), v1.3k vs v1.3m, both boards, same results:
* The AMP EG window is still in the menu (SELECT roll: window 9 of 12, section AMP / УСИЛИТЕЛЬ, title AMP EG / ОГИБ. У),
  K1–K4 still map to SLOT_ATK_A / DEC_A / SUS_A / REL_A, the knobs still change the values, CC 73/75/79/72 too.
* The envelope still works in the sound: attack 0 → 90% in 12 ms, attack 90 → 1,132 ms; release 20 → 238 ms, release 90 →
  1,306 ms — identical in v1.3k and v1.3m. Values still save and load (saved 20/20/127/27, loaded back the same).
* **What was missing:** the page showed nothing about the envelope. In v1.3k the AMP EG page had no number rows either —
  the drawn shape was the only thing that showed A/D/S/R. v1.3l (my change, shipped in v1.3m) replaced that shape with the
  scope, so turning K1–K4 changed nothing visible (K2–K4: 0 pixels changed; K1: 21 px, only the edited-preset mark). It
  looked as if the amp envelope had been removed.
* **Cause:** firmware/src/poli_ui.c and smk37/firmware/src/poli_ui.c, `draw_amp_eg()` / `ampenv_paint_plot()` (v1.3l scope
  change, in commit 0008830 "P-Vox v1.3m …", tags v1.3m-7869-fm1 and v1.3m-smk37-900). **Both FM-1 and SMK-37.**
* Screens: screens/diagnosis-v1.3k-vs-v1.3m/ (AMP EG v1.3k vs v1.3m, both boards, EN/RU).

## 2. What changed in v1.3n (screen code only: poli_ui.c on both boards)
* **AMP EG**: title row with 1 / RPT as before; **ATTACK, DECAY, SUSTAIN, RELEASE** as bars with their numbers (same style as
  FILTER); under them, side by side, the **drawn envelope shape with its moving dot** (the v1.3k drawing, 106×55) and the
  **live oscilloscope** (106×55). K1–K4 edit A/D/S/R as always; the bars, numbers and shape follow the knobs.
* **Scope on more pages** (only where there was empty room; nothing moved off screen):

| Page | v1.3n | Why |
|---|---|---|
| FILTER | scope (unchanged since v1.3l) | — |
| AMP EG | shape + scope + A/D/S/R values | the fix |
| FILTER EG | A/D/S/R bars with numbers (tighter rows, as FILTER) + 216×55 scope | rows were centred in spare height |
| MIXER | 216×30 scope under EXT NO JACK | empty room |
| AMP MOD | 216×44 scope under KEY HOLD ON/OFF | empty room |
| GENERATOR I/II, MODULATOR, TO OSC, FILTER MOD, GLOBAL, MIDI | no scope | full: knobs, bars or switches use the height (FILTER MOD has under 24 px left) |
| EXTRAS windows (ARP, SEQ, DRUMS, delay, reverb…) and the save screen | no scope | not touched (own layouts, footer K1–K4 names) |

  Sizes above are the FM-1 host geometry [M]; the Elite uses the same rules.
* One poll (`poli_ui_ampenv_poll`, every 40 ms) now redraws the scope box of whichever of these pages is on screen; FILTER keeps
  its own. It skips while the preset bar, save screen or a message is up, and in silence once the flat line is shown (AMP EG:
  until the envelope dot is idle too).

## 3. Measured results
| | FM-1 v1.3m | FM-1 v1.3n | Elite v1.3m | Elite v1.3n |
|---|---|---|---|---|
| volt.bin | 368,540 B | **370,268 B** (+1,728) | 374,452 B | **376,260 B** (+1,808) |
| Spare in app slot (measure_flash.py) | 213,024 B | **211,296 B** | 245,068 B | **243,260 B** |
| RAM .data+.bss | 49,312 | **49,332** (+20) | 51,724 | **51,740** (+16) |
| Core 2 code (.c1_text) | 3,597 insns | **3,597** (same) | 3,599 | **3,599** (same) |
| FORM score (original target_budget.py, fullpath) | 632 | **632** (same) | 635 | **635** (same) |
| make test | 755 | **762 PASS, 0 FAIL** | 939 | **940 PASS, 0 FAIL** |
| make test-san | 768 | **775 PASS, 0 FAIL** | 952 | **953 PASS, 0 FAIL** |
| Boot suite | 35 | **35 PASS** | 35 | **35 PASS** |
| Flash page checks | 35/35 | **35/35** (23/23 sims, 12/12 drum) | 35/35 | **35/35** |

* FORM score separately from flash: unchanged because only main-loop screen code changed; fm1_alnk0_irq (41),
  uac_render_start (10) and polivoks_render (581 / 584) are identical (score-v1.3n.txt). Spare ≥ 512 B: yes.
* Audio: 63 factory preset renders sha256-identical to v1.3m on both boards; the 9 make-test WAVs per board byte-identical.
  Stress harness (16 runs): all rc=0, no underruns, no UBSan traps, deterministic fields identical to v1.3m.
* New tests: FM-1 test_parity C_amp_adsr_k1..k4 (each knob changes its value row and the shape), C_scope_mixer /
  C_scope_filter_eg / C_scope_amp_mod (a held key moves the scope from the poll, 0 px outside its box, no blit in silence);
  C_amp_scope / C_amp_scope_silent now on the 106×55 scope box. Elite test_border amp_adsr_values_and_shape.
* Diagnostic program re-run on v1.3n: AMP EG K1–K4 change 423 / 280 / 266 / 212 px; DSP and save/load as in v1.3k.

## 4. Redraw cost and audio safety
* Audio side unchanged (the v1.3l capture, 4-instruction loop in the interrupt; nothing new in the interrupt or on core 2).
* [E] LCD traffic while sound plays, one page at a time, 25 Hz: AMP EG 240×55 = 26.4 KB/frame (v1.3m: 240×120 = 57.6 KB, so
  less than before), FILTER EG 26.4 KB, AMP MOD ~21 KB, MIXER ~14 KB → at most ~0.66 MB/s. At ~40 MHz SPI about 5 ms of
  each 40 ms. AMP EG paints the shape and the scope in that strip; CPU for the shape is a few hundred pixel steps.
* [U] frame rate and tearing on the real panels; readability of the 30 px MIXER scope.

## 5. Files
* Polivoks-Flash-FM1-7869-v1.3n.html, Polivoks-Flash-SMK37-Elite-900-v1.3n.html
* Polivoks-FM1-7869-v1.3n.fwsc, volt-fm1-7869-v1.3n.bin, Polivoks-SMK37-Elite-900-v1.3n.fwsc, volt-smk37-900-v1.3n.bin
* SHA256SUMS-FM1-v1.3n-7869-fm1.txt, SHA256SUMS-SMK37-v1.3n-smk37-900.txt, SHA256SUMS.txt (everything)
* source-changes-v1.3m-to-v1.3n.diff (poli_ui.c ×2, test_parity.c, test_border.c); proof-and-tools/apply_v13n.py
* screens/: side-by-side/ (v1.3m vs v1.3n: AMP EG, FILTER EG, MIXER, AMP MOD × EN/RU × both boards),
  device-*/all-pages/ (all 12 windows EN/RU), device-*/amp-eg-sounds/ (AMP EG and FILTER with Saw Lead, Square Lead,
  Rough Reese res 127, Sub Bass), device-*-all-pages-*-sheet.png, diagnosis-v1.3k-vs-v1.3m/, page/
* LICENSE, NOTICE.txt, ATTRIBUTION.txt kept.
