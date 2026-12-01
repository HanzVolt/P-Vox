# P-Vox v1.3o: SMK-37 Elite sequencer follows the keys

1 December 2026, about 1:30 AM Eastern Time (America/New_York). Built from v1.3n (repo HanzVolt/P-Vox main `aac0980`; tags v1.3n-7869-fm1 / v1.3n-smk37-900) in a fresh copy at `/workspace/scratch/pvox-v1.3o-smktranspose-20261201`. v1.3n and earlier trees were not changed. Hans typed "Yes build it". Nothing was committed to origin, pushed, released, or flashed.

## 1. What was wrong, in plain words

On the FM-1, with SEQ on, PLAY running and REC off, a key transposes the whole sequencer line so the pattern's lowest note lands on that key. The stored steps are not rewritten. The offset stays after you let go. Those keys do not play the voice. The screen can show TR and the number of semitones.

On the Elite in v1.3n that rule was already in the engine, and a MIDI note on the receive channel already followed it. A press on the 37 keys did not. The keybed uses its own function, `xtra_keys_smk`, and that function never called the transpose code. The key played the voice, and the running line stayed in the original key. There is no setting on the unit that turns this on. It was a gap in the Elite key path, present since the v1.1 source drop (25 Nov 2026) and still in v1.3n.

## 2. What changed (Elite only)

In `smk37/firmware/src/poli_xtra.c`, `xtra_keys_smk` now uses the same rule as the FM-1 `xtra_keys` path, with Elite note numbers (base 60 + key + octave, all 37 keys). SEQ on, PLAY running, REC off, ARP off; not on the DRUM STEP or PERFORM pages. The function returns 0 so the voice does not play those keys. The existing TR display is unchanged.

The host test `smk37/host/test_seq_tr.c` (from the 22 Nov 2026 scratch that first wrote this block, but was never published) is back in the Elite Makefile.

The FM-1 source tree (`firmware/`) is byte-identical to v1.3n [M]. No FM-1 package was built.

No new on-screen labels were added. Nothing says "added", "enhancement", or "LOCAL TEST BUILD" in the new v1.3o text.

## 3. Sizes, spare, CPU score [M]

All figures below are measured, unless marked otherwise. CPU score is the original `target_budget.py` fullpath count (checker sha256 `80f18ee705c1682d30bf4fd87bfb08f68019a4d5d033a999050427616cdde424`, NEST 4, DIV_W 8): `fm1_alnk0_irq` + `uac_render_start` + `polivoks_render` expanded.

| | Elite v1.3n | Elite v1.3o |
|---|---:|---:|
| volt.bin | 376,260 B | 376,388 B (+128 B) |
| App slot | 619,520 B | 619,520 B |
| Spare | 243,260 B | 243,132 B |
| Spare ≥ 512 B | yes | yes |
| RAM .data+.bss | 51,740 B | 51,740 B |
| Package .fwsc | 651,267 B | 651,267 B |
| Identity | SMK-37 Elite_900 | SMK-37 Elite_900 |
| CPU score | 635 = 41 + 10 + 584 | 635 = 41 + 10 + 584 |

CPU score is unchanged because the change is in the key scan (the main loop), not the audio path. The 128 B growth is the new branch in `xtra_keys_smk`.

## 4. Tests [M]

- `make test` (Elite): **954 PASS lines, 0 FAIL**. (v1.3n was 940; the extra 14 are `test_seq_tr`, all passed, including under the default optimiser.)
- `make test-san` (Elite, undefined-behaviour sanitizer): **967 PASS lines, 0 FAIL**. (v1.3n was 953; again +14 from `test_seq_tr`. `test_seq_tr_san` also 14/14.)
- Boot suite (`make test_boot`): **35 of 35 pass**, 0 fail.
- Factory render: **63 of 63** preset WAVs are SHA-256 identical to the v1.3n Elite renders.
- Stress (same 4 configs as v1.3n, opt and UBSan): all 8 runs exit 0. Musical counts (halves, hits, peaks, underruns, limited) match v1.3n Elite. Only host job+copy timings differ, which is host scheduling, not the sound.
- Flash page offline checks (headless Chrome, file://, no device): **35 of 35 pass**. Simulations: **23 / 23** passed. Drum-sound checks: **12 / 12** passed. No MIDI was sent to a device.

Nothing here was tried on hardware.

## 5. Packages

Under `/workspace/artifacts/pvox-v1.3o-smktranspose-20261201/`:

- `volt-smk37-900-v1.3o.bin` — 376,388 B, SHA-256 `3c61d07ecf31ff8e56f7458ddd8a52a8fe03527ba9dd443c911aec59fbaeb58a`
- `Polivoks-SMK37-Elite-900-v1.3o.fwsc` — 651,267 B, SHA-256 `7e1366fd7674e799ad537336581197f86a65c66fd888650af3da7e6ebc73f3ab`
- `Polivoks-Flash-SMK37-Elite-900-v1.3o.html` — SHA-256 `83baa041a4e21c1c89cb8983a48466725d974faa9cb910b549a266a0460f7abe`
- `SHA256SUMS-SMK37-v1.3o-smk37-900.txt`, `SHA256SUMS.txt`
- `source-changes-v1.3n-to-v1.3o.diff`
- `proof-and-tools/` — build, test, score, flash-account, render, stress, and page-check logs
- `LICENSE`, `NOTICE.txt`, `ATTRIBUTION.txt`

A publish script and Elite release notes are prepared under the same folder, and are **not run**. Two local commits sit only in the fresh scratch (not pushed): the source change, and a hub-text commit that points the SMK-37 installer at the v1.3o flash page. The FM-1 hub fields still point at v1.3n.

## 6. How to flash (when Hans says so)

Not authorised yet. When it is: open `Polivoks-Flash-SMK37-Elite-900-v1.3o.html` in desktop Chrome or Edge, connect the SMK-37 Elite by USB, tick the box, press flash, and allow MIDI SysEx. The page should report identity SMK-37 Elite_900.
