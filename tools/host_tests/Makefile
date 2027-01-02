# Host (PC) unit tests for firmware code that runs without the screen (constitution III).
#   make check     build and run every test, with sanitizers; ends with ALL PASSED
#   make pending   the tests written before their code; fail until it exists
# Each test_<name>.c includes the firmware source it tests.
FW      = ../../firmware
STUB    = ../sim/stub
INC     = -I$(STUB) -I$(FW) -I$(FW)/platform -I$(FW)/drivers -I$(FW)/drivers/usb -I$(FW)/measure \
          -I$(FW)/analysis -I$(FW)/storage -I$(FW)/ui -I$(FW)/modules -I$(FW)/lib -I../../third_party/FatFs
CFLAGS  = -O2 -Wall -Wextra -Wno-unused-function -Werror -fsanitize=address,undefined \
          -fno-sanitize-recover=undefined
OUT     = build
# A test's result must not be hidden by the pipe to tail
SHELL   = /bin/bash
.SHELLFLAGS = -o pipefail -c

# name: extra flags
TESTS   = chprintf si5351_h4 msc bandtables gfx theme text fonts fontpack input storage i2c calsel settings calfiles calstore calwizard calbulk antenna cable port2 loader bands fontstore results helpfile lcmatch crystal counter modmeter siggen packet digital stream sstv textrx dcf77 picrx nav mesh meshtas

$(OUT)/chprintf: test_chprintf.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/si5351_h4: test_si5351.c | $(OUT)
	$(CC) $(CFLAGS) -DNANOVNA_F303 $(INC) -o $@ $< -lm
$(OUT)/helpfile: test_helpfile.c $(FW)/storage/helpfile.c $(FW)/storage/helpfile.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/lcmatch: test_lcmatch.c ../../modules/lcmatch.c ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/crystal: test_crystal.c ../../modules/crystal.c ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/counter: test_counter.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/counter.c ../../modules/port2rx.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/modmeter: test_modmeter.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/modmeter.c ../../modules/port2rx.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/stream: test_stream.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/sstv: test_sstv.c ../../modules/sstv.c ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/textrx: test_textrx.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/textrx.c ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/dcf77: test_dcf77.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/dcf77.c ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/picrx: test_picrx.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/picrx.c ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/nav: test_nav.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/nav.c ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/meshtas: test_meshtas.c lora_tx.h ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../firmware/measure/tools.c ../../firmware/measure/tools.h ../../firmware/measure/simd.h ../../modules/meshtas.c ../../modules/fold_rx.h ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/mesh: test_mesh.c lora_tx.h ../../firmware/measure/tools.c ../../firmware/measure/tools.h ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/mesh.c ../../modules/lora_rx.h ../../modules/fm_rx.h ../../modules/port2rx.h ../../modules/setup.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/siggen: test_siggen.c card.h ../../modules/setup.h ../../modules/siggen.c ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/packet: test_packet.c ../sim/radio.h ../../firmware/measure/demod.h ../../firmware/measure/stream.h ../../modules/fm_rx.h ../../modules/ax25_rx.h ../../modules/port2rx.h card.h ../../modules/setup.h afsk_rx.h ../../modules/packet.c ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/digital: test_digital.c card.h ../../modules/slow_tx.h ../../modules/setup.h ../../modules/digital.c ../../third_party/ft8_lib/ft8_tx.c ../../third_party/ft8_lib/ft8_tx.h ../../third_party/ft8_lib/ft8_check.h ../../modules/gv_mod.h ../../modules/grimoire_module.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -I../../third_party/ft8_lib -o $@ $< ../../third_party/ft8_lib/ft8_tx.c -lm
$(OUT)/msc: test_msc.c $(FW)/drivers/usb/msc.c $(FW)/drivers/usb/msc.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

$(OUT)/bandtables: test_bandtables.c | $(OUT)
	$(CC) $(CFLAGS) -DNANOVNA_F303 $(INC) -o $@ $< -lm

$(OUT)/gfx: test_gfx.c $(FW)/ui/gfx.c $(FW)/ui/gfx.h $(FW)/ui/font.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

$(OUT)/theme: test_theme.c $(FW)/ui/theme.c $(FW)/ui/theme.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

$(OUT)/text: test_text.c $(FW)/ui/text.c $(FW)/ui/text.h $(FW)/ui/text_table.c $(FW)/ui/text_keys.c $(FW)/ui/text_table.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

