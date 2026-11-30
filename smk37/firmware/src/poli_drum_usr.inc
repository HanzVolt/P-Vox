/* SPDX-License-Identifier: GPL-3.0-only */
/* Drum swap (v1.3k, Hans: "copy the drum swap feature from HV-GTAR so I can load other drum sounds").
 * Core 0 only, included from poli_drum_smp_c0.inc (poli_xtra.c).
 *
 * Ported from HV-GTAR's drum slots (gtr_drums.c and the flash page's DRUMS section, tools/drum_page.js;
 * GPL-3.0-only, HanzVolt 2026; ATTRIBUTION.txt). The same steps over USB SysEx: HELLO, BEGIN, DATA (448 bytes a frame,
 * 7-in-8), COMMIT (the CRC-32 of the whole image checked, the data read back from flash, the header written last),
 * ERASE, PLAY; a sound that is loaded plays on its drum lane instead of the built-in one, ERASE gives the lane back.
 * Fitted to P-Vox: 8 user sounds (ids 48..55) in the store's 8 slots (store.h SLOTS_AT, 16 KiB each, unused before
 * v1.3k), in the bank's own format (16 kHz mono IMA-ADPCM, low nibble first, predictor 0 and step index 0 at the
 * start), streamed by core 0 into the same RAM rings as the bank; core 1 decodes them as it decodes the bank.
 * They also appear at the end of the DRUM SOUND page's K2 list, after the 22 bank samples.
 *
 * The image ("PVD1"), little-endian, in flash at at + k * 16 KiB:
 *   0 u32 magic 0x31445650 "PVD1"   4 u8 slot 0..7   5 u8 format 0 (IMA-ADPCM)   6 u8 rate 0 (16,000 Hz)   7 u8 0
 *   8 u32 samples   12 u32 data bytes ((samples + 1) / 2)   16 u32 CRC-32 of the data (zlib)   20 u16 4096
 *   22 u8 lane 0..16 (KICK .. CRASH, XF_LANE_NAME) or 255 (none: the DRUM SOUND page only)
 *   23 u8 kind 0 kick 1 snare 2 clap 3 closed hat 4 open hat 5 tom 6 ride 7 perc (the choke and the send, as the bank)
 *   24 char name[16] (ASCII, 0-padded)   40..63 zero   64 the data (16,320 bytes at most: 32,640 samples, 2.04 s) */
#define XF_USR_MAGIC 0x31445650u
#define XF_USR_HDR 64u
#define XF_USR_MAXB (XF_USR_ROOM - XF_USR_HDR)
#define XF_PUB() __asm__ volatile("" ::: "memory")

typedef struct { uint32_t nbytes, nsamp; uint8_t ok, lane, kind; char name[17]; } xf_usr_t;
static xf_usr_t xf_usr[XF_USR_N] PV_FEAT_BSS;
static const xf_usr_io_t *xf_usr_io PV_FEAT_BSS;
static uint8_t xf_usr_ev PV_FEAT_BSS, xf_usr_ev_k PV_FEAT_BSS;
static volatile uint8_t xf_usr_aud PV_FEAT_BSS;           /* a PLAY from the page: keep core 1 running for it */
static uint32_t xf_usr_aud_t0 PV_FEAT_BSS;
static void xt_hit(uint32_t inst, uint32_t vel, uint32_t pm);

static uint32_t xf_usr_rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t xf_usr_crc(uint32_t c, const uint8_t *p, uint32_t n)
{
    uint32_t k;
    c = ~c;
    while (n--) { c ^= *p++; for (k = 0; k < 8u; k++) c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1; }
    return ~c;
}
/* 0: h is a good header for slot k (the fields only) */
static int xf_usr_hdr_ok(const uint8_t *h, uint32_t k)
{
    uint32_t n = xf_usr_rd32(h + 8), nb = xf_usr_rd32(h + 12);
    if (xf_usr_rd32(h) != XF_USR_MAGIC || h[4] != k || h[5] || h[6] || h[7]) return 1;
    if (!n || nb != (n + 1u) >> 1 || nb > XF_USR_MAXB) return 2;
    if ((h[22] > 16u && h[22] != 255u) || h[23] > 7u) return 3;
    return 0;
}
static int xf_usr_ok(uint32_t k) { return k < XF_USR_N && xf_usr[k].ok; }

