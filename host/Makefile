# Host checks for the scratch Polivoks tree. Not the target link.
CC ?= gcc
ROOT := ..
FW := $(ROOT)/firmware/src
HOSTCFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -I$(FW) -I.
SANCFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fsanitize-trap=undefined -I$(FW) -I.
OUT ?= ../build/host-tests

.PHONY: test test-san clean

test: $(OUT)/test_fcore $(OUT)/test_voice $(OUT)/test_nav $(OUT)/test_safety $(OUT)/test_env $(OUT)/test_rpt_eg $(OUT)/test_tune $(OUT)/test_preset $(OUT)/test_drumstep $(OUT)/test_seq64 $(OUT)/test_padrec $(OUT)/test_amp_env $(OUT)/test_adsr_plot $(OUT)/test_spectrum $(OUT)/test_parity $(OUT)/test_playgen $(OUT)/test_drumsmp $(OUT)/test_arpsync $(OUT)/test_usbcin5 $(OUT)/test_usbcin5_ldr $(OUT)/test_seqcursor $(OUT)/test_sub $(OUT)/test_penv $(OUT)/test_seqmem $(OUT)/test_drumusr $(OUT)/test_c2guard $(OUT)/test_cutglide
	mkdir -p $(OUT)/wav $(OUT)/logs
	$(OUT)/test_fcore $(OUT)/wav | tee $(OUT)/logs/test_fcore.log
	$(OUT)/test_voice $(OUT)/wav | tee $(OUT)/logs/test_voice.log
	$(OUT)/test_nav | tee $(OUT)/logs/test_nav.log
	$(OUT)/test_safety | tee $(OUT)/logs/test_safety.log
	$(OUT)/test_env | tee $(OUT)/logs/test_env.log
	$(OUT)/test_rpt_eg | tee $(OUT)/logs/test_rpt_eg.log
	$(OUT)/test_tune | tee $(OUT)/logs/test_tune.log
	$(OUT)/test_preset | tee $(OUT)/logs/test_preset.log
	$(OUT)/test_drumstep | tee $(OUT)/logs/test_drumstep.log
	$(OUT)/test_seq64 | tee $(OUT)/logs/test_seq64.log
	$(OUT)/test_padrec | tee $(OUT)/logs/test_padrec.log
	$(OUT)/test_amp_env | tee $(OUT)/logs/test_amp_env.log
	$(OUT)/test_adsr_plot | tee $(OUT)/logs/test_adsr_plot.log
	$(OUT)/test_spectrum | tee $(OUT)/logs/test_spectrum.log
	$(OUT)/test_parity | tee $(OUT)/logs/test_parity.log
	$(OUT)/test_playgen | tee $(OUT)/logs/test_playgen.log
	$(OUT)/test_drumsmp | tee $(OUT)/logs/test_drumsmp.log
	$(OUT)/test_drumusr | tee $(OUT)/logs/test_drumusr.log
	$(OUT)/test_arpsync | tee $(OUT)/logs/test_arpsync.log
	$(OUT)/test_usbcin5 | tee $(OUT)/logs/test_usbcin5.log
	$(OUT)/test_usbcin5_ldr | tee $(OUT)/logs/test_usbcin5_ldr.log
	$(OUT)/test_seqcursor | tee $(OUT)/logs/test_seqcursor.log
	$(OUT)/test_sub $(OUT)/wav | tee $(OUT)/logs/test_sub.log
	$(OUT)/test_penv | tee $(OUT)/logs/test_penv.log
	$(OUT)/test_seqmem | tee $(OUT)/logs/test_seqmem.log
	$(OUT)/test_c2guard | tee $(OUT)/logs/test_c2guard.log
	$(OUT)/test_cutglide | tee $(OUT)/logs/test_cutglide.log

