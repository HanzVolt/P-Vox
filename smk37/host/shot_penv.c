/* v1.3h: host frames of the MOD->OSC (TO OSC) window with the PITCH ENV knobs K3/K4 (EN and RU), on DARK slots
 * 69 (808 Glide) and 71 (Screech, v1.3i) and on factory slot 1 (PITCH ENV OFF). Not firmware. Same framebuffer and renderer as shot_seqcursor.c (v1.3e). */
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



int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : ".";
    static const int SLOT[3] = { 68, 70, 0 };
    static const char *NAME[3] = { "toosc-dark69-808", "toosc-dark71-screech", "toosc-slot01-penv-off" };
    int lang, f, i, j, found;
    char path[256];
    poli_nav_view_t v;
    for (lang = 0; lang < 2; lang++)
        for (f = 0; f < 3; f++) {
            poli_nav_init();
            poli_preset_init(0);
            pv_load(SLOT[f], 0);
            if (lang) poli_nav_lang_step(1);
            poli_nav_home();
            for (found = 0, i = 0; i < 24 && !found; i++) {
                poli_nav_view(&v);
                for (j = 0; j < 4; j++) if (v.slot_kind[j] == SLOT_PENV_AMT) found = 1;
                if (!found) poli_nav_select_turn(1);
            }
            poli_ui_draw();
            printf("%s %s: PITCH ENV %s, amount %d st, decay knob %d, slot %d\n", lang ? "ru" : "en", NAME[f],
                   found ? "on screen" : "NOT FOUND", poli_nav_pos(SLOT_PENV_AMT), poli_nav_pos(SLOT_PENV_DEC), SLOT[f] + 1);
            snprintf(path, sizeof path, "%s/%s-%02d-%s.ppm", outdir, lang ? "ru" : "en", f + 1, NAME[f]);
            write_ppm(path);
        }
    return 0;
}
