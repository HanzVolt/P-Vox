// SPDX-License-Identifier: GPL-3.0-only
// P-Vox flash page, DRUM SOUNDS section (v1.3k drum swap): your WAV / AIFF files -> the 8 user drum sounds in the
// device's flash, over Web MIDI SysEx (F0 7D 'P' 'V' 'D' ...; firmware/src/poli_drum_usr.inc). Chrome / Edge.
// Separate from the installer above: it never sends an update, only the drum-sound frames.
// Ported from HV-GTAR's flash page DRUMS section (tools/drum_page.js, GPL-3.0-only, HanzVolt 2026): the WAV reader,
// the CRC-32, the 7-in-8 packing and the BEGIN / DATA / COMMIT / ERASE / PLAY steps are HV-GTAR's. P-Vox's own: the
// AIFF / AIFC reader, the 16 kHz resampler (windowed sinc, its sine computed with + - * / only, so every browser gives
// the same bytes), the bank's greedy IMA-ADPCM encoder (tools/gen_poli_drum_samples.py), the lanes and the "PVD1" image.
const PVDrums = (() => {
  'use strict';
  const MAGIC = 0x31445650, HDR = 64, ROOM = 16384, CHUNK = 448, RATE = 16000, NSND = 8;
  const MAXB = ROOM - HDR, MAXN = MAXB * 2;              // 16,320 bytes: 32,640 samples, 2.04 s
  const LANES = [['KICK', 'kick'], ['SNARE', 'snare'], ['GHOST', 'ghost snare'], ['CLAP', 'clap'], ['CH', 'closed hat'],
    ['OH', 'open hat'], ['LT', 'low tom'], ['MT', 'mid tom'], ['HT', 'high tom'], ['RIM', 'rim'], ['COWB', 'cowbell'],
    ['CLAVE', 'clave'], ['LC', 'low conga'], ['MC', 'mid conga'], ['HC', 'high conga'], ['RIDE', 'ride'], ['CRASH', 'crash']];
  const LANE_KIND = [0, 1, 1, 2, 3, 4, 5, 5, 5, 7, 7, 7, 5, 5, 5, 6, 7];   // poli_drum_smp_c0.inc XF_LANE_KIND
  const LEVELS = [[-18, 0.125892541], [-12, 0.251188643], [-9, 0.354813389], [-6, 0.501187234], [-3, 0.707945784], [0, 1.0]];
  const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767];
  const IDX = [-1, -1, -1, -1, 2, 4, 6, 8];

  // ---- files in: WAV (HV-GTAR's reader) and AIFF / AIFC; -> { rate, x: mono floats -1..1 (channels averaged) }
  function readWav(d) {
    const dv = new DataView(d.buffer, d.byteOffset, d.byteLength);
    const s4 = i => String.fromCharCode(d[i], d[i + 1], d[i + 2], d[i + 3]);
    if (d.length < 12 || s4(0) !== 'RIFF' || s4(8) !== 'WAVE') throw new Error('not a WAV file');
    let i = 12, fmt = null, data = null;
    while (i + 8 <= d.length) {
      const id = s4(i), ln = dv.getUint32(i + 4, true), body = d.subarray(i + 8, i + 8 + ln);
      if (id === 'fmt ') {
        const b = new DataView(body.buffer, body.byteOffset, body.byteLength);
        fmt = [b.getUint16(0, true), b.getUint16(2, true), b.getUint32(4, true), 0, 0, b.getUint16(14, true)];
        if (fmt[0] === 0xfffe && body.length >= 26) fmt[0] = b.getUint16(24, true);
      } else if (id === 'data') data = body;
      i += 8 + ln + (ln & 1);
    }
    if (!fmt || !data) throw new Error('WAV without fmt / data');
    const [tag, ch, rate, , , bits] = fmt;
    if (ch < 1 || rate < 8000) throw new Error('bad WAV header');
    const w = bits >> 3, n = Math.floor(data.length / (w * ch)), x = new Float64Array(n);
    const b = new DataView(data.buffer, data.byteOffset, data.byteLength);
    for (let k = 0; k < n; k++) {
      let acc = 0.0;
      for (let c = 0; c < ch; c++) {
        const o = (k * ch + c) * w;
        let v;
        if (tag === 3 && bits === 32) v = b.getFloat32(o, true);
        else if (tag === 3 && bits === 64) v = b.getFloat64(o, true);
        else if (tag === 1 && bits === 8) v = (data[o] - 128) / 128.0;
        else if (tag === 1 && bits === 16) v = b.getInt16(o, true) / 32768.0;
        else if (tag === 1 && bits === 24) { let q = data[o] | (data[o + 1] << 8) | (data[o + 2] << 16); if (q & 0x800000) q -= 0x1000000; v = q / 8388608.0; }
        else if (tag === 1 && bits === 32) v = b.getInt32(o, true) / 2147483648.0;
        else throw new Error(`WAV format ${tag} / ${bits} bit is not supported`);
        acc += v;
      }
      x[k] = acc / ch;
    }
    return { rate, x };
  }
  function ext80(d, o) {                         // the AIFF sample rate: an 80-bit IEEE extended number
    const e = ((d[o] & 0x7f) << 8) | d[o + 1], hi = ((d[o + 2] << 24) | (d[o + 3] << 16) | (d[o + 4] << 8) | d[o + 5]) >>> 0;
    const lo = ((d[o + 6] << 24) | (d[o + 7] << 16) | (d[o + 8] << 8) | d[o + 9]) >>> 0;
    if (!e && !hi && !lo) return 0;
    return (hi * 4294967296 + lo) * Math.pow(2, e - 16383 - 63);
  }
  function readAiff(d) {
    const dv = new DataView(d.buffer, d.byteOffset, d.byteLength);
    const s4 = i => String.fromCharCode(d[i], d[i + 1], d[i + 2], d[i + 3]);
    if (d.length < 12 || s4(0) !== 'FORM' || (s4(8) !== 'AIFF' && s4(8) !== 'AIFC')) throw new Error('not an AIFF file');
    const aifc = s4(8) === 'AIFC';
    let i = 12, comm = null, ssnd = null;
    while (i + 8 <= d.length) {
      const id = s4(i), ln = dv.getUint32(i + 4, false);
      if (id === 'COMM') {
        comm = { ch: dv.getInt16(i + 8, false), frames: dv.getUint32(i + 10, false), bits: dv.getInt16(i + 14, false),
          rate: ext80(d, i + 16), comp: aifc && ln >= 22 ? s4(i + 26) : 'NONE' };
      } else if (id === 'SSND') {
        const off = dv.getUint32(i + 8, false);
        ssnd = d.subarray(i + 16 + off, Math.min(d.length, i + 8 + ln));
      }
      i += 8 + ln + (ln & 1);
    }
    if (!comm || !ssnd) throw new Error('AIFF without COMM / SSND');
    const { ch, bits } = comm, rate = Math.round(comm.rate), comp = comm.comp;
    if (ch < 1 || rate < 8000) throw new Error('bad AIFF header');
    let w, get;
    const b = new DataView(ssnd.buffer, ssnd.byteOffset, ssnd.byteLength);
    if (comp === 'NONE' || comp === 'twos' || comp === 'sowt') {
      const le = comp === 'sowt';
      w = (bits + 7) >> 3;
      if (w === 1) get = o => b.getInt8(o) / 128.0;
      else if (w === 2) get = o => b.getInt16(o, le) / 32768.0;
      else if (w === 3) get = o => { let q = le ? ssnd[o] | (ssnd[o + 1] << 8) | (ssnd[o + 2] << 16) : (ssnd[o] << 16) | (ssnd[o + 1] << 8) | ssnd[o + 2]; if (q & 0x800000) q -= 0x1000000; return q / 8388608.0; };
      else if (w === 4) get = o => b.getInt32(o, le) / 2147483648.0;
      else throw new Error(`AIFF ${bits} bit is not supported`);
    } else if (comp === 'fl32' || comp === 'FL32') { w = 4; get = o => b.getFloat32(o, false); }
    else if (comp === 'fl64' || comp === 'FL64') { w = 8; get = o => b.getFloat64(o, false); }
    else throw new Error(`AIFF-C compression '${comp}' is not supported (use WAV or uncompressed AIFF)`);
    const n = Math.min(comm.frames, Math.floor(ssnd.length / (w * ch))), x = new Float64Array(n);
    for (let k = 0; k < n; k++) {
      let acc = 0.0;
      for (let c = 0; c < ch; c++) acc += get((k * ch + c) * w);
      x[k] = acc / ch;
    }
    return { rate, x };
  }
  function readAudio(d) {
    const s4 = i => String.fromCharCode(d[i], d[i + 1], d[i + 2], d[i + 3]);
    if (d.length >= 12 && s4(0) === 'RIFF') return readWav(d);
    if (d.length >= 12 && s4(0) === 'FORM') return readAiff(d);
    throw new Error('not a WAV or AIFF file');
  }

  // ---- to 16 kHz: windowed sinc (Blackman), cut-off 0.92 x the lower Nyquist. The sine is a fixed Taylor series, so
  // the result does not depend on the browser's Math.sin.
  const PI = 3.141592653589793, TWO_PI = 6.283185307179586;
  function dsin(x) {
    x -= Math.round(x / TWO_PI) * TWO_PI;
    const x2 = x * x;
    let t = x, s = x;
    for (let n = 1; n <= 13; n++) { t = -t * x2 / ((2 * n) * (2 * n + 1)); s += t; }
    return s;
  }
  const dcos = x => dsin(x + PI / 2);
  function resample(x, src) {
    if (src === RATE) return Array.from(x);
    const f = Math.min(1, RATE / src), sc = 0.92 * f, H = Math.ceil(12 / f), R = 256, r = src / RATE;
    const tab = new Float64Array(H * R + 2);         // the kernel at |u| = i / R input samples, 0 .. H
    for (let i = 0; i <= H * R; i++) {
      const u = i / R, z = u / H, v = sc * u;
      const sinc = v === 0 ? 1 : dsin(PI * v) / (PI * v), win = 0.42 + 0.5 * dcos(PI * z) + 0.08 * dcos(TWO_PI * z);
      tab[i] = sc * sinc * win;
    }
    const n = Math.floor(x.length / r), out = new Array(n);
    for (let k = 0; k < n; k++) {
      const t = k * r, i0 = Math.floor(t);
      let acc = 0.0;
      for (let j = i0 - H + 1; j <= i0 + H; j++) {
        if (j < 0 || j >= x.length) continue;
        const u = Math.abs(t - j) * R, a = Math.floor(u);
        if (a >= H * R) continue;
        acc += x[j] * (tab[a] + (tab[a + 1] - tab[a]) * (u - a));
      }
      out[k] = acc;
    }
    return out;
  }
  // ---- HV-GTAR's steps at 16 kHz: trim the silence before the hit (-60 dB of its peak, 8 samples kept), peak to -1 dBFS
  // (x the level), the silence after it off, cut to 2.04 s with a 10 ms fade, int16
  function prepare(x, srcRate, level = 1.0) {
    let y = resample(srcRate === RATE ? x : x, srcRate);
    let pk = 0.0;
    for (const v of y) if (Math.abs(v) > pk) pk = Math.abs(v);
    if (pk <= 0.0) throw new Error('the sample is silent');
    const th = pk * 0.001;
    let s = 0;
    while (s < y.length && Math.abs(y[s]) < th) s++;
    s = Math.max(0, s - 8);
    y = y.slice(s);
    const g = 0.891250938 / pk * level;
    let e = y.length;
    while (e > 1 && Math.abs(y[e - 1]) < th) e--;
    const cut = e > MAXN;
    y = y.slice(0, Math.min(e, MAXN));
    if (cut) {
      const fl = Math.min(y.length, 160);
      for (let k = 0; k < fl; k++) y[y.length - fl + k] *= (fl - 1 - k) / fl;
    }
    const out = new Array(y.length);
    for (let k = 0; k < y.length; k++) out[k] = Math.max(-32767, Math.min(32767, Math.floor(y[k] * g * 32767.0 + 0.5)));
    return { pcm: out, cut };
  }
  // ---- the bank's encoder (gen_poli_drum_samples.py ima_encode_greedy): predictor 0, step index 0, per sample the
  // code with the smallest error (ties: the lower code), two samples a byte, the first in the low nibble
  function imaStep(c, pred, idx) {
    const st = STEP[idx];
    let d = st >> 3;
    if (c & 4) d += st;
    if (c & 2) d += st >> 1;
    if (c & 1) d += st >> 2;
    pred = c & 8 ? pred - d : pred + d;
    pred = Math.max(-32768, Math.min(32767, pred));
    return [pred, Math.max(0, Math.min(88, idx + IDX[c & 7]))];
  }
  function adpcmEncode(pcm) {
    const out = new Uint8Array((pcm.length + 1) >> 1);
    let pred = 0, idx = 0;
    for (let k = 0; k < pcm.length; k++) {
      let best = null;
      for (let c = 0; c < 16; c++) {
        const [p, ix] = imaStep(c, pred, idx), err = (pcm[k] - p) * (pcm[k] - p);
        if (best === null || err < best[0]) best = [err, p, ix, c];
      }
      pred = best[1]; idx = best[2];
      out[k >> 1] |= (k & 1) ? best[3] << 4 : best[3];
    }
    return out;
  }
  function adpcmDecode(data, n) {                // as core 1 (poli_c2fx.c xf_c1_ima)
    const out = new Array(n);
    let pred = 0, idx = 0;
    for (let k = 0; k < n; k++) {
      const c = (data[k >> 1] >> (4 * (k & 1))) & 15;
      [pred, idx] = imaStep(c, pred, idx);
      out[k] = pred;
    }
    return out;
  }
  const CRC = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
  function crc32(b) { let c = 0xffffffff; for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; }
  function cleanName(s) { return Array.from(String(s).toUpperCase(), ch => /[A-Z0-9 _\-.]/.test(ch) ? ch : '_').join('').slice(0, 16); }
  function guessLane(name) {
    const s = ' ' + String(name).toLowerCase().replace(/[^a-z0-9]+/g, ' ') + ' ';
    const has = re => re.test(s);
    if (has(/kick|\bbd\b|bass ?drum|\bkik\b/)) return 0;
    if (has(/ghost/)) return 2;
    if (has(/ride/)) return 15;
    if (has(/crash|cymbal|\bcym\b|china|splash/)) return 16;
    if (has(/snare|\bsd\b|\bsnr\b/)) return 1;
    if (has(/clap|\bcp\b/)) return 3;
    if (has(/open|\boh\b|\bohh?\b/) && has(/hat|\bhh\b|\boh\b/)) return 5;
    if (has(/hat|\bhh\b|\bch\b|\bchh\b/)) return 4;
    if (has(/rim|\brs\b|side ?stick|stick/)) return 9;
    if (has(/cowbell|\bcow\b|\bcb\b/)) return 10;
    if (has(/clave/)) return 11;
    if (has(/conga/)) return has(/low|\blo\b/) ? 12 : has(/high|\bhi\b/) ? 14 : 13;
    if (has(/tom/)) return has(/low|\blo\b|floor|\blt\b/) ? 6 : has(/high|\bhi\b|\bht\b|rack/) ? 8 : 7;
    return -1;
  }
  // slot k's image: the 64-byte header + the ADPCM data. lane -1 = none (255)
  function image(k, pcm, lane, name) {
    const data = adpcmEncode(pcm);
    if (HDR + data.length > ROOM) throw new Error('too long for a drum sound');
    const img = new Uint8Array(HDR + data.length), h = new DataView(img.buffer);
    h.setUint32(0, MAGIC, true); img[4] = k; img[5] = 0; img[6] = 0; img[7] = 0;
    h.setUint32(8, pcm.length, true); h.setUint32(12, data.length, true); h.setUint32(16, crc32(data), true);
    h.setUint16(20, 4096, true); img[22] = lane >= 0 && lane <= 16 ? lane : 255; img[23] = lane >= 0 && lane <= 16 ? LANE_KIND[lane] : 7;
    const nm = cleanName(name || 'USER ' + (k + 1));
    for (let i = 0; i < nm.length; i++) img[24 + i] = nm.charCodeAt(i);
    img.set(data, HDR);
    return img;
  }
  function fromFile(k, bytes, lane, level = 1.0, name = null) {
    const a = readAudio(bytes), r = prepare(a.x, a.rate, level);
    return { img: image(k, r.pcm, lane, name), cut: r.cut, n: r.pcm.length, pcm: r.pcm, srcRate: a.rate };
  }
  // ---- SysEx (HV-GTAR's steps, 'P' 'V' 'D')
  const SX = [0x7d, 0x50, 0x56, 0x44];
  function pack7(b) {
    const out = [];
    for (let i = 0; i < b.length; i += 7) {
      const g = b.slice(i, i + 7); let m = 0;
      g.forEach((x, k) => { m |= ((x >> 7) & 1) << k; });
      out.push(m); for (const x of g) out.push(x & 0x7f);
    }
    return out;
  }
  const n21 = n => [n & 0x7f, (n >> 7) & 0x7f, (n >> 14) & 0x7f];
  const body = {
    hello: () => [...SX, 1],
    begin: (k, n) => [...SX, 2, k, ...n21(n)],
    data: (k, off, chunk) => [...SX, 3, k, ...n21(off), ...pack7(Array.from(chunk))],
    commit: (k, crc) => [...SX, 4, k, ...[0, 1, 2, 3, 4].map(i => Math.floor(crc / 2 ** (7 * i)) & 0x7f)],
    erase: k => [...SX, 5, k],
    play: k => [...SX, 6, k],
  };
  function upload(k, img) {                     // the frames between F0 and F7, in order
    const fr = [body.begin(k, img.length)];
    for (let off = 0; off < img.length; off += CHUNK) fr.push(body.data(k, off, img.subarray(off, off + CHUNK)));
    fr.push(body.commit(k, crc32(img)));
    return fr;
  }
  const frame = b => Uint8Array.from([0xf0, ...b, 0xf7]);
  const STATUS = ['ok', 'no such sound', 'wrong length', 'CRC mismatch', 'not a drum-sound image', 'flash write failed', 'out of order', 'no flash'];
  function parseHello(h) {
    const out = [];
    for (let k = 0; k < Math.min(h[1] || 0, NSND); k++) {
      const o = 3 + 11 * k;
      out.push({ loaded: !!h[o], lane: h[o + 1] <= 16 ? h[o + 1] : -1, kind: h[o + 2], name: String.fromCharCode(...h.slice(o + 3, o + 11)).replace(/\0.*$/, '') });
    }
    return out;
  }
  return { MAGIC, HDR, ROOM, MAXN, RATE, NSND, LANES, LANE_KIND, LEVELS, readWav, readAiff, readAudio, dsin, resample, prepare,
    adpcmEncode, adpcmDecode, crc32, cleanName, guessLane, image, fromFile, pack7, body, upload, frame, STATUS, parseHello };
})();
if (typeof module !== 'undefined') module.exports = PVDrums;