test-san: $(OUT)/test_fcore_san $(OUT)/test_voice_san $(OUT)/test_nav_san $(OUT)/test_safety_san $(OUT)/test_env_san $(OUT)/test_rpt_eg_san $(OUT)/test_tune_san $(OUT)/test_preset_san $(OUT)/test_drumstep_san $(OUT)/test_seq64_san $(OUT)/test_padrec_san $(OUT)/test_amp_env_san $(OUT)/test_adsr_plot_san $(OUT)/test_spectrum_san $(OUT)/test_parity_san $(OUT)/test_playgen_san $(OUT)/test_playgen_asan $(OUT)/test_drumsmp_san $(OUT)/test_arpsync_san $(OUT)/test_usbcin5_san $(OUT)/test_usbcin5_ldr_san $(OUT)/test_seqcursor_san $(OUT)/test_sub_san $(OUT)/test_penv_san $(OUT)/test_seqmem_san $(OUT)/test_drumusr_san $(OUT)/test_c2guard_san $(OUT)/test_cutglide_san
	mkdir -p $(OUT)/wav $(OUT)/logs
	$(OUT)/test_fcore_san $(OUT)/wav | tee $(OUT)/logs/test_fcore_san.log
	$(OUT)/test_voice_san $(OUT)/wav | tee $(OUT)/logs/test_voice_san.log
	$(OUT)/test_nav_san | tee $(OUT)/logs/test_nav_san.log
	$(OUT)/test_safety_san | tee $(OUT)/logs/test_safety_san.log
	$(OUT)/test_env_san | tee $(OUT)/logs/test_env_san.log
	$(OUT)/test_rpt_eg_san | tee $(OUT)/logs/test_rpt_eg_san.log
	$(OUT)/test_tune_san | tee $(OUT)/logs/test_tune_san.log
	$(OUT)/test_preset_san | tee $(OUT)/logs/test_preset_san.log
	$(OUT)/test_drumstep_san | tee $(OUT)/logs/test_drumstep_san.log
	$(OUT)/test_seq64_san | tee $(OUT)/logs/test_seq64_san.log
	$(OUT)/test_padrec_san | tee $(OUT)/logs/test_padrec_san.log
	$(OUT)/test_amp_env_san | tee $(OUT)/logs/test_amp_env_san.log
	$(OUT)/test_adsr_plot_san | tee $(OUT)/logs/test_adsr_plot_san.log
	$(OUT)/test_spectrum_san | tee $(OUT)/logs/test_spectrum_san.log
	$(OUT)/test_parity_san | tee $(OUT)/logs/test_parity_san.log
	$(OUT)/test_playgen_san | tee $(OUT)/logs/test_playgen_san.log
	$(OUT)/test_playgen_asan | tee $(OUT)/logs/test_playgen_asan.log
	$(OUT)/test_drumsmp_san | tee $(OUT)/logs/test_drumsmp_san.log
	$(OUT)/test_drumusr_san | tee $(OUT)/logs/test_drumusr_san.log
	$(OUT)/test_arpsync_san | tee $(OUT)/logs/test_arpsync_san.log
	$(OUT)/test_usbcin5_san | tee $(OUT)/logs/test_usbcin5_san.log
	$(OUT)/test_usbcin5_ldr_san | tee $(OUT)/logs/test_usbcin5_ldr_san.log
	$(OUT)/test_seqcursor_san | tee $(OUT)/logs/test_seqcursor_san.log
	$(OUT)/test_sub_san $(OUT)/wav | tee $(OUT)/logs/test_sub_san.log
	$(OUT)/test_penv_san | tee $(OUT)/logs/test_penv_san.log
	$(OUT)/test_seqmem_san | tee $(OUT)/logs/test_seqmem_san.log
	$(OUT)/test_c2guard_san | tee $(OUT)/logs/test_c2guard_san.log
	$(OUT)/test_cutglide_san | tee $(OUT)/logs/test_cutglide_san.log

$(OUT)/test_fcore: test_fcore.c $(FW)/poli_fcore.c $(FW)/poli_fcore.h wav_write.h
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_fcore.c -lm -o $@

$(OUT)/test_voice: test_voice.c $(FW)/polivoks_limited.c $(FW)/polivoks.h $(FW)/poli_fcore.c wav_write.h
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_voice.c -lm -o $@

$(OUT)/test_nav: test_nav.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_nav.c -lm -o $@

$(OUT)/test_safety: test_safety.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_safety.c -lm -o $@

$(OUT)/test_fcore_san: test_fcore.c $(FW)/poli_fcore.c wav_write.h
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_fcore.c -lm -o $@

