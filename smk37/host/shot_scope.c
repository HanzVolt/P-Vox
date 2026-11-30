/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3l: host frames of the AMP EG and FILTER pages while a note plays (EN and RU), for the oscilloscope (and, built
 * against v1.3k with -DSHOT_BEFORE, the drawn envelope it replaces). The sound is rendered by the real engine and copied
 * as the audio interrupt does (poli_scope_capture after every 256-frame half). Not firmware. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "note_inc.c"
#include "poli_fcore.c"
#include "polivoks_limited.c"
#include "poli_nav.c"
#include "poli_preset.c"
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




static void render_ms(uint32_t ms)
{
    static int32_t buf[2 * 256];
    uint32_t n = ms * 441u / 10u;
    while (n >= 256u) {
        memset(buf, 0, sizeof buf);
        polivoks_render(buf, 256u);
#ifndef SHOT_BEFORE
        poli_scope_capture(buf);
#endif
        n -= 256u;
    }
}
static void go_page(int turns) { int i; poli_nav_home(); for (i = 0; i < turns; i++) poli_nav_select_turn(1); }

int main(int argc, char **argv)
{
    static const struct { int slot, note, res; const char *name; } S[4] = {
        { 10, 60, 0, "saw-lead-11" }, { 11, 57, 0, "square-lead-12" }, { 64, 45, 120, "rough-reese-65-res127" },
        { 3, 45, 0, "sub-bass-04" } };
    static const struct { int turns, flat; const char *name; } PG[2] = { { 8, 8, "amp-eg" }, { 5, 5, "filter" } };
    const char *dir = argc > 1 ? argv[1] : ".";
    int lang, s, g, t;
    char path[300];
    poli_nav_view_t v;
    for (lang = 0; lang < 2; lang++)
        for (s = 0; s < 4; s++)
            for (g = 0; g < 2; g++) {
                poli_nav_init();
                poli_preset_init(0);
                pv_load(S[s].slot, 0);
                if (lang) poli_nav_lang_step(1);
                if (S[s].res) { go_page(5); poli_nav_knob(1, S[s].res); }   /* FILTER K2 RESONANCE up (clamps at 127) */
                go_page(PG[g].turns);
                poli_nav_view(&v);
                render_ms(60);
                poli_nav_midi((uint8_t)(0x90 | (poli_nav_midi_ch() - 1)), (uint8_t)S[s].note, 100);
                for (t = 0; t < 3; t++) {               /* 3 moments of the held note: 0.3, 0.6, 0.9 s */
                    render_ms(300);
                    poli_ui_draw();
                    snprintf(path, sizeof path, "%s/%s-%s-%s-t%d.ppm", dir, lang ? "ru" : "en", PG[g].name, S[s].name, t + 1);
                    write_ppm(path);
                    printf("%s  page %d (want %d), resonance %d\n", path, v.flat, PG[g].flat, S[s].res ? poli_nav_pos(SLOT_RES) : -1);
                }
                poli_nav_midi((uint8_t)(0x80 | (poli_nav_midi_ch() - 1)), (uint8_t)S[s].note, 0);
                render_ms(2500);
                poli_ui_draw();
                snprintf(path, sizeof path, "%s/%s-%s-%s-t4-silent.ppm", dir, lang ? "ru" : "en", PG[g].name, S[s].name);
                write_ppm(path);
            }
    return 0;
}