/* the send and the chokes from the kind, as the bank's (XF_SMP_KICK / CH / OH / SEND) */
static void xf_usr_info(uint32_t k)
{
    xf_smp_info_t *i = &xf_smp_info[XF_SMP_N + k];
    uint32_t kind = xf_usr[k].ok ? xf_usr[k].kind : 7u;
    i->kick = kind == 0u;
    i->is_ch = kind == 3u;
    i->is_oh = kind == 4u;
    i->send = kind == 0u ? 0 : (kind == 3u || kind == 4u || kind == 6u) ? 4915 : 6553;
}
/* a ring playing user sound k stops where it is (its flash is about to change) */
static void xf_usr_cut(uint32_t k)
{
    uint32_t j;
    for (j = 0; j < XF_DV; j++) {
        xf_smp_ring_t *r = &xf_smp_ring[j];
        if (r->inst == (int32_t)(XF_USR_BASE + k)) {
            r->nbytes = r->filled;
            XF_PUB();
            r->nsamp = r->filled * 2u;
        }
    }
}
/* read slot k from flash: its header, then the data's CRC */
static void xf_usr_load(uint32_t k)
{
    static uint8_t b[256] PV_FEAT_BSS;
    uint32_t i, nb, c = 0, at;
    xf_usr_t *u = &xf_usr[k];
    u->ok = 0; u->nbytes = u->nsamp = 0; u->lane = 255u; u->kind = 7u; u->name[0] = 0;
    xf_usr_info(k);
    if (!xf_usr_io || !xf_usr_io->read) return;
    at = xf_usr_io->at + k * XF_USR_ROOM;
    if (xf_usr_io->read(at, b, XF_USR_HDR) || xf_usr_hdr_ok(b, k)) return;
    nb = xf_usr_rd32(b + 12);
    {
        uint32_t crc = xf_usr_rd32(b + 16), n = xf_usr_rd32(b + 8);
        uint8_t lane = b[22], kind = b[23];
        char nm[17];
        for (i = 0; i < 16u && b[24 + i] >= 32u && b[24 + i] < 127u; i++) nm[i] = (char)b[24 + i];
        nm[i] = 0;
        for (i = 0; i < nb; i += sizeof b) {
            uint32_t m = nb - i < sizeof b ? nb - i : sizeof b;
            if (xf_usr_io->read(at + XF_USR_HDR + i, b, m)) return;
            c = xf_usr_crc(c, b, m);
        }
        if (c != crc) return;
        u->nbytes = nb; u->nsamp = n; u->lane = lane; u->kind = kind;
        memcpy(u->name, nm, sizeof nm);
    }
    u->ok = 1;
    xf_usr_info(k);
}
/* each loaded sound with a lane plays on that lane (after a genre's defaults or a random pick too: as HV-GTAR,
 * a loaded sound replaces the built-in one until it is erased; the DRUM SOUND page can still pick another) */
static void xf_usr_lanes(void)
{
    uint32_t k;
    for (k = 0; k < XF_USR_N; k++)
        if (xf_usr[k].ok && xf_usr[k].lane <= 16u) xt_lane_snd[xf_usr[k].lane] = (uint8_t)(XF_USR_BASE + k);
}
void xtra_usr_attach(const xf_usr_io_t *io)
{
    uint32_t k;
    xf_usr_io = io;
    for (k = 0; k < XF_USR_N; k++) xf_usr_load(k);
    xf_usr_lanes();
}
const char *xtra_usr_name(int k)
{
    if (k < 0 || k >= (int)XF_USR_N || !xf_usr[k].ok) return 0;
    return xf_usr[k].name[0] ? xf_usr[k].name : "-";
}
int xtra_usr_event(int *k)
{
    int e = xf_usr_ev;
    if (k) *k = xf_usr_ev_k;
    xf_usr_ev = 0;
    return e;
}
static void xf_usr_event(uint32_t e, uint32_t k) { xf_usr_ev = (uint8_t)e; xf_usr_ev_k = (uint8_t)k; }