// ---- offline checks: synthetic files only, a JS model of the device's protocol; no MIDI is opened
const PVDrumChecks = (() => {
  const D = PVDrums;
  function wav16(samples, rate, ch = 1) {       // int16 frames (interleaved) -> WAV bytes
    const n = samples.length, d = new Uint8Array(44 + n * 2), v = new DataView(d.buffer);
    'RIFF'.split('').forEach((c, i) => { d[i] = c.charCodeAt(0); }); v.setUint32(4, 36 + n * 2, true);
    'WAVEfmt '.split('').forEach((c, i) => { d[8 + i] = c.charCodeAt(0); });
    v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, ch, true); v.setUint32(24, rate, true);
    v.setUint32(28, rate * ch * 2, true); v.setUint16(32, ch * 2, true); v.setUint16(34, 16, true);
    'data'.split('').forEach((c, i) => { d[36 + i] = c.charCodeAt(0); }); v.setUint32(40, n * 2, true);
    samples.forEach((s, i) => v.setInt16(44 + 2 * i, s, true));
    return d;
  }
  function aiff(samples, rate, ch = 1, mode = 'AIFF16') {   // int16 frames -> AIFF (16-bit BE / 24-bit BE) or AIFC sowt
    const comp = mode === 'AIFCsowt', b24 = mode === 'AIFF24', w = b24 ? 3 : 2, n = samples.length;
    const commLen = comp ? 24 : 18, ssndLen = 8 + n * w, total = 4 + 8 + commLen + 8 + ssndLen;
    const d = new Uint8Array(8 + total), v = new DataView(d.buffer);
    const put = (o, s) => s.split('').forEach((c, i) => { d[o + i] = c.charCodeAt(0); });
    put(0, 'FORM'); v.setUint32(4, total, false); put(8, comp ? 'AIFC' : 'AIFF');
    put(12, 'COMM'); v.setUint32(16, commLen, false); v.setInt16(20, ch, false); v.setUint32(22, n / ch, false); v.setInt16(26, b24 ? 24 : 16, false);
    let e = 16383 + 31, m = rate; while (m < 0x80000000) { m *= 2; e--; }        // the rate as 80-bit extended
    v.setUint16(28, e, false); v.setUint32(30, m >>> 0, false); v.setUint32(34, 0, false);
    if (comp) { put(38, 'sowt'); v.setUint16(42, 0, false); }
    const so = 12 + 8 + commLen;
    put(so, 'SSND'); v.setUint32(so + 4, ssndLen, false); v.setUint32(so + 8, 0, false); v.setUint32(so + 12, 0, false);
    samples.forEach((s, i) => {
      const o = so + 16 + i * w;
      if (b24) { const q = (s * 256) & 0xffffff; d[o] = q >> 16; d[o + 1] = (q >> 8) & 255; d[o + 2] = q & 255; }
      else v.setInt16(o, s, comp);
    });
    return d;
  }
  function tone(n, rate, f, decay, ch = 1, noise = 0) {
    let r = 12345;
    const out = [];
    for (let k = 0; k < n; k++) {
      r = (r * 1103515245 + 12345) & 0x7fffffff;
      const env = Math.exp(-k / (decay * rate)), s = Math.round(20000 * env * (Math.sin(2 * Math.PI * f * k / rate) + noise * ((r / 0x7fffffff) * 2 - 1)) / (1 + noise));
      for (let c = 0; c < ch; c++) out.push(s);
    }
    return out;
  }
  function device() {                            // the firmware's protocol (poli_drum_usr.inc), in JS
    const flash = Array.from({ length: D.NSND }, () => null);
    let open = null;
    const rd = (p, o) => p[o] | p[o + 1] << 7 | p[o + 2] << 14;
    return {
      flash,
      rx(b) {                                    // b: the frame between F0 and F7 -> the reply's data bytes
        const cmd = b[4], k = b[5];
        if (cmd === 1) return [1, D.NSND, 16].concat(...flash.map(f => [f ? 1 : 0, f && f[22] <= 16 ? f[22] : 127, f ? f[23] : 7, ...Array.from({ length: 8 }, (_, i) => f && f[24 + i] ? f[24 + i] : 0)]));
        if (k >= D.NSND) return [1];
        if (cmd === 2) { const n = rd(b, 6); if (n < 65 || n > D.ROOM) return [2]; flash[k] = null; open = { k, n, d: [] }; return [0]; }
        if (cmd === 3) {
          if (!open || open.k !== k || rd(b, 6) !== open.d.length) return [6];
          for (let i = 9; i < b.length;) { const m = b[i++]; for (let j = 0; j < 7 && i < b.length; j++, i++) open.d.push(b[i] | ((m >> j) & 1) << 7); }
          return open.d.length > open.n ? [2] : [0];
        }
        if (cmd === 4) {
          if (!open || open.k !== k || open.d.length !== open.n) return [6];
          let crc = 0; for (let i = 0; i < 5; i++) crc += b[6 + i] * 2 ** (7 * i);
          const img = Uint8Array.from(open.d); open = null;
          if (D.crc32(img) !== crc) return [3];
          const h = new DataView(img.buffer), nb = h.getUint32(12, true);
          if (h.getUint32(0, true) !== D.MAGIC || img[4] !== k || nb + 64 !== img.length || nb !== (h.getUint32(8, true) + 1) >> 1 ||
              D.crc32(img.subarray(64)) !== h.getUint32(16, true)) return [4];
          flash[k] = img; return [0];
        }
        if (cmd === 5) { flash[k] = null; return [0]; }
        if (cmd === 6) return [flash[k] ? 0 : 1];
        return [];
      }
    };
  }
  const T = [
    ['A 16-bit 44.1 kHz stereo WAV becomes a valid 16 kHz drum sound (header, CRC, length)', () => {
      const w = wav16(tone(30000, 44100, 60, 0.08, 2), 44100, 2), o = D.fromFile(0, w, 0, 1.0, 'kick.wav');
      const h = new DataView(o.img.buffer);
      return h.getUint32(0, true) === D.MAGIC && o.img[22] === 0 && o.img[23] === 0 && h.getUint32(8, true) === o.n &&
        h.getUint32(16, true) === D.crc32(o.img.subarray(64)) && o.n > 4000 && o.n < 12000 && o.img.length <= D.ROOM;
    }],
    ['The same sound as AIFF (16-bit), AIFF (24-bit) and AIFC (sowt) gives the same bytes as the WAV', () => {
      const s = tone(20000, 48000, 180, 0.05), ref = D.fromFile(1, wav16(s, 48000), 1, 1.0, 'snare').img;
      return ['AIFF16', 'AIFF24', 'AIFCsowt'].every(m => { const o = D.fromFile(1, aiff(s, 48000, 1, m), 1, 1.0, 'snare').img; return o.length === ref.length && o.every((x, i) => x === ref[i]); });
    }],
    ['A long file is cut to 2.04 s with a fade and fits the 16 KiB slot', () => {
      const o = D.fromFile(2, wav16(tone(4 * 44100, 44100, 440, 3.0), 44100), 15, 1.0, 'ride');
      return o.cut && o.n === D.MAXN && o.img.length === D.ROOM && Math.abs(o.pcm[o.n - 1]) < 300;
    }],
    ['Peak at -1 dBFS; the LEVEL choice lowers it (-6 dB = half)', () => {
      const s = tone(8000, 16000, 300, 0.05);
      const a = D.prepare(D.readWav(wav16(s, 16000)).x, 16000, 1.0).pcm, b = D.prepare(D.readWav(wav16(s, 16000)).x, 16000, 0.501187234).pcm;
      const pa = Math.max(...a.map(Math.abs)), pb = Math.max(...b.map(Math.abs));
      return pa === 29204 && Math.abs(pb / pa - 0.501187234) < 0.001;
    }],
    ['ADPCM decode (as the device) stays close to the sound: SNR above 20 dB', () => {
      const o = D.fromFile(3, wav16(tone(16000, 16000, 120, 0.1, 1, 0.3), 16000), 4, 1.0, 'hat');
      const y = D.adpcmDecode(o.img.subarray(64), o.n);
      let e = 0, p = 0; for (let k = 0; k < o.n; k++) { e += (y[k] - o.pcm[k]) ** 2; p += o.pcm[k] ** 2; }
      return 10 * Math.log10(p / e) > 20;
    }],
    ['A 10 kHz tone at 44.1 kHz is filtered out (below 7.4 kHz passes): no aliasing into the 16 kHz sound', () => {
      const x = Array.from({ length: 8820 }, (_, k) => Math.sin(2 * Math.PI * 10000 * k / 44100)), y = D.resample(x, 44100);
      const x2 = Array.from({ length: 8820 }, (_, k) => Math.sin(2 * Math.PI * 1000 * k / 44100)), y2 = D.resample(x2, 44100);
      const rms = a => Math.sqrt(a.slice(200, a.length - 200).reduce((s, v) => s + v * v, 0) / (a.length - 400));
      return rms(y) < 0.01 && Math.abs(rms(y2) - Math.SQRT1_2) < 0.01;
    }],
    ['The sine used by the resampler matches Math.sin to 1e-12', () => {
      let m = 0; for (let x = -40; x <= 40; x += 0.013) m = Math.max(m, Math.abs(D.dsin(x) - Math.sin(x))); return m < 1e-12;
    }],
    ['Upload frames: BEGIN, DATA (448 B each), COMMIT; each frame fits the device buffer (640 B)', () => {
      const img = D.fromFile(5, wav16(tone(4 * 16000, 16000, 80, 3.0), 16000), 6, 1.0, 'tom').img, fr = D.upload(5, img);
      return fr.length === 2 + Math.ceil(img.length / 448) && fr.every(f => f.length + 2 <= 640 && f.every(b => b >= 0 && b < 128));
    }],
    ['The device model takes the frames: the same bytes land in the slot, HELLO shows the name and the lane', () => {
      const dev = device(), img = D.fromFile(6, wav16(tone(9000, 22050, 70, 0.1), 22050), 0, 1.0, 'My Kick.wav').img;
      const ok = D.upload(6, img).every(f => dev.rx(f)[0] === 0), h = D.parseHello(dev.rx(D.body.hello()));
      return ok && dev.flash[6].every((x, i) => x === img[i]) && h[6].loaded && h[6].lane === 0 && h[6].name === 'MY KICK.' && !h[5].loaded;
    }],
    ['A damaged frame is refused (CRC), the slot stays empty; ERASE empties a slot', () => {
      const dev = device(), img = D.fromFile(7, wav16(tone(6000, 16000, 200, 0.05), 16000), 3, 1.0, 'clap').img, fr = D.upload(7, img);
      fr[1] = fr[1].slice(); fr[1][20] ^= 1;
      const st = fr.map(f => dev.rx(f)[0]);
      const ok1 = st[st.length - 1] === 3 && dev.flash[7] === null;
      D.upload(7, img).forEach(f => dev.rx(f));
      const ok2 = dev.flash[7] !== null && dev.rx(D.body.erase(7))[0] === 0 && dev.flash[7] === null;
      return ok1 && ok2;
    }],
    ['A silent file and a file that is not audio are refused with a message', () => {
      let a = false, b = false;
      try { D.fromFile(0, wav16(new Array(1000).fill(0), 44100), 0); } catch (e) { a = /silent/.test(e.message); }
      try { D.fromFile(0, new Uint8Array(100), 0); } catch (e) { b = /not a WAV or AIFF/.test(e.message); }
      return a && b;
    }],
    ['Lanes from file names: kick, snare, clap, closed hat, open hat, ride, crash, low tom, rim, cowbell', () => {
      const t = [['Kick_01.wav', 0], ['808 snare.aif', 1], ['CLAP-big', 3], ['hat_closed', 4], ['TH_Open_Hat_08', 5], ['SD_Ride_vel2', 15],
        ['crash left', 16], ['Lev_Tom_low', 6], ['rimshot', 9], ['cowbell', 10], ['pad', -1]];
      return t.every(([n, l]) => D.guessLane(n) === l);
    }],
  ];
  async function run(report) {
    let pass = 0;
    for (const [name, f] of T) {
      let ok = false, err = '';
      try { ok = !!(await f()); } catch (e) { err = ' (' + e.message + ')'; }
      if (ok) pass++;
      report(name + err, ok);
    }
    return { pass, total: T.length };
  }
  return { run, wav16, aiff, tone, device, count: T.length };
})();
if (typeof module !== 'undefined') module.exports.checks = PVDrumChecks;

