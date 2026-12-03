# P-Vox v1.3q (SMK-37 Elite only): knob and MIDI-CC edits stay after a fader has been moved

2 December 2026, Eastern Time (America/New_York). Built from the published v1.3p tree (repo HanzVolt/P-Vox main `ab4b26e`, source `0175d18`). **Hans has run v1.3q on hardware and reported it working.** The FM-1 stays at v1.3p; its flash page has the new look.

## 1. What v1.3q does (SMK-37 Elite only)

On the Elite, cutoff, resonance and the amp Attack, Decay, Sustain and Release can be set from the faders or from the knobs. In v1.3q the knob or MIDI CC you touch last sets the value, and the matching fader takes it back only when you really move that fader again. The filter-envelope knobs, preset loads and the faders themselves work as before. The FM-1 has no faders and is unchanged.

## 2. How it works, in plain words

A knob turn, or a MIDI CC, on cutoff, resonance or an amp A/D/S/R value releases that one fader. The fader takes the value back only when you really move it (the same steadied-median rule the bank switch already uses, so small ADC jitter does not take it back).

## 3. Source changes (Elite only; diff in `source-changes-elite-v1.3p-to-v1.3q.diff`)

- `smk37/firmware/src/poli_nav.c`: a macro `NAV_USER_EDIT(kind)` calls a board hook only for cutoff, resonance and the four amp slots. It is called in `poli_nav_knob` before `apply_kind`, and in `nav_cc_apply` only when `full_redraw` is set (that is `poli_nav_cc`, the MIDI path). It is not called by `poli_nav_patch_set` (preset load), by `poli_nav_cc_live` (the faders' own path), or by `poli_nav_reflect_slot`. With no board hook defined the macro does nothing.
- `smk37/firmware/src/volt.c`: defines the hook for the Elite (`POLI_NAV_USER_EDIT(k)` = `smk_fader_release(k)`).
- `smk37/firmware/board_smk37/poli_smk.h`: new `smk_fader_release(kind)`: disarm the fader, stop its live ramp (and the cutoff ramp), set its "last reading" to the position it has now. It disarms before the knob value is written, so the 1 ms tick cannot overwrite it.
- `smk37/host/test_knob_fader.c` and `smk37/host/Makefile`: the new host test (in `make test` and `make test-san`) and a `test-knob-fader-before` target (not part of `make test`).
- The FM-1 tree (`firmware/`, `host/`) is untouched; its `poli_nav.c` has no hook at all, which is the "empty stub" the plan asked for.

## 4. Host test evidence [M]

`test_knob_fader` runs the real `poli_smk_poll`, `smk_fader_ms_tick` and `smk_fader_release` from `poli_smk.h` with the real `poli_nav.c` and `polivoks_limited.c`; only the pad LEDs and the clock are stubbed. Amp envelope coefficients:

| Step (bank B, all four faders moved, knobs then turned +40) | A | D | S | R |
|---|---:|---:|---:|---:|
| Faders armed, engine = fader targets | 21264 | 18819 | 11023 | 1312 |
| Knob value written | 2108 | 2758 | 19842 | 492 |
| **v1.3p behaviour** (hook off), 1 ms later | 11686 | 10788 | 15432 | 902 |
| **v1.3p behaviour**, 61 ms later | 21264 | 18819 | 11023 | 1312 (back at the fader values) |
| **v1.3q**, 1 ms later | 2108 | 2758 | 19842 | 492 |
| **v1.3q**, 61 ms later | 2108 | 2758 | 19842 | 492 |

Also checked and passing (21 PASS lines in `test_knob_fader`):
- Jitter of ±5-6 ADC counts on released faders for 50 ms does not take them back.
- A real move re-takes only that fader; moving all four re-takes all four.
- MIDI CC 73 releases amp Attack; CC 74 releases cutoff; CC 71 releases resonance.
- Bank A: cutoff and resonance knobs hold for 400 ms (the cutoff glides to the knob value, not to the fader); a real fader move takes cutoff back.
- Must NOT release: `poli_nav_cc_live` (the faders' path), filter-envelope knobs, and a preset load (the arms stay and the faders overwrite the loaded value, as before).

The same test source with the hook off reproduces the v1.3p behaviour (`make test-knob-fader-before`).

Full suites [M]:
- Elite `make test`: **1000 PASS lines, 0 FAIL** (v1.3p: 979; +21 = the new test).
- Elite `make test-san`: **1013 PASS lines, 0 FAIL** (v1.3p: 992).
- FM-1 `make test`: **787 PASS lines, 0 FAIL**; `make test-san`: **800 PASS lines, 0 FAIL** (both identical to v1.3p; the FM-1 sources are unchanged).

Audio check [M, host render]: `render_presets` renders all 63 factory presets (A3 held 1.5 s, 2 s after release) from v1.3p and v1.3q sources. All 63 WAV SHA-256s and the level table are identical (the render comparison). That shows the audio path is unchanged when no knob or fader is touched; the board hook itself is not part of that render, and it is only called on a knob or CC edit.

## 5. Sizes, spare, RAM, CPU score [M]

| | Elite v1.3p | Elite v1.3q |
|---|---:|---:|
| volt.bin | 376,532 B | **376,820 B** (+288 B) |
| App slot | 619,520 B | 619,520 B |
| Spare (checked in the decrypted package, `flash_account-elite.txt`) | 242,988 B | **242,700 B** |
| Spare ≥ 512 B | yes | yes |
| RAM .data+.bss | 51,740 B | 51,740 B |
| Package .fwsc | 651,267 B | 651,267 B |
| CPU score (original `target_budget.py` fullpath, checker sha256 `80f18ee705c1682d30bf4fd87bfb08f68019a4d5d033a999050427616cdde424`, NEST 4, DIV_W 8) | 692 = 41 + 10 + 641 | **692 = 41 + 10 + 641** |

The CPU score is a static instruction count over `polivoks_render`, `uac_render_start` and `fm1_alnk0_irq`, not a cycle measurement. It does not change because the new code is in the main loop and the knob handler, not in the audio path. This is reported separately from flash.

## 6. Flash page

`Polivoks-Flash-SMK37-Elite-900-v1.3q.html` has a new 1980s Soviet poster look with Hans's P-VOX panel photo behind it. The flash button, 3 short steps and confirm box sit on the left; on the right a larger Drum sounds section has a drop zone (click or drag), a named list of the 8 USER slots, per-slot Choose file, lane and level menus, and SEND, PLAY and CLEAR buttons. All technical notes (hashes, sizes, history, licences) are in one collapsed Details section at the bottom. The embedded package, the flashing logic, the SysEx format and the drum-sound loader are byte-for-byte the same as before; the 23 offline simulations and 12 drum-sound checks pass, and the drum-sound SysEx frames match the previous page byte for byte for the same files [M, headless Chrome with a mock MIDI port].

## 7. Files in this folder

- `volt-smk37-900-v1.3q.bin` (376,820 B), `Polivoks-SMK37-Elite-900-v1.3q.fwsc` (651,267 B), `Polivoks-Flash-SMK37-Elite-900-v1.3q.html`, `SHA256SUMS-SMK37-v1.3q-smk37-900.txt`
- `source-changes-elite-v1.3p-to-v1.3q.diff`, `REPORT-v1.3q-knobfader-20261202.md`
- `LICENSE`, `NOTICE.txt`, `ATTRIBUTION.txt`

## 8. Status

Hans has run v1.3q on hardware and reported it working.