/* core 0: user bytes into a ring, straight from flash (whole runs, not byte by byte) */
static void xf_usr_fill(xf_smp_ring_t *r, uint32_t take)
{
    uint32_t k = r->src - XF_SMP_N;
    while (take) {
        uint32_t pos = r->filled, o = pos & (XF_SMP_RING - 1u), m = XF_SMP_RING - o;
        if (m > take) m = take;
        if (k >= XF_USR_N || !xf_usr_io || xf_usr_io->read(xf_usr_io->at + k * XF_USR_ROOM + XF_USR_HDR + pos, r->buf + o, m)) {
            r->nbytes = pos;                     /* a read failed: the sound ends here */
            XF_PUB();
            r->nsamp = pos * 2u;
            return;
        }
        xf_smp_flash_reads++;
        XF_PUB();
        r->filled = pos + m;
        take -= m;
    }
}

/* ---- the page: SysEx F0 7D 'P' 'V' 'D' cmd ... F7 (7D: the non-commercial ID; HV-GTAR uses 'H' 'V' 'D'). Replies cmd | 0x40.
 *   01 HELLO -> 41: version 1, 8 sounds, room KiB 16, then per sound: loaded?, lane (127 none), kind, name (8 chars)
 *   02 BEGIN k len(3 x 7) -> 42 status        the sound is silent from now until a good commit
 *   03 DATA k off(3 x 7) + 7-in-8 bytes -> 43 status, got(3 x 7)  (written as it comes; the header last)
 *   04 COMMIT k crc(5 x 7) of the whole image -> 44 status   checked, read back, header written, its lane set
 *   05 ERASE k -> 45 status (the lane goes back to the built-in sound)     06 PLAY k -> 46 status (it plays once)
 * status: 0 ok, 1 no such sound, 2 length, 3 CRC, 4 not a sound image, 5 flash, 6 order, 7 no flash.
 * Each sector erased costs ~50 ms of silence (as a preset save); a full 16 KiB sound takes 4 erases. */