// ---- the page (only in a browser with the section present)
if (typeof document !== 'undefined' && document.getElementById('pvdrums')) (() => {
  const D = PVDrums, $ = id => document.getElementById(id), sec = $('pvdrums'), DEV = sec.dataset.dev || 'P-Vox';
  const log = m => { $('pvdrums-log').textContent += m + '\n'; $('pvdrums-log').scrollTop = 1e9; };
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const rows = Array.from({ length: D.NSND }, (_, k) => ({ k, file: null, img: null }));
  let access = null, busy = false;
  const tb = $('pvdrums-slots');
  const laneOpts = '<option value="-1">no lane</option>' + D.LANES.map((l, i) => `<option value="${i}">${l[1]}</option>`).join('');
  const lvlOpts = D.LEVELS.map(([db, g]) => `<option value="${g}"${db === 0 ? ' selected' : ''}>${db === 0 ? 'full' : db + ' dB'}</option>`).join('');
  for (const r of rows) {
    const tr = document.createElement('tr');
    tr.innerHTML = `<td><b>USER ${r.k + 1}</b></td>`
      + `<td><input type="file" accept=".wav,.aif,.aiff,.aifc,audio/wav,audio/aiff" id="pvd-f${r.k}"></td>`
      + `<td><select id="pvd-l${r.k}">${laneOpts}</select></td>`
      + `<td><select id="pvd-v${r.k}">${lvlOpts}</select></td>`
      + `<td id="pvd-s${r.k}"><small>not read yet</small></td>`
      + `<td class="pvd-b"><button id="pvd-u${r.k}" disabled>SEND</button><button id="pvd-p${r.k}">PLAY</button><button id="pvd-e${r.k}">CLEAR</button></td>`;
    tb.appendChild(tr);
  }
  function conv(r) {
    r.img = null; $('pvd-u' + r.k).disabled = true;
    if (!r.file) return;
    try {
      const o = D.fromFile(r.k, r.file.data, Number($('pvd-l' + r.k).value), Number($('pvd-v' + r.k).value), r.file.name);
      r.img = o.img;
      $('pvd-s' + r.k).innerHTML = `<small>${esc(r.file.name)}: ${(o.n / D.RATE).toFixed(2)} s, ${o.img.length} B${o.cut ? ', <b>cut to 2.04 s</b>' : ''} &mdash; ready to SEND</small>`;
      $('pvd-u' + r.k).disabled = busy;
    } catch (e) { $('pvd-s' + r.k).textContent = 'cannot use: ' + e.message; }
  }
  async function take(r, f) {
    r.file = { data: new Uint8Array(await f.arrayBuffer()), name: f.name.replace(/\.(wav|aiff?|aifc)$/i, '').slice(0, 16) };
    const g = D.guessLane(r.file.name);
    $('pvd-l' + r.k).value = String(g);
    conv(r);
  }
  for (const r of rows) {
    $('pvd-f' + r.k).addEventListener('change', e => e.target.files[0] && take(r, e.target.files[0]));
    $('pvd-l' + r.k).addEventListener('change', () => conv(r));
    $('pvd-v' + r.k).addEventListener('change', () => conv(r));
  }
  const dz = $('pvdrums-drop');                 // several files at once: into the empty rows, in order
  dz.addEventListener('dragover', e => { e.preventDefault(); dz.classList.add('over'); });
  dz.addEventListener('dragleave', () => dz.classList.remove('over'));
  dz.addEventListener('drop', async e => {
    e.preventDefault(); dz.classList.remove('over');
    for (const f of e.dataTransfer.files) {
      const r = rows.find(x => !x.file);
      if (!r) { log(`${f.name}: all 8 rows are taken (clear a file input first)`); break; }
      await take(r, f);
    }
  });
  async function ports() {
    if (!navigator.requestMIDIAccess) throw new Error('this browser has no Web MIDI (use Chrome or Edge)');
    access = access || await navigator.requestMIDIAccess({ sysex: true });
    const outs = [...access.outputs.values()], ins = [...access.inputs.values()];
    const pick = l => l.find(p => /FM-?1|SMK|M-?VAVE|Felucca|P-?Vox|Polivoks/i.test(p.name)) || (l.length === 1 ? l[0] : null);
    const o = pick(outs), i = pick(ins);
    if (!o || !i) throw new Error(`no ${DEV} MIDI port found (` + outs.map(p => p.name).join(', ') + ')');
    return { o, i };
  }
  function ask(io, b, ms) {
    const want = b[4] | 0x40;
    return new Promise((res, rej) => {
      const to = setTimeout(() => { io.i.removeEventListener('midimessage', h); rej(new Error(`no answer from the ${DEV} (is P-Vox v1.3k or later running?)`)); }, ms);
      function h(ev) {
        const d = ev.data;
        if (d[0] !== 0xf0 || d[1] !== 0x7d || d[2] !== 0x50 || d[3] !== 0x56 || d[4] !== 0x44 || d[5] !== want) return;
        clearTimeout(to); io.i.removeEventListener('midimessage', h); res(Array.from(d.slice(6, -1)));
      }
      io.i.addEventListener('midimessage', h);
      io.o.send(D.frame(b));
    });
  }
  async function hello(io) {
    const h = D.parseHello(await ask(io, D.body.hello(), 1500));
    h.forEach((s, k) => {
      if (rows[k].img) return;
      $('pvd-s' + k).innerHTML = s.loaded ? `<small>on the ${esc(DEV)}: <b>${esc(s.name || '-')}</b>${s.lane >= 0 ? ' on ' + esc(D.LANES[s.lane][1]) : ''}</small>` : '<small>empty</small>';
    });
    return h;
  }
  async function run(what) {
    if (busy) return;
    busy = true;
    try {
      const io = await ports();
      log(`port: ${io.o.name}`);
      await hello(io);
      await what(io);
      await hello(io);
    } catch (e) { log('FAILED: ' + e.message); }
    busy = false;
    for (const r of rows) $('pvd-u' + r.k).disabled = !r.img;
  }
  async function send(io, r) {
    const fr = D.upload(r.k, r.img);
    for (let i = 0; i < fr.length; i++) {
      const res = await ask(io, fr[i], fr[i][4] === 4 ? 5000 : 3000);    // (each new 4 KiB sector: ~50 ms erase)
      if (res[0]) throw new Error(`USER ${r.k + 1} step ${i + 1}/${fr.length}: ${D.STATUS[res[0]] || 'error ' + res[0]}`);
      $('pvdrums-prog').value = (i + 1) / fr.length;
    }
    log(`USER ${r.k + 1}: saved ${r.img.length} B, CRC ${D.crc32(r.img).toString(16).padStart(8, '0')}`);
  }
  for (const r of rows) {
    $('pvd-u' + r.k).addEventListener('click', () => run(io => send(io, r)));
    $('pvd-p' + r.k).addEventListener('click', () => run(async io => { const s = await ask(io, D.body.play(r.k), 1500); if (s[0]) log(`USER ${r.k + 1}: empty, nothing to play`); }));
    $('pvd-e' + r.k).addEventListener('click', () => run(async io => {
      const s = await ask(io, D.body.erase(r.k), 3000);
      log(`USER ${r.k + 1}: ${s[0] ? 'FAILED ' + D.STATUS[s[0]] : 'cleared; its lane plays the built-in sound again'}`);
    }));
  }
  $('pvdrums-all').addEventListener('click', () => run(async io => { for (const r of rows) if (r.img) await send(io, r); }));
  $('pvdrums-read').addEventListener('click', () => run(async () => {}));
  // the offline checks, at load (no MIDI)
  (async () => {
    const ol = $('pvdrums-sims');
    const res = await PVDrumChecks.run((name, ok) => { const li = document.createElement('li'); li.className = ok ? 'pass' : 'fail'; li.textContent = (ok ? 'PASS ' : 'FAIL ') + name; ol.appendChild(li); });
    $('pvdrums-simsum').textContent = `${res.pass} / ${res.total} drum-sound checks passed`;
  })();
})();
