/* SPDX-License-Identifier: GPL-3.0-only */
/* v1.3d: USB-MIDI realtime (clock F8, start FA, continue FB, stop FC) is taken whether the host sends it as a single-byte
 * packet under CIN 0xF (the standard) or under CIN 5. The function under test is the real midi_in_event from
 * firmware/src/usb.c, cut out by the Makefile (build/midi_in_event.inc) and run against stubs. A SysEx end (CIN 5, F7) is
 * not realtime and is still a SysEx byte; realtime never touches the SysEx state. Built twice: normal, and with
 * -DFELUCCA_LOADER (the update loader's copy must stay as it was: CIN 5 realtime is NOT queued there). Host only. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define FELUCCA_OTA 0
#define MQ 64u
#define RING_PUBLISH() ((void)0)
static struct { uint32_t sx_on, rx_bad; } usb;
static uint32_t midi_in_q[MQ], mi_w, mi_r;
static uint32_t sysex_calls, sysex_last[16];
static void sysex_byte(uint8_t b) { if (sysex_calls < 16) sysex_last[sysex_calls] = b; sysex_calls++; }
#include MIDI_IN_EVENT_INC
static int fail, npass;
static void expect(const char *name, int ok, const char *detail)
{
    printf("%s %s  %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) fail++; else npass++;
}
static void clear(void) { mi_w = mi_r = 0; sysex_calls = 0; usb.sx_on = 0; usb.rx_bad = 0; }
static uint32_t pkt(uint32_t cin, uint32_t b1, uint32_t b2, uint32_t b3) { return cin | b1 << 8 | b2 << 16 | b3 << 24; }
int main(void)
{
    static const uint8_t RT[4] = { 0xF8, 0xFA, 0xFB, 0xFC };
    int i, ok;
#ifndef FELUCCA_LOADER
    char d[160];
#endif
    fail = npass = 0;
    ok = 1; clear();
    for (i = 0; i < 4; i++) midi_in_event(pkt(0xF, RT[i], 0, 0));
    for (i = 0; i < 4; i++) if (midi_in_q[i] != (0xFu | (uint32_t)RT[i] << 8)) ok = 0;
    expect("cin_f_realtime_queued", ok && mi_w == 4 && sysex_calls == 0, "F8 FA FB FC under CIN 0xF queued as before");
#ifndef FELUCCA_LOADER
    ok = 1; clear();
    for (i = 0; i < 4; i++) midi_in_event(pkt(5, RT[i], 0, 0));
    for (i = 0; i < 4; i++) if (midi_in_q[i] != (0xFu | (uint32_t)RT[i] << 8)) ok = 0;
    snprintf(d, sizeof d, "queued %u, sysex bytes %u, queue words 0F F8 / 0F FA / 0F FB / 0F FC", mi_w, sysex_calls);
    expect("cin_5_realtime_queued_as_cin_f", ok && mi_w == 4 && sysex_calls == 0, d);
    clear(); usb.sx_on = 1;
    midi_in_event(pkt(5, 0xF8, 0, 0)); midi_in_event(pkt(5, 0xFC, 0, 0)); midi_in_event(pkt(0xF, 0xFA, 0, 0));
    expect("realtime_keeps_sysex_state", usb.sx_on == 1 && mi_w == 3, "a SysEx in progress is not aborted by clock / stop under CIN 5 or CIN 0xF");
    clear(); midi_in_event(pkt(5, 0xF7, 0, 0));
    expect("sysex_end_cin5_still_sysex", mi_w == 0 && sysex_calls == 1 && sysex_last[0] == 0xF7, "CIN 5 with F7 (SysEx end) goes to the SysEx path, not the queue");
    clear(); midi_in_event(pkt(5, 0xF1, 0, 0)); midi_in_event(pkt(5, 0xFE, 0, 0)); midi_in_event(pkt(5, 0xF9, 0, 0)); midi_in_event(pkt(5, 0xFD, 0, 0));
    expect("cin5_other_bytes_not_queued", mi_w == 0 && sysex_calls == 4, "CIN 5 with F1 / FE / F9 / FD (not clock or transport) is not queued");
#else
    clear(); for (i = 0; i < 4; i++) midi_in_event(pkt(5, RT[i], 0, 0));
    expect("loader_cin5_unchanged", mi_w == 0 && sysex_calls == 4, "update loader build: CIN 5 realtime behaves as in v1.3c (not queued; swallowed by the SysEx path)");
#endif
    ok = 1; clear();
    midi_in_event(pkt(9, 0x90, 60, 100)); midi_in_event(pkt(8, 0x80, 60, 0)); midi_in_event(pkt(0xE, 0xE0, 0, 0x40)); midi_in_event(pkt(0xB, 0xB0, 123, 0));
    if (mi_w != 4) ok = 0;
    expect("channel_messages_unchanged", ok && usb.rx_bad == 0, "note on / off, pitch bend, CC still queued");
    clear(); midi_in_event(pkt(0xF, 0xFE, 0, 0)); midi_in_event(pkt(0xF, 0xFF, 0, 0)); midi_in_event(pkt(0xF, 0xF9, 0, 0));
    expect("cin_f_other_realtime_ignored", mi_w == 0, "active sensing / reset / F9 under CIN 0xF still ignored");
    clear(); midi_in_event(pkt(4, 0xF0, 0x7E, 0x7F)); midi_in_event(pkt(7, 0x01, 0x02, 0xF7));
    expect("sysex_packets_unchanged", mi_w == 0 && sysex_calls == 6, "CIN 4 / 7 SysEx packets still reach sysex_byte (3 + 3 bytes)");
    printf("HOST-USBCIN5 %s %d PASS %d FAIL\n", fail ? "FAIL" : "PASS", npass, fail);
    return fail ? 1 : 0;
}