enum { UX_OK, UX_SLOT, UX_LEN, UX_CRC, UX_FORMAT, UX_FLASH, UX_ORDER, UX_NOFLASH };
static struct { uint8_t slot, open; uint32_t len, got, crc, erased, pgn, pgat; uint8_t hdr[XF_USR_HDR]; uint8_t pg[256]; } xf_ux PV_FEAT_BSS;
static void xf_usr_reply(uint32_t cmd, const uint8_t *p, uint32_t n)
{
    static uint8_t b[8 + 3 + XF_USR_N * 11u] PV_FEAT_BSS;
    uint32_t i;
    if (!xf_usr_io || !xf_usr_io->send) return;
    b[0] = 0xF0; b[1] = 0x7D; b[2] = 'P'; b[3] = 'V'; b[4] = 'D'; b[5] = (uint8_t)(cmd | 0x40u);
    for (i = 0; i < n && i < sizeof b - 7u; i++) b[6 + i] = p[i] & 0x7Fu;
    b[6 + i] = 0xF7;
    xf_usr_io->send(b, 7u + i);
}
static void xf_usr_status(uint32_t cmd, uint32_t st) { uint8_t s = (uint8_t)st; xf_usr_reply(cmd, &s, 1); }
static int xf_usr_flush(void)                   /* the page buffer into flash (its sectors erased as reached) */
{
    uint32_t base = xf_usr_io->at + xf_ux.slot * XF_USR_ROOM;
    if (!xf_ux.pgn) return 0;
    while (xf_ux.erased * 4096u < xf_ux.pgat + xf_ux.pgn) {
        if (xf_usr_io->erase(base + xf_ux.erased * 4096u)) return 1;
        xf_ux.erased++;
    }
    if (xf_ux.pgat < XF_USR_HDR) {               /* (the header's bytes wait: written last) */
        uint32_t skip = XF_USR_HDR - xf_ux.pgat;
        if (skip < xf_ux.pgn && xf_usr_io->write(base + XF_USR_HDR, xf_ux.pg + skip, xf_ux.pgn - skip)) return 1;
    } else if (xf_usr_io->write(base + xf_ux.pgat, xf_ux.pg, xf_ux.pgn)) return 1;
    xf_ux.pgat += xf_ux.pgn; xf_ux.pgn = 0;
    return 0;
}
static uint32_t xf_usr_commit(uint32_t k, uint32_t crc)
{
    uint32_t base = xf_usr_io->at + k * XF_USR_ROOM, i, nb, c = 0;
    if (!xf_ux.open || xf_ux.slot != k || xf_ux.got != xf_ux.len) return UX_ORDER;
    if (xf_ux.crc != crc) { xf_ux.open = 0; return UX_CRC; }
    if (xf_usr_flush()) { xf_ux.open = 0; return UX_FLASH; }
    xf_ux.open = 0;
    if (xf_usr_hdr_ok(xf_ux.hdr, k)) return UX_FORMAT;
    nb = xf_usr_rd32(xf_ux.hdr + 12);
    if (XF_USR_HDR + nb != xf_ux.len) return UX_FORMAT;
    for (i = 0; i < nb; i += sizeof xf_ux.pg) {  /* read back the data: its CRC must be the header's */
        uint32_t m = nb - i < sizeof xf_ux.pg ? nb - i : sizeof xf_ux.pg;
        if (xf_usr_io->read(base + XF_USR_HDR + i, xf_ux.pg, m)) return UX_FLASH;
        c = xf_usr_crc(c, xf_ux.pg, m);
    }
    if (c != xf_usr_rd32(xf_ux.hdr + 16)) return UX_FLASH;
    if (xf_usr_io->write(base, xf_ux.hdr, XF_USR_HDR)) return UX_FLASH;
    xf_usr_load(k);
    if (!xf_usr[k].ok) return UX_FLASH;
    xf_usr_lanes();
    return UX_OK;
}
/* every lane set to user sound k goes back to AUTO (the built-in sound of the kit) */
static void xf_usr_unlane(uint32_t k)
{
    uint32_t l;
    for (l = 0; l < 17u; l++) if (xt_lane_snd[l] == XF_USR_BASE + k) xt_lane_snd[l] = 255u;
}
void xtra_usr_sysex(const uint8_t *p, uint32_t n)
{
    uint32_t cmd, k;
    if (n < 5u || p[0] != 0x7Du || p[1] != 'P' || p[2] != 'V' || p[3] != 'D') return;
    cmd = p[4]; k = n > 5u ? p[5] : 0u;
    if (cmd == 0x01) {
        uint8_t r[3 + XF_USR_N * 11u];
        uint32_t i, j;
        r[0] = 1; r[1] = XF_USR_N; r[2] = XF_USR_ROOM >> 10;
        for (j = 0; j < XF_USR_N; j++) {
            uint8_t *o = r + 3 + j * 11u;
            o[0] = xf_usr[j].ok; o[1] = xf_usr[j].ok && xf_usr[j].lane <= 16u ? xf_usr[j].lane : 127u; o[2] = xf_usr[j].kind;
            for (i = 0; i < 8u; i++) o[3 + i] = 0;
            for (i = 0; i < 8u && xf_usr[j].ok && xf_usr[j].name[i]; i++) o[3 + i] = (uint8_t)xf_usr[j].name[i];
        }
        xf_usr_reply(0x01, r, sizeof r);
        return;
    }
    if (cmd < 0x02u || cmd > 0x06u) return;
    if (k >= XF_USR_N) { xf_usr_status(cmd, UX_SLOT); return; }
    if (cmd != 0x06u && (!xf_usr_io || !xf_usr_io->erase || !xf_usr_io->write || !xf_usr_io->read)) { xf_usr_status(cmd, UX_NOFLASH); return; }
    if (cmd == 0x02) {
        uint32_t len = n > 8u ? (uint32_t)p[6] | (uint32_t)p[7] << 7 | (uint32_t)p[8] << 14 : 0u;
        if (len < XF_USR_HDR + 1u || len > XF_USR_ROOM) { xf_usr_status(cmd, UX_LEN); return; }
        xf_usr[k].ok = 0;                        /* silent from now (its sectors are about to go) */
        xf_usr_cut(k);
        xf_ux.slot = (uint8_t)k; xf_ux.len = len; xf_ux.got = 0; xf_ux.crc = 0; xf_ux.erased = 0; xf_ux.pgn = 0; xf_ux.pgat = 0;
        xf_ux.open = 1;
        xf_usr_status(cmd, UX_OK);
    } else if (cmd == 0x03) {
        uint32_t off = n > 8u ? (uint32_t)p[6] | (uint32_t)p[7] << 7 | (uint32_t)p[8] << 14 : 0u, i = 9, st = UX_OK;
        if (!xf_ux.open || xf_ux.slot != k || off != xf_ux.got) st = UX_ORDER;
        while (st == UX_OK && i < n) {
            uint32_t msb = p[i++], b;
            for (b = 0; b < 7u && i < n; b++, i++) {
                uint8_t v = (uint8_t)(p[i] | ((msb >> b) & 1u) << 7);
                if (xf_ux.got >= xf_ux.len) { st = UX_LEN; break; }
                if (xf_ux.got < XF_USR_HDR) xf_ux.hdr[xf_ux.got] = v;
                xf_ux.crc = xf_usr_crc(xf_ux.crc, &v, 1);
                xf_ux.pg[xf_ux.pgn++] = v; xf_ux.got++;
                if (xf_ux.pgn == sizeof xf_ux.pg && xf_usr_flush()) { st = UX_FLASH; break; }
            }
        }
        if (st != UX_OK && st != UX_ORDER) xf_ux.open = 0;
        { uint8_t r[4] = {(uint8_t)st, (uint8_t)(xf_ux.got & 0x7Fu), (uint8_t)((xf_ux.got >> 7) & 0x7Fu), (uint8_t)((xf_ux.got >> 14) & 0x7Fu)};
          xf_usr_reply(cmd, r, 4); }
    } else if (cmd == 0x04) {
        uint32_t crc = 0, b, st;
        for (b = 0; b < 5u && 6u + b < n; b++) crc |= (uint32_t)(p[6 + b] & 0x7Fu) << (7u * b);
        st = n >= 11u ? xf_usr_commit(k, crc) : UX_LEN;
        if (st != UX_OK) { xf_usr_load(k); xf_usr_unlane(k); }   /* whatever is left: an empty slot, the built-in sound */
        xf_usr_event(st == UX_OK ? 1u : 4u, k);
        xf_usr_status(cmd, st);
    } else if (cmd == 0x05) {
        uint32_t st = UX_OK, z = 0;
        xf_usr[k].ok = 0;
        xf_usr_cut(k);
        xf_ux.open = 0;
        if (xf_usr_io->erase(xf_usr_io->at + k * XF_USR_ROOM) || xf_usr_io->write(xf_usr_io->at + k * XF_USR_ROOM, &z, 4)) st = UX_FLASH;
        xf_usr_load(k);
        xf_usr_unlane(k);
        xf_usr_event(3u, k);
        xf_usr_status(cmd, st);
    } else {
        xf_usr_status(cmd, xf_usr[k].ok ? UX_OK : UX_SLOT);
        if (xf_usr[k].ok) { xf_usr_aud = 1; xf_usr_aud_t0 = 0; xt_hit(XF_USR_BASE + k, 110u, 4096u); }
        xf_usr_event(2u, k);
    }
}
/* main loop (xtra_tick): a PLAY keeps the second core on for 2.5 s, so it sounds with the drums stopped */
static void xf_usr_tick(uint32_t now)
{
    if (!xf_usr_aud) return;
    if (!xf_usr_aud_t0) xf_usr_aud_t0 = now ? now : 1u;
    else if (now - xf_usr_aud_t0 > 2500u) xf_usr_aud = 0;
}
static int xf_usr_playing(void) { return xf_usr_aud != 0u; }
int xtra_usr_last(void) { return xf_usr_ev_k; }
