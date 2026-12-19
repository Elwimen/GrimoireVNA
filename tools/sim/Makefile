# PC simulator (constitution III, T034): the firmware's screen code run on the PC.
# sim.c is the harness (stand-ins, LCD capture, scripted jog and touch, golden.h); scenarios/*.c
# drive the screens and take screenshots; scenarios/coverage.c walks every registered screen with
# the jog alone and with touch alone (SC-006). storage_test.c tests the flash storage code.
#
#   make check          build with sanitizers, run every scenario, compare every screen with
#                       golden.txt, run the storage test
#   make update-golden  rewrite golden.txt (only when a screen is meant to change)
#   make run            run the scenarios without comparing; pictures in out/ (PPM)
FW      = ../../firmware
INC     = -I. -Istub -I$(FW) -I$(FW)/ui -I$(FW)/analysis -I$(FW)/modules -I$(FW)/drivers/usb \
          -I$(FW)/storage -I$(FW)/platform -I$(FW)/measure -I$(FW)/drivers -I$(FW)/lib \
          -I../../third_party/FatFs
SAN     = -fsanitize=address,undefined -fno-sanitize=object-size -fno-sanitize-recover=undefined
CFLAGS  = -O1 -g -w $(SAN) -DNANOVNA_F303 -DUI_COVERAGE -DVERSION='"GrimoireVNA sim"' -DDT_BUILD_DAY='"2026-01-01"'
OUT     = build
export ASAN_OPTIONS = detect_leaks=0

# The firmware's screen code, each file built as it is for the unit (gfx.c through sim_gfx.c),
# and the simulator's own
FWSRC   = $(addprefix $(FW)/ui/, placeholder.c theme.c text.c text_table.c fonts/fallback.c fontset.c \
            input.c screens/layouts.c screens/registry.c)
SIMSRC  = sim.c sim_gfx.c fonts.c $(wildcard scenarios/*.c)

$(OUT)/sim: $(SIMSRC) $(FWSRC) $(FW)/ui/gfx.c $(HEADERS) golden.h sim.h | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SIMSRC) $(FWSRC) -lm

HEADERS = $(wildcard $(FW)/*.h $(FW)/*/*.h $(FW)/*/*/*.h stub/*.h)
$(OUT)/storage_test: storage_test.c $(HEADERS) | $(OUT)
	$(CC) -O1 -g -w $(SAN) -DNANOVNA_F303 $(INC) -o $@ $< -lm

$(OUT):
	mkdir -p $@ out

check: $(OUT)/sim $(OUT)/storage_test
	./$(OUT)/sim --check golden.txt | tee $(OUT)/sim.log | grep -E "FAIL|states|golden|PASSED|FAILED"
	@grep -q "ALL PASSED" $(OUT)/sim.log
	./$(OUT)/storage_test | tail -n 1
	@echo "ALL PASSED"

update-golden: $(OUT)/sim
	./$(OUT)/sim --update golden.txt | tail -n 3

run: $(OUT)/sim
	./$(OUT)/sim | tail -n 3

clean:
	rm -rf $(OUT) out

.PHONY: check update-golden run clean
