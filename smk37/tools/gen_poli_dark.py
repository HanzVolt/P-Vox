#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""v1.3f DARK bass presets (read-only slots 64..73) for P-Vox; v1.3g redesign (Hans, 29 Nov 2026: "underwhelming and sound
super similar"; then "base it on researched real patches"): 7 basses (64-70) + 3 leads (71-73), each mapped from a published
patch recipe (sources and mapping in the v1.3g REPORT). SUB may be 0 (Supersaw Ld: its recipe high-passes the low end).

  tools/gen_poli_dark.py           -> firmware/src/poli_presets_dark.inc
  tools/gen_poli_dark.py --check   exit 1 if the include is stale
  tools/gen_poli_dark.py --json    print the table as JSON

Written for P-Vox (Hans, 29 Nov 2026). The idea of a dark detuned bass with a sine sub an octave down and a
filter swell on each key is inspired by DARK-1 (Polystellarflow, GPL-3.0); no DARK-1 code or data is used.
Knob values are law-5 panel positions of this firmware (same meaning as slots 51-63 in gen_poli_presets.py).
Rules for every preset here: LFO -> cutoff 0, LFO -> volume 0, vibrato 0 (no wobble); bass support ON;
duo OFF (both generators on the key); SUB (record byte 52) 0..127; v1.3h PITCH ENV (bytes 53, 54) only where the recipe has one (808 Glide, Screech). LEVEL set so the host RMS of
the render_presets.c note sits near the factory bass presets (about -17.5 dB), leaving room for drums. DRAFT sounds: rendered on a computer,
nobody has listened to them on an FM-1 or Elite."""
import json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gen_poli_presets as gp
OUT = ROOT / "firmware/src/poli_presets_dark.inc"
SAW, TRI, SQ, P20, P9 = gp.SAW, gp.TRI, gp.SQ, gp.P20, gp.P9
NOWOB = dict(mod_cut=0, mod_amp=0, vib1=0, vib2=0)

def env(w, a, d, s, r): return gp.env(w, a, d, s, r)

def D(name, sub, sw=None, vel=0, penv=0, pdec=0, **k):
    """v1.3g: vel = the velocity amount extra (record byte 51, 0..127; 0 = off).
    v1.3h: penv = PITCH ENV amount in semitones -24..+24 (byte 53, two's complement; 0 = off),
    pdec = its decay knob 0..127 (byte 54; T = 5 ms * 400^(p/127) to 5 %)."""
    return (name, dict(gp.INIT_SW, **(sw or {})), dict(dict(NOWOB, foot1=-1, foot2=-1, duo=0), **k), sub, vel, penv, pdec)   # v1.3g: footage may be set per preset

DARK = [
    D('Dark Reese', 80, {}, **env("f", 0, 0, 127, 9), **env("a", 0, 45, 106, 9), shape1=SAW, detune=4, foot1=-1, foot2=-1, cut=60, res=41, cont=0, drive=80, level=90),
    D('Rough Reese', 70, {}, **env("f", 0, 0, 127, 7), **env("a", 0, 0, 127, 7), shape1=SAW, detune=9, foot1=-1, foot2=-1, cut=61, res=18, cont=0, drive=127, level=74),
    D('Acid 303', 30, {'glide_on': 1}, vel=76, **env("f", 0, 54, 0, 9), **env("a", 0, 70, 0, 9), shape1=SAW, lv2=0, foot1=-1, foot2=-1, cut=38, res=89, cont=64, drive=20, glide=2, level=127),
    D('Riddim Sq', 100, {'link': 0}, **env("f", 0, 0, 127, 7), **env("a", 0, 0, 127, 7), shape1=SQ, shape2=TRI, foot1=-1, foot2=0, lv2=0, fm=38, cut=79, res=64, cont=0, drive=102, level=60),
    D('Neuro FM', 90, {}, **env("f", 66, 60, 40, 9), **env("a", 0, 0, 127, 7), shape1=TRI, shape2=TRI, foot1=-1, foot2=0, lv2=0, fm=89, noise=10, cut=54, res=95, cont=70, drive=110, level=63),
    D('808 Glide', 127, {'glide_on': 1}, penv=12, pdec=49, **env("f", 0, 0, 127, 9), **env("a", 0, 85, 0, 9), shape1=TRI, lv1=40, lv2=0, foot1=-1, foot2=-1, cut=39, res=0, cont=0, drive=44, glide=1, level=127),
    D('Pluck Bass', 70, {}, **env("f", 0, 39, 0, 9), **env("a", 0, 52, 0, 9), shape1=SAW, detune=1, foot1=-1, foot2=-1, cut=39, res=25, cont=82, drive=30, level=127),
    D('Screech', 32, {'bp': 1}, penv=12, pdec=64, **env("f", 0, 60, 50, 9), **env("a", 0, 0, 127, 9), shape1=SAW, detune=4, foot1=1, foot2=1, cut=87, res=102, cont=40, drive=127, level=76),
    D('Hoover', 90, {'link': 0, 'glide_on': 1}, **env("f", 0, 0, 127, 9), **env("a", 0, 0, 127, 9), shape1=SAW, shape2=P20, foot1=1, foot2=0, detune=3, lv2=90, noise=8, cut=110, res=15, cont=0, drive=60, glide=1, level=80),
    D('Supersaw Ld', 0, {}, **env("f", 0, 0, 127, 10), **env("a", 0, 0, 127, 10), shape1=SAW, detune=5, foot1=1, foot2=1, cut=106, res=19, cont=0, drive=50, level=112),
]

def build():
    cs = gp.charset()
    out, names = [], {p[0] for p in gp.PRESETS + gp.NEW_PRESETS}
    assert len(DARK) == 10
    for name, sw, k, sub, vel, penv, pdec in DARK:
        assert 1 <= len(name) <= 12 and name not in names, name
        names.add(name)
        for ch in name: assert ch in cs, (name, ch)
        assert not set(k) - {n for n, *_ in gp.KNOBS}, (name, set(k))
        assert k["mod_cut"] == 0 and k["mod_amp"] == 0 and k["vib1"] == 0 and k["vib2"] == 0, name   # no wobble
        assert sw.get("bass") == 1, name
        assert 0 <= sub <= 127 and 0 <= vel <= 127 and -24 <= penv <= 24 and 0 <= pdec <= 127
        k = dict(k)
        if sw.get("link") and "shape2" not in k: k["shape2"] = k.get("shape1", 0)
        vals, pos = [], {}
        for kn, lo, hi, init in gp.KNOBS:
            v = k.get(kn, gp.LAW5_INIT[kn]); assert lo <= v <= hi, (name, kn, v)
            pos[kn] = v; vals.append(v - lo)
        bits = 0
        for s, on in sw.items():
            if on: bits |= gp.SW[s]
        out.append({"name": name, "code": [cs.index(c) for c in name.ljust(12)], "sw": bits, "k": vals,
                    "x": [0, 0, vel, sub, penv & 0xFF, pdec], "penv": penv, "pdec": pdec, "pos": pos, "sub": sub, "switch": {s: int(bool(v)) for s, v in sw.items()}})
    return out

def text(tab):
    o = ["/* generated by tools/gen_poli_dark.py - do not edit.",
         " * v1.3f/v1.3g: 10 DARK bass presets (v1.3g redesign), read-only slots 64..73 (not stored in the bank). Law-5 knob positions",
         " * (SLOT_CUT..SLOT_DUO, signed ones offset to 0..), switch byte, name codes (poli_name_font.inc order),",
         " * extras x[6] = LFO restart, LFO sync, velocity, SUB, PITCH ENV amount (signed byte), PITCH ENV decay (v1.3h). No LFO wobble. DRAFT sounds; not auditioned on hardware.",
         " * Inspired by DARK-1 (Polystellarflow, GPL-3.0) ideas only; no DARK-1 code or data. */",
         "_Static_assert(PV_NDARK == 10, \"10 DARK presets\");",
         "static const pv_dark_t PV_DARK[PV_NDARK] = {"]
    for i, p in enumerate(tab):
        o.append("    {{" + ",".join(map(str, p["code"])) + "}, " + f"0x{p['sw']:02x}, {{" + ",".join(map(str, p["k"])) + "}, {"
                 + ",".join(map(str, p["x"])) + "}}, " + f"/* {64 + i:02d} {p['name']} */")
    o.append("};")
    return "\n".join(o) + "\n"

if __name__ == "__main__":
    tab = build()
    if "--json" in sys.argv: print(json.dumps(tab, ensure_ascii=False)); sys.exit(0)
    t = text(tab)
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.read_text() == t
        print("dark presets up to date" if ok else "dark presets STALE"); sys.exit(0 if ok else 1)
    OUT.write_text(t); print(f"{len(tab)} DARK presets -> {OUT.relative_to(ROOT)}")