$(OUT)/test_voice_san: test_voice.c $(FW)/polivoks_limited.c $(FW)/poli_fcore.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_voice.c -lm -o $@

$(OUT)/test_nav_san: test_nav.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_nav.c -lm -o $@

$(OUT)/test_safety_san: test_safety.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_safety.c -lm -o $@

$(OUT)/test_env: test_env.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_env.c -lm -o $@

$(OUT)/test_env_san: test_env.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_env.c -lm -o $@

$(OUT)/test_rpt_eg: test_rpt_eg.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_rpt_eg.c -lm -o $@

$(OUT)/test_rpt_eg_san: test_rpt_eg.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_rpt_eg.c -lm -o $@


$(OUT)/test_tune: test_tune.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_tune.c -lm -o $@

$(OUT)/test_tune_san: test_tune.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_tune.c -lm -o $@

PRESET_DEPS := test_preset.c $(FW)/poli_preset.c $(FW)/poli_preset.h $(FW)/poli_presets_factory.inc $(FW)/poli_name_font.inc $(FW)/poli_nav.c $(FW)/polivoks_limited.c

$(OUT)/test_preset: $(PRESET_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_preset.c -lm -o $@

$(OUT)/test_preset_san: $(PRESET_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_preset.c -lm -o $@

# Drum-Step (22 Nov 2026): the DRUM STEP page
DRUMSTEP_DEPS := test_drumstep.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/poli_xtra.c $(FW)/poli_xtra.h $(FW)/polivoks_limited.c

$(OUT)/test_drumstep: $(DRUMSTEP_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_drumstep.c -lm -o $@

$(OUT)/test_drumstep_san: $(DRUMSTEP_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_drumstep.c -lm -o $@

# Seq64 (22 Nov 2026): SEQ STEPS 1..64
SEQ64_DEPS := test_seq64.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/poli_xtra.c $(FW)/poli_xtra.h $(FW)/polivoks_limited.c
$(OUT)/test_seq64: $(SEQ64_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_seq64.c -lm -o $@
$(OUT)/test_seq64_san: $(SEQ64_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_seq64.c -lm -o $@
# Parity (23 Nov 2026): PAD REC, the EG plots, the analyser, the value-only repaint on the FM-1.
# test_padrec / test_amp_env / test_adsr_plot / test_spectrum are the Elite's suites built for the FM-1; test_parity is
# the FM-1 side (keybed pads, K4 cursor, the screen). It includes poli_ui.c and gfx.c,
# whose unused helpers need -Wno-unused-function (as the firmware build has).
PARITY_DEPS := $(wildcard $(FW)/*.c $(FW)/*.h $(FW)/*.inc)
PARITY_X := -Wno-unused-function -DSMK_SPEC_HOST_FEED -I$(ROOT)/firmware/gen -I$(ROOT)/firmware/hal
$(OUT)/test_padrec: test_padrec.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_padrec.c -lm -o $@
$(OUT)/test_padrec_san: test_padrec.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_padrec.c -lm -o $@
$(OUT)/test_amp_env: test_amp_env.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_amp_env.c -lm -o $@
$(OUT)/test_amp_env_san: test_amp_env.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_amp_env.c -lm -o $@
$(OUT)/test_adsr_plot: test_adsr_plot.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_adsr_plot.c -lm -o $@
$(OUT)/test_adsr_plot_san: test_adsr_plot.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_adsr_plot.c -lm -o $@
$(OUT)/test_spectrum: test_spectrum.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_spectrum.c -lm -o $@
$(OUT)/test_spectrum_san: test_spectrum.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_spectrum.c -lm -o $@
$(OUT)/test_parity: test_parity.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) $(PARITY_X) test_parity.c -lm -o $@
$(OUT)/test_parity_san: test_parity.c $(PARITY_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) $(PARITY_X) test_parity.c -lm -o $@
# PLAY GEN (25 Nov 2026): DRUM STEP i=2, a fresh random loop on every PLAY, USER untouched
PLAYGEN_DEPS := test_playgen.c $(FW)/poli_nav.c $(FW)/poli_xtra.c $(FW)/poli_padrec.inc $(FW)/polivoks_limited.c
PLAYGEN_X := -I$(ROOT)/firmware/gen
ASANCFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fsanitize=address -I$(FW) -I.
$(OUT)/test_playgen: $(PLAYGEN_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) $(PLAYGEN_X) test_playgen.c -lm -o $@
$(OUT)/test_playgen_san: $(PLAYGEN_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) $(PLAYGEN_X) test_playgen.c -lm -o $@
$(OUT)/test_playgen_asan: $(PLAYGEN_DEPS)
	mkdir -p $(OUT)
	$(CC) $(ASANCFLAGS) $(PLAYGEN_X) test_playgen.c -lm -o $@

# FM-1 DRUM STEP PLAY GEN frames (EN/RU, OFF/ON)
SHOT_PLAYGEN_DEPS := shot_playgen.c $(FW)/poli_nav.c $(FW)/poli_ui.c $(FW)/gfx.c $(FW)/poli_preset.c
$(OUT)/shot_playgen: $(SHOT_PLAYGEN_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function -DSMK_SPEC_HOST_FEED -I$(ROOT)/firmware/gen -I$(ROOT)/firmware/hal shot_playgen.c -lm -o $@

$(OUT)/test_sub: test_sub.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc wav_write.h
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_sub.c -lm -o $@
$(OUT)/test_sub_san: test_sub.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc wav_write.h
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_sub.c -lm -o $@
$(OUT)/test_penv: test_penv.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_penv.c -lm -o $@
$(OUT)/test_penv_san: test_penv.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_penv.c -lm -o $@
$(OUT)/test_seqmem: test_seqmem.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_seqmem.c -lm -o $@
$(OUT)/test_seqmem_san: test_seqmem.c $(FW)/*.c $(FW)/*.h $(FW)/*.inc
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_seqmem.c -lm -o $@

clean:
	rm -rf $(OUT)

# v1.3 drum samples (real DSP path; includes the IMA bank)
DRUMSMP_DEPS := test_drumsmp.c $(FW)/poli_nav.c $(FW)/poli_xtra.c $(FW)/poli_c2fx.c $(FW)/poli_drum_smp.h $(FW)/poli_drum_smp_data.inc $(FW)/poli_drum_smp_c0.inc wav_write.h
$(OUT)/test_drumsmp: $(DRUMSMP_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_drumsmp.c -lm -o $@
$(OUT)/test_drumsmp_san: $(DRUMSMP_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_drumsmp.c -lm -o $@

# v1.3k drum swap: the flash page's frames (drumusr_fixture.h, from tools/pvox_drum_fixture.js) into a RAM store model
DRUMUSR_DEPS := test_drumusr.c drumusr_fixture.h $(FW)/poli_nav.c $(FW)/poli_xtra.c $(FW)/poli_c2fx.c $(FW)/poli_drum_smp.h $(FW)/poli_drum_smp_data.inc $(FW)/poli_drum_smp_c0.inc $(FW)/poli_drum_usr.inc
$(OUT)/test_drumusr: $(DRUMUSR_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_drumusr.c -lm -o $@
$(OUT)/test_drumusr_san: $(DRUMUSR_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_drumusr.c -lm -o $@

# v1.3d: the arp on the shared clock grid (host/test_arpsync.c); USB-MIDI clock / transport under CIN 5 as well as CIN 0xF
# (host/test_usbcin5.c runs the real midi_in_event cut out of usb.c; the _ldr build is the update loader's copy: unchanged)
ARPSYNC_DEPS := test_arpsync.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/poli_xtra.c $(FW)/poli_xtra.h $(FW)/poli_padrec.inc $(FW)/polivoks_limited.c
$(OUT)/test_arpsync: $(ARPSYNC_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_arpsync.c -lm -o $@
$(OUT)/test_arpsync_san: $(ARPSYNC_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_arpsync.c -lm -o $@
$(OUT)/midi_in_event.inc: $(FW)/usb.c
	mkdir -p $(OUT)
	sed -n '/^static void midi_in_event/,/^}/p' $(FW)/usb.c > $@
$(OUT)/test_usbcin5: test_usbcin5.c $(OUT)/midi_in_event.inc
	$(CC) $(HOSTCFLAGS) -DMIDI_IN_EVENT_INC='"$(OUT)/midi_in_event.inc"' test_usbcin5.c -o $@
$(OUT)/test_usbcin5_ldr: test_usbcin5.c $(OUT)/midi_in_event.inc
	$(CC) $(HOSTCFLAGS) -DFELUCCA_LOADER -DMIDI_IN_EVENT_INC='"$(OUT)/midi_in_event.inc"' test_usbcin5.c -o $@
$(OUT)/test_usbcin5_san: test_usbcin5.c $(OUT)/midi_in_event.inc
	$(CC) $(SANCFLAGS) -DMIDI_IN_EVENT_INC='"$(OUT)/midi_in_event.inc"' test_usbcin5.c -o $@
$(OUT)/test_usbcin5_ldr_san: test_usbcin5.c $(OUT)/midi_in_event.inc
	$(CC) $(SANCFLAGS) -DFELUCCA_LOADER -DMIDI_IN_EVENT_INC='"$(OUT)/midi_in_event.inc"' test_usbcin5.c -o $@

# v1.3e: SELECT moves the SEQ record cursor during REC, writing nothing (host/test_seqcursor.c)
SEQCUR_DEPS := test_seqcursor.c $(FW)/poli_nav.c $(FW)/poli_nav.h $(FW)/poli_xtra.c $(FW)/poli_xtra.h $(FW)/poli_padrec.inc $(FW)/polivoks_limited.c
$(OUT)/test_seqcursor: $(SEQCUR_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) test_seqcursor.c -lm -o $@
$(OUT)/test_seqcursor_san: $(SEQCUR_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) test_seqcursor.c -lm -o $@

# v1.3j: post-boot P-VOX panel splash + Rough Reese sting (host/test_boot.c). Not in the default
# `make test` list historically; run it with `make test_boot`. Also the sting render.
BOOT_DEPS := test_boot.c $(FW)/poli_boot.c $(FW)/poli_boot_logo.h $(FW)/poli_boot_voice.h $(FW)/poli_boot_splash.h $(FW)/poli_preset.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c $(FW)/poli_ui.c $(FW)/gfx.c
BOOT_X := -Wno-unused-function -I$(ROOT)/firmware/gen -I$(ROOT)/firmware/hal
$(OUT)/test_boot: $(BOOT_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) $(BOOT_X) test_boot.c -lm -o $@
$(OUT)/test_boot_san: $(BOOT_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) $(BOOT_X) test_boot.c -lm -o $@
.PHONY: test_boot
test_boot: $(OUT)/test_boot
	mkdir -p $(OUT)/boot $(OUT)/logs
	$(OUT)/test_boot $(OUT)/boot | tee $(OUT)/logs/test_boot.log
$(OUT)/render_boot_sting: render_boot_sting.c $(FW)/poli_preset.c $(FW)/poli_nav.c $(FW)/polivoks_limited.c wav_write.h
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function -DDINGHY_HOST=1 render_boot_sting.c -lm -o $@

# v1.3m: the flash-save guard (fl_c2_guard.h, poli_c2fx.c) and the cutoff glide (polivoks_limited.c)
C2GUARD_DEPS := test_c2guard.c $(FW)/fl_c2_guard.h $(FW)/poli_c2fx.c $(FW)/poli_xtra.c $(FW)/poli_nav.c $(FW)/out_mute.h $(FW)/polivoks_limited.c
$(OUT)/test_c2guard: $(C2GUARD_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_c2guard.c -lm -o $@
$(OUT)/test_c2guard_san: $(C2GUARD_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_c2guard.c -lm -o $@
CUTGLIDE_DEPS := test_cutglide.c $(FW)/polivoks_limited.c $(FW)/poli_nav.c $(FW)/poli_preset.c
$(OUT)/test_cutglide: $(CUTGLIDE_DEPS)
	mkdir -p $(OUT)
	$(CC) $(HOSTCFLAGS) -Wno-unused-function test_cutglide.c -lm -o $@
$(OUT)/test_cutglide_san: $(CUTGLIDE_DEPS)
	mkdir -p $(OUT)
	$(CC) $(SANCFLAGS) -Wno-unused-function test_cutglide.c -lm -o $@
