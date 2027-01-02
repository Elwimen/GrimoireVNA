# PC simulator (constitution III, T034): the firmware's screen code run on the PC.
# sim.c is the harness (stand-ins, LCD capture, scripted jog and touch, golden.h); scenarios/*.c
# drive the screens and take screenshots; scenarios/coverage.c walks every registered screen with
# the jog alone and with touch alone (SC-006); hw_quirks.c models the hardware behaviours that
# cause bugs (constitution III), under the real input drivers.
#
#   make check          build with sanitizers, run every scenario, compare every screen with
#                       golden.txt
#   make update-golden  rewrite golden.txt (only when a screen is meant to change)
#   make run            run the scenarios without comparing; pictures in out/ (PPM)
FW      = ../../firmware
INC     = -I. -Istub -I$(FW) -I$(FW)/ui -I$(FW)/ui/icons -I$(FW)/analysis -I$(FW)/modules -I$(FW)/drivers/usb \
          -I$(FW)/storage -I$(FW)/platform -I$(FW)/measure -I$(FW)/drivers -I$(FW)/lib \
          -I../../third_party/FatFs -I../../modules -I../../third_party/ft8_lib
SAN     = -fsanitize=address,undefined -fno-sanitize=object-size -fno-sanitize-recover=undefined
CFLAGS  = -O1 -g -w $(SAN) -DNANOVNA_F303 -DUI_COVERAGE -DSIM_HW -DHELPFILE_CORE_ONLY -DGV_MOD_HOST -D'GFX_CCM=__attribute__((section("sim_ccm")))' -DVERSION='"GrimoireVNA sim"' -DBUILD_DAY='"2026-01-01"'
OUT     = build
export ASAN_OPTIONS = detect_leaks=0

# The firmware's screen code and input drivers, each file built as it is for the unit (gfx.c
# through sim_gfx.c, si5351.c through sim_si5351.c), on the hardware models of hw_quirks.c, and
# the simulator's own
FWSRC   = $(addprefix $(FW)/ui/, placeholder.c theme.c text.c text_table.c text_keys.c fonts/fallback.c fontset.c \
            input.c input_hw.c screens/layouts.c screens/registry.c screens/screens.c screens/menu.c \
            screens/calibrate.c screens/calbands.c screens/settings_screen.c screens/keypad.c screens/textpad.c screens/check.c screens/band_list.c screens/tune.c screens/multi.c screens/saved.c screens/about.c screens/help.c screens/datetime.c screens/touchcal.c screens/chart.c screens/cable_screen.c screens/modules.c screens/module_view.c screens/circuit.c screens/flyout.c screens/usbdrive_screen.c icons/icons.c) $(FW)/analysis/antenna.c $(FW)/analysis/cable.c $(FW)/analysis/bands.c $(FW)/storage/helpfile.c $(FW)/measure/calwizard.c $(FW)/measure/calbulk.c $(FW)/measure/calsel.c $(FW)/drivers/buttons.c $(FW)/drivers/touch.c \
          $(FW)/modules/loader.c $(FW)/modules/api.c $(FW)/measure/tools.c $(FW)/modules/modrun.c $(FW)/lib/crc32.c $(FW)/analysis/port2.c ../../modules/dips.c ../../modules/lossgain.c ../../modules/filtercheck.c ../../modules/chokecheck.c ../../modules/coaxtest.c ../../modules/rlc.c ../../modules/lcmatch.c ../../modules/crystal.c ../../modules/counter.c ../../modules/modmeter.c ../../modules/siggen.c ../../modules/packet.c ../../modules/digital.c ../../modules/sstv.c ../../modules/textrx.c ../../modules/dcf77.c ../../modules/picrx.c ../../modules/nav.c ../../modules/mesh.c ../../modules/meshtas.c ../../third_party/ft8_lib/ft8_tx.c
SIMSRC  = sim.c sim_modules.c sim_receiver.c sim_usbdrive.c sim_testmod.c sim_gfx.c sim_si5351.c sim_measure.c hw_quirks.c fonts.c $(wildcard scenarios/*.c)

$(OUT)/sim: $(SIMSRC) $(FWSRC) $(FW)/ui/gfx.c $(FW)/drivers/si5351.c $(HEADERS) golden.h sim.h hw_quirks.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SIMSRC) $(FWSRC) -lm

HEADERS = $(wildcard $(FW)/*.h $(FW)/*/*.h $(FW)/*/*/*.h stub/*.h ../../modules/*.h)

$(OUT):
	mkdir -p $@ out

check: $(OUT)/sim
	./$(OUT)/sim --check golden.txt | tee $(OUT)/sim.log | grep -E "FAIL|states|golden|PASSED|FAILED"
	@grep -q "ALL PASSED" $(OUT)/sim.log
	@echo "ALL PASSED"

update-golden: $(OUT)/sim
	./$(OUT)/sim --update golden.txt | tail -n 3

run: $(OUT)/sim
	./$(OUT)/sim | tail -n 3

clean:
	rm -rf $(OUT) out

.PHONY: check update-golden run clean
