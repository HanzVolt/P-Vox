# P-Vox v1.3p: envelope repeat follows Attack, Decay and Sustain

1 December 2026, Eastern Time (America/New_York). Built from v1.3o (repo HanzVolt/P-Vox main `64a334a`; tags v1.3n-7869-fm1 / v1.3o-smk37-900) in a fresh copy at `/workspace/scratch/pvox-v1.3p-rpt-eg-20261201`. Earlier trees were not changed. Hans typed "yes, code it" and later "push to GitHub".

## 1. What this build does, in plain words

Each filter and amp envelope has a Repeat switch (RPT). With Repeat on and the key held, the envelope now follows Attack, Decay and Sustain: Attack sets the rise, Decay sets the fall, and Sustain sets the valley of the cycle (Sustain at 0 is a full 0-to-peak triangle; Sustain at or above the peak holds the peak). Release is not used while the key is held; it acts on key-off, as it already did.

Factory presets 46 (Repeat Pulse), 47 (Повтор Бас) and 56 (F Repeat) have Repeat already on, and they now follow their knobs. The one-shot path (Repeat off) is the same source as v1.3o.

Everything from v1.3o stays. The FM-1 already had the v1.3n screen work (AMP EG with ATTACK, DECAY, SUSTAIN and RELEASE, the envelope drawing and the live oscilloscope). The Elite already had that work plus the v1.3o key transpose (with SEQ on, PLAY running and REC off, a key transposes the running sequencer so the pattern's lowest note lands on that key). Both boards keep those features as they were.

Hans has run v1.3p on hardware and reported it working.

## 2. What changed (both boards)

In `firmware/src/polivoks_limited.c` and `smk37/firmware/src/polivoks_limited.c`, the Repeat branch of `poli_eg` uses the same RC attack (peak 26000) and RC decay as a one-shot. Sustain is the valley. The non-repeat branch is unchanged.

The host test `host/test_rpt_eg.c` (and the Elite copy) sweeps Attack, Decay, Sustain and Release with Repeat on and off. Two existing host tests needed a one-line setup change so they still match the new valley and a short Q15 drain on key-off (`test_voice.c`, `test_safety.c`); the product path those tests cover is unchanged.

## 3. Sizes, spare, CPU score [M]

All figures below are measured. CPU score is the original `target_budget.py` fullpath count (checker sha256 `80f18ee705c1682d30bf4fd87bfb08f68019a4d5d033a999050427616cdde424`, NEST 4, DIV_W 8): `fm1_alnk0_irq` + `uac_render_start` + `polivoks_render` expanded. It is a static instruction count, not a cycle measurement.

| | FM-1 v1.3n | FM-1 v1.3p | Elite v1.3o | Elite v1.3p |
|---|---:|---:|---:|---:|
| volt.bin | 370,268 B | 370,364 B (+96 B) | 376,388 B | 376,532 B (+144 B) |
| App slot | 581,564 B | 581,564 B | 619,520 B | 619,520 B |
| Spare | 211,296 B | 211,200 B | 243,132 B | 242,988 B |
| Spare ≥ 512 B | yes | yes | yes | yes |
| RAM .data+.bss | 49,332 B | 49,332 B | 51,740 B | 51,740 B |
| Package .fwsc | 610,139 B | 610,139 B | 651,267 B | 651,267 B |
| Identity | FM-1_7869 | FM-1_7869 | SMK-37 Elite_900 | SMK-37 Elite_900 |
| CPU score | 632 = 41 + 10 + 581 | 694 = 41 + 10 + 643 | 635 = 41 + 10 + 584 | 692 = 41 + 10 + 641 |

The CPU-score rise is from the Repeat branch of `poli_eg` (49 to 78 instructions; the function is used twice). The static counter adds both sides of a forward branch. RAM is unchanged.

## 4. Tests [M]

- `make test` (FM-1): **787 PASS lines, 0 FAIL**.
- `make test-san` (FM-1, undefined-behaviour sanitizer): **800 PASS lines, 0 FAIL**.
- `make test` (Elite): **979 PASS lines, 0 FAIL**.
- `make test-san` (Elite, undefined-behaviour sanitizer): **992 PASS lines, 0 FAIL**.

The new `test_rpt_eg` is included in those counts. Host measurements with Repeat on, 44.1 kHz, 1 s hold: with Attack at 0, Decay at 0 and Sustain at 0 the cycle is 30.249 ms, envelope 0 to 26000; raising Attack or Decay lengthens the cycle; raising Sustain raises the valley; Release does not change the held cycle. With Repeat off, the envelopes still follow the knobs as before.

## 5. Packages

Under `/workspace/artifacts/pvox-v1.3p-rpt-eg-20261201/`:

- `volt-fm1-7869-v1.3p.bin` — 370,364 B, SHA-256 `7ec900f7739efa49b2695391d3f9d75b3519d7b76f076923437989d97b1d922f`
- `Polivoks-FM1-7869-v1.3p.fwsc` — 610,139 B, SHA-256 `9c200e19f992e360ce922fb06cc97a3747626845c309b1af061527249c4d66dd`
- `Polivoks-Flash-FM1-7869-v1.3p.html` — SHA-256 `639b2df1610cff649fa1a2707e9ab916c630a8bea27a1a74c48a9eac3ec9cc8f`
- `volt-smk37-900-v1.3p.bin` — 376,532 B, SHA-256 `0bd4e0ceb2c76786dbc7b61fd2b91fa71eeccacaf6d5156ba676a366be18586c`
- `Polivoks-SMK37-Elite-900-v1.3p.fwsc` — 651,267 B, SHA-256 `7f692e03ec2f35cee1a6a655342e17d74ca2df2f742a1fe3c89c750956a1e387`
- `Polivoks-Flash-SMK37-Elite-900-v1.3p.html` — SHA-256 `c7f2a341a1fa793b26e7e4c83fec694c4ffc4db3c8cf72db99f2023a06f2ac52`
- `SHA256SUMS-FM1-v1.3p-7869-fm1.txt`, `SHA256SUMS-SMK37-v1.3p-smk37-900.txt`, `SHA256SUMS.txt`
- `source-changes-fm1-v1.3n-to-v1.3p.diff`, `source-changes-elite-v1.3o-to-v1.3p.diff`
- `proof-and-tools/` — build, test, score and flash-account logs
- `LICENSE`, `NOTICE.txt`, `ATTRIBUTION.txt`

A publish script and both boards' release notes are prepared under the same folder, and are **not run** by the prep step.

## 6. How to flash

Open the matching flash page in desktop Chrome or Edge, connect the unit by USB, tick the box, press flash, and allow MIDI SysEx. The page should report identity FM-1_7869 or SMK-37 Elite_900.