# The fonts are generated here from the TTFs and the text table (needs tools/requirements.txt)
$(OUT)/fontgen/fonts.c: ../fontgen/fontgen.py $(FW)/ui/text/en.txt ../../third_party/fonts/*.ttf | $(OUT)
	python3 ../fontgen/fontgen.py --out $(OUT)/fontgen --pack $(OUT)/fontgen/BASE.GVF 2> $(OUT)/fontgen.log
	python3 ../fontgen/fontgen.py --pack $(OUT)/fontgen/DE.GVF --code DE --letters 'ÄÖÜäöüß' 2>> $(OUT)/fontgen.log
$(OUT)/fonts: test_fonts.c $(OUT)/fontgen/fonts.c $(FW)/ui/gfx.c $(FW)/ui/text.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I$(OUT)/fontgen -o $@ $< -lm

# Every test is rebuilt when a firmware or stub header changes (a stale binary once hid a break)
HEADERS = $(wildcard $(FW)/*.h $(FW)/*/*.h $(FW)/*/*/*.h ../sim/stub/*.h)
$(addprefix $(OUT)/,$(TESTS)): $(HEADERS)

$(OUT)/i2c: test_i2c.c $(FW)/drivers/i2c.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

$(OUT)/input: test_input.c $(FW)/ui/input.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

$(OUT)/fontpack: test_fontpack.c $(OUT)/fontgen/fonts.c $(FW)/ui/fontfile.c $(FW)/lib/crc32.c $(FW)/ui/gfx.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I$(OUT)/fontgen -o $@ $< -lm

# Tests written before their code (tasks.md US1: "write first, must fail"): not in check, so CI
# stays green; `make pending` builds and runs them, and fails until the code exists. When the
# code is written they move into TESTS (storage with T041, calsel with T044).
PENDING =
$(OUT)/storage: test_storage.c $(wildcard $(FW)/storage/gvc1.c) $(FW)/lib/crc32.c flash_model.h $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) -DNANOVNA_F303 $(INC) -o $@ $< -lm
$(OUT)/settings: test_settings.c $(FW)/storage/settings.c $(FW)/storage/gvc1.c $(FW)/drivers/si5351.c flash_model.h $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) -DNANOVNA_F303 $(INC) -o $@ $< -lm
# A blank card for the calibration files: 8 MB of FAT16, 512-byte clusters (needs dosfstools)
$(OUT)/card.img: | $(OUT)
	rm -f $@ && truncate -s 8M $@ && mkfs.vfat -F 16 -s 1 -n GRIMOIRE $@ > /dev/null || { rm -f $@; false; }
# NanoVNA-D's FatFs reads words unaligned on purpose (ff.c ld_word: the Cortex-M4 and the PC allow
# it), so this one test is built without the alignment check
$(OUT)/calfiles: test_calfiles.c $(FW)/storage/calfiles.c $(FW)/storage/gvc1.c $(HEADERS) | $(OUT) $(OUT)/card.img
	$(CC) $(CFLAGS) -fno-sanitize=alignment -DNANOVNA_F303 $(INC) -o $@ $< -lm
$(OUT)/results: test_results.c $(FW)/storage/results.c $(HEADERS) | $(OUT) $(OUT)/card.img
	$(CC) $(CFLAGS) -fno-sanitize=alignment -DNANOVNA_F303 $(INC) -o $@ $< -lm
$(OUT)/calstore: test_calstore.c $(FW)/measure/calstore.c $(FW)/measure/calsel.c $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/calwizard: test_calwizard.c $(FW)/measure/calwizard.c $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/calbulk: test_calbulk.c $(FW)/measure/calbulk.c $(FW)/measure/calwizard.c $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/bands: test_bands.c $(FW)/analysis/bands.c $(FW)/ui/text.c $(FW)/ui/text_table.c $(FW)/ui/text_keys.c $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/fontstore: test_fontstore.c $(OUT)/fontgen/fonts.c $(wildcard $(FW)/ui/fontstore.c) $(FW)/ui/fontfile.c $(FW)/lib/crc32.c $(FW)/ui/gfx.c flash_model.h $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I$(OUT)/fontgen -o $@ $< -lm
$(OUT)/antenna: test_antenna.c $(wildcard $(FW)/analysis/antenna.c) $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/cable: test_cable.c $(wildcard $(FW)/analysis/cable.c) $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/port2: test_port2.c $(wildcard $(FW)/analysis/port2.c) $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm
$(OUT)/loader: test_loader.c $(wildcard $(FW)/modules/loader.c) $(FW)/lib/crc32.c ../../modules/grimoire_module.h $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -I../../modules -o $@ $< -lm
$(OUT)/calsel: test_calsel.c $(wildcard $(FW)/measure/calsel.c) $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $< -lm

pending:
	@fails=0; for t in $(PENDING); do echo "== $$t"; \
	   if $(MAKE) -s $(OUT)/$$t >$(OUT)/$$t.build.log 2>&1; then arg=; [ $$t = calfiles ] && arg=$(OUT)/card.img; ASAN_OPTIONS=detect_leaks=0 ./$(OUT)/$$t $$arg | tail -n 2 || fails=1; \
	   else echo "   does not build yet: $$(grep -m1 -o 'fatal error: [^ ]*' $(OUT)/$$t.build.log)"; fails=1; fi; done; \
	 if [ $$fails = 0 ]; then echo "ALL PASSED: move them into TESTS"; else echo "PENDING: their code is not written yet"; exit 1; fi

$(OUT):
	mkdir -p $@

check: $(addprefix $(OUT)/,$(TESTS))
	@python3 ../textgen/textgen.py --check
	@python3 ../icongen/icongen.py --check
	@fails=0; for t in $(TESTS); do echo "== $$t"; arg=; [ $$t = calfiles -o $$t = results ] && arg=$(OUT)/card.img; ASAN_OPTIONS=detect_leaks=0 ./$(OUT)/$$t $$arg | tail -n 2 || fails=1; done; \
	 if [ $$fails = 0 ]; then echo "ALL PASSED"; else echo "FAILED"; exit 1; fi
	@$(if $(strip $(PENDING)),echo "(pending, written before their code: $(PENDING); see make pending)",true)

clean:
	rm -rf $(OUT)

.PHONY: check clean pending
