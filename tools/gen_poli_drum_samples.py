#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# (This script is GPL-3.0-only. The WAV/AIF inputs are NOT: see ATTRIBUTION.txt.)
"""Encode Hans's 22 unique drum one-shots as 16 kHz mono IMA-ADPCM (trim -50 dBFS,
mid fold with makeup). Writes firmware/src/poli_drum_smp_data.inc.
Usage: gen_poli_drum_samples.py [--check]
"""
from __future__ import annotations
import hashlib, json, math, os, struct, subprocess, sys, wave
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "drums"
OUT = ROOT / "firmware" / "src" / "poli_drum_smp_data.inc"
# Order is the instrument index (0..21). Do not change without bumping the firmware tables.
NAMES = [
    "008_Kick_-_DELECTFUTURE_Zenhiser.wav",
    "047_Long_Trance_Kick_-_VTRANCEK_Zenhiser.wav",
    "MdL_kick_impact.wav",
    "ULTRA_808_kick_01.wav",
    "ULTRA_808_kick_09.wav",
    "KSHMR_Stomp_03.aif",
    "V_RIOT_snare_acoustic_01.wav",
    "KSHMR_sok5_snare_hard_stark.wav",
    "KSHMR_sok5_snare_acoustic_heavy_sizzle.wav",
    "KSHMR_sok5_snare_tight_solid_circuit.wav",
    "KRNE_Propane_Bamboo_Snare.wav",
    "VCI_Clap_22.wav",
    "SS_BR_Clap_02.wav",
    "SH_Hat.wav",
    "TH_Open_Hat_08.wav",
    "SD_Ride_vel2.wav",
    "Lev_Tom_001.wav",
    "Lev_Tom_005.wav",
    "Lev_Tom_026.wav",
    "Lev_Tom_052.wav",
    "EK_percussion_tomhi.wav",
    "Taiko_Drum_07.wav",
]
RATE = 16000
THRESH = 10 ** (-50 / 20)
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
        97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
        724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
        4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
        18500, 20350, 22385, 24623, 27086, 29794, 32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, **kw)
    if r.returncode != 0:
        raise RuntimeError((r.stderr or b"").decode("utf-8", "replace")[-2000:])
    return r


def ffprobe(path):
    r = run(["ffprobe", "-v", "error", "-print_format", "json", "-show_streams", str(path)])
    return json.loads(r.stdout.decode())


def decode_stereo(path):
    info = ffprobe(path)
    st = info["streams"][0]
    sr, ch = int(st["sample_rate"]), int(st["channels"])
    r = run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-c:a", "pcm_f32le", "pipe:1"])
    x = np.frombuffer(r.stdout, dtype="<f4")
    if ch > 1:
        x = x.reshape(-1, ch)
    return x, sr, ch


def mid_fold(x):
    if x.ndim == 1:
        mid = x.astype(np.float64)
        peak_ch = float(np.max(np.abs(mid))) if mid.size else 0.0
        peak_mid = peak_ch
    else:
        l, r = x[:, 0].astype(np.float64), x[:, 1].astype(np.float64)
        peak_ch = max(float(np.max(np.abs(l))) if l.size else 0.0, float(np.max(np.abs(r))) if r.size else 0.0)
        mid = 0.5 * (l + r)
        peak_mid = float(np.max(np.abs(mid))) if mid.size else 0.0
    makeup = 1.0
    if peak_mid > 0 and peak_ch > peak_mid:
        makeup = peak_ch / peak_mid
        mid = mid * makeup
    pk = float(np.max(np.abs(mid))) if mid.size else 0.0
    if pk > 1.0:
        mid = mid / pk
        makeup /= pk
    return mid.astype(np.float32), makeup


def resample(x, sr_in, sr_out):
    if sr_in == sr_out:
        return x.astype(np.float32)
    raw = run([
        "ffmpeg", "-v", "error", "-f", "f32le", "-ar", str(sr_in), "-ac", "1", "-i", "pipe:0",
        "-af", "aresample=resampler=soxr:precision=28", "-ar", str(sr_out), "-f", "f32le", "pipe:1",
    ], input=np.ascontiguousarray(x, dtype="<f4").tobytes()).stdout
    return np.frombuffer(raw, dtype="<f4")


