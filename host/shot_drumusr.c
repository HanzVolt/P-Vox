/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3k: host frames of the drum swap on the DRUM SOUND page and its messages (EN and RU): the flash page's frames
 * (drumusr_fixture.h) loaded into a RAM model of the 8 store slots, then the real UI drawn. Not firmware.
 * Framebuffer and renderer as shot_penv.c. */
#define _DEFAULT_SOURCE 1
#define DINGHY_HOST 1
#define PV_SMP_BANK 1
#define XT_HOLD_DEFAULT 0
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_c2fx.c"
#include "poli_nav.c"
#include "poli_preset.c"
#include "drumusr_fixture.h"
#if BOARD_SMK37   /* the Elite's spectrum feed, as smk37/host/shot_seq64.c (built with -DSMK_SPEC_HOST_FEED) */
static int16_t host_spec[128];
int smk_spectrum_host_snap(int16_t *dst, int n) { int i; if (!dst || n < 1) return 0; if (n > 128) n = 128; for (i = 0; i < n; i++) dst[i] = host_spec[i]; return n; }
#endif

static uint16_t fb[240 * 240];

static void lcd_sync(void) {}

static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t row, col;
    if (!w || !h || x >= 240u || y >= 240u) return;
    if (x + w > 240u) w = 240u - x;
    if (y + h > 240u) h = 240u - y;
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            fb[(y + row) * 240u + x + col] = c;
}

static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t row, col;
    if (!w || !h || x >= 240u || y >= 240u) return;
    if (x + w > 240u) w = 240u - x;
    if (y + h > 240u) h = 240u - y;
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint16_t s = px[row * w + col];
            fb[(y + row) * 240u + x + col] = (uint16_t)((s >> 8) | (s << 8));
        }
    }
}

#include "gfx.c"
#include "poli_ui.c"

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    uint32_t i;
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = fb[i];
        uint8_t rgb[3];
        rgb[0] = (uint8_t)(((c >> 11) & 31u) * 255u / 31u);
        rgb[1] = (uint8_t)(((c >> 5) & 63u) * 255u / 63u);
        rgb[2] = (uint8_t)((c & 31u) * 255u / 31u);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}




static uint8_t fl[XF_USR_N * XF_USR_ROOM];
#define AT 0x00097000u
static int f_read(uint32_t off, void *p, uint32_t n) { if (off < AT || off - AT + n > sizeof fl) return -1; memcpy(p, fl + (off - AT), n); return 0; }
static int f_erase(uint32_t off) { if (off < AT || off - AT + 4096u > sizeof fl) return -8; memset(fl + (off - AT), 0xFF, 4096u); return 0; }
static int f_write(uint32_t off, const void *p, uint32_t n) { uint32_t i; if (off < AT || off - AT + n > sizeof fl) return -8; for (i = 0; i < n; i++) fl[off - AT + i] &= ((const uint8_t *)p)[i]; return 0; }
static void f_send(const uint8_t *p, uint32_t n) { (void)p; (void)n; }
static const xf_usr_io_t IO = { AT, f_read, f_erase, f_write, f_send };
static void sendall(const uint8_t *b, const uint16_t *len, uint32_t n) { uint32_t i, at = 0; for (i = 0; i < n; i++) { xtra_usr_sysex(b + at, len[i]); at += len[i]; } }
static void shot(const char *dir, int lang, const char *name)
{
    char path[256];
    poli_ui_draw();
    snprintf(path, sizeof path, "%s/%s-%s.ppm", dir, lang ? "ru" : "en", name);
    write_ppm(path);
    printf("%s\n", path);
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    int lang, e;
    memset(fl, 0xFF, sizeof fl);
    for (lang = 0; lang < 2; lang++) {
        poli_nav_init();
        poli_preset_init(0);
        xf_core2_boot(); xtra_init(); xtra_set_c2(3, 0);
        xtra_usr_attach(&IO);
        if (lang) poli_nav_lang_step(1);
        poli_nav_home();
        memset(fl, 0xFF, sizeof fl);
        sendall(fx_up_a_bytes, fx_up_a_len, FX_UP_A_N); sendall(fx_up_b_bytes, fx_up_b_len, FX_UP_B_N);
        while (xtra_usr_event(&e)) ;
        poli_nav_reserved(MSG_USR_LOADED);
        shot(dir, lang, "01-message-loaded");
        poli_nav_reserved(MSG_USR_PLAY);
        shot(dir, lang, "02-message-play");
        poli_nav_xtra_open(XW_DSND); xtra_knob(XW_DSND, 0, -40);   /* K1 KICK: K2 shows USER 1, loaded, with its name */
        shot(dir, lang, "03-drum-sound-kick-user1");
        xtra_knob(XW_DSND, 0, 15 - xtra_get(XW_DSND, 0));
        shot(dir, lang, "04-drum-sound-ride-user3");
        xtra_knob(XW_DSND, 1, 100);          /* K2 to the end of the list: USER 8, empty */
        shot(dir, lang, "05-drum-sound-user8-empty");
        xtra_knob(XW_DSND, 0, -40);          /* KICK, then CLEAR USER 1 from the page: the lane goes back to AUTO */
        xtra_usr_sysex(FX_ERASE_A, sizeof FX_ERASE_A);
        while (xtra_usr_event(&e)) ;
        poli_nav_reserved(MSG_USR_CLEARED);
        shot(dir, lang, "06-message-cleared");
        poli_nav_reserved(MSG_USR_FAILED);
        shot(dir, lang, "07-message-not-loaded");
    }
    return 0;
}