def trim50(x, sr, pre_ms=5.0, post_ms=20.0, fade_ms=5.0):
    a = np.flatnonzero(np.abs(x) > THRESH)
    if a.size == 0:
        return x[:0]
    lo = max(0, int(a[0]) - int(round(sr * pre_ms / 1000.0)))
    hi = min(len(x) - 1, int(a[-1]) + int(round(sr * post_ms / 1000.0)))
    y = x[lo:hi + 1].copy()
    n = int(round(sr * fade_ms / 1000.0))
    if n > 1 and y.size >= 2 * n:
        w = 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)
        y[:n] *= w
        y[-n:] *= w[::-1]
    return y


def to_s16(x):
    y = np.rint(np.clip(x, -1.0, 1.0) * 32767.0).astype(np.int32)
    return np.clip(y, -32768, 32767).astype(np.int16)


def ima_step(code, pred, idx):
    st = STEP[idx]
    d = st >> 3
    if code & 4: d += st
    if code & 2: d += st >> 1
    if code & 1: d += st >> 2
    pred = pred - d if code & 8 else pred + d
    pred = max(-32768, min(32767, pred))
    idx = max(0, min(88, idx + IDX[code & 7]))
    return pred, idx


def ima_encode_greedy(pcm):
    if len(pcm) % 2:
        pcm = list(pcm) + [0]
    else:
        pcm = list(pcm)
    pred = idx = 0
    out = bytearray()
    for i in range(0, len(pcm), 2):
        nibs = []
        for s in (pcm[i], pcm[i + 1]):
            best = None
            for c in range(16):
                p, ix = ima_step(c, pred, idx)
                err = (s - p) * (s - p)
                if best is None or err < best[0] or (err == best[0] and c < best[3]):
                    best = (err, p, ix, c)
            pred, idx, c = best[1], best[2], best[3]
            nibs.append(c)
        out.append((nibs[1] << 4) | nibs[0])
    return bytes(out), len(pcm)


def emit():
    blobs = []
    meta = []
    off = 0
    for name in NAMES:
        path = SRC / name
        if not path.exists():
            sys.exit(f"missing {path}")
        raw = path.read_bytes()
        sha = hashlib.sha256(raw).hexdigest()
        stereo, sr, ch = decode_stereo(path)
        mid, makeup = mid_fold(stereo)
        y = resample(mid, sr, RATE)
        y = trim50(y, RATE)
        pcm = to_s16(y)
        blob, ns = ima_encode_greedy(pcm.tolist())
        meta.append(dict(name=name, sha256=sha, src_sr=sr, ch=ch, makeup=makeup,
                         nbytes=len(blob), nsamp=ns, offset=off, file_bytes=len(raw)))
        blobs.append(blob)
        off += len(blob)
        print(f"  {name}: {len(blob)} B, {ns} samples, makeup {makeup:.3f}")
    payload = b"".join(blobs)
    lines = [
        "/* SPDX-License-Identifier: GPL-3.0-only */",
        "/* Generated by tools/gen_poli_drum_samples.py. The encoded audio is NOT GPL:",
        " * one-shot drum samples supplied by Hans Volt for this firmware (ATTRIBUTION.txt, fmhub.json sounds).",
        " * 16 kHz mono IMA-ADPCM, -50 dBFS trim (5 ms pre, 20 ms post, 5 ms fade), mid fold with makeup,",
        " * greedy encoder, same STEP/IDX tables and low-nibble-first stream as gen_poli_boot.py.",
        f" * {len(NAMES)} clips, {len(payload)} B payload. */",
        "#pragma once",
        "#include <stdint.h>",
        f"#define PV_SMP_N {len(NAMES)}",
        f"#define PV_SMP_BYTES {len(payload)}",
        "typedef struct { uint32_t off, nbytes, nsamp; } pv_smp_dir_t;",
        "static const pv_smp_dir_t PV_SMP_DIR[PV_SMP_N] = {",
    ]
    for m in meta:
        lines.append(f"    {{ {m['offset']}, {m['nbytes']}, {m['nsamp']} }},   /* {m['name']} sha256 {m['sha256'][:12]} */")
    lines.append("};")
    lines.append(f"static const uint8_t PV_SMP_DATA[PV_SMP_BYTES] = {{")
    for i in range(0, len(payload), 16):
        chunk = payload[i:i + 16]
        lines.append("    " + ", ".join(str(b) for b in chunk) + ",")
    lines.append("};")
    return "\n".join(lines) + "\n", meta, payload


def main():
    print("encoding 22 drum samples...")
    txt, meta, payload = emit()
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.read_text() == txt
        print("poli_drum_smp_data.inc", "up to date" if ok else "STALE")
        sys.exit(0 if ok else 1)
    OUT.write_text(txt)
    print(OUT, len(payload), "B")


if __name__ == "__main__":
    main()
