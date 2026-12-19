# PC simulator (constitution III): the firmware's UI, analyzer and storage code against a
# simulated antenna, calibration parts, jog, touch and LCD, in GrimoireVNA's configuration
# (modules and USB drive mode on).
#
#   make check          run every scenario with sanitizers; compare screenshots with golden.txt
#   make update-golden  rewrite golden.txt (only when a screen is meant to change; the goldens of
#                       record are made by CI's host gcc 13, see research R2)
#   make run            run without the golden comparison; screenshots in out/
FW      = ../../firmware
INC     = -I. -Istub -I$(FW) -I$(FW)/ui -I$(FW)/analysis -I$(FW)/modules -I$(FW)/drivers/usb \
          -I$(FW)/storage -I$(FW)/platform -I$(FW)/measure -I$(FW)/drivers -I$(FW)/lib \
          -I../../modules -I../../third_party/FatFs
SAN     = -fsanitize=address,undefined -fno-sanitize=object-size -fno-sanitize-recover=undefined
CFLAGS  = -O1 -g -w $(SAN) -DDT_MODS -DDT_USB_DRIVE
UISRC   = $(FW)/ui/dt_screens.c $(FW)/ui/dt_gfx.c $(FW)/ui/dt_fonts.c
OUT     = build
export ASAN_OPTIONS = detect_leaks=0

$(OUT)/sim: dt_sim.c golden.h $(UISRC) $(wildcard $(FW)/ui/*.c $(FW)/ui/*.h $(FW)/analysis/*.c $(FW)/modules/*) ../../modules/dips.c | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ dt_sim.c $(UISRC) -DDT_MOD_HOST ../../modules/dips.c -lm

$(OUT)/storage_test: storage_test.c | $(OUT)
	$(CC) -O1 -g -w $(SAN) -DNANOVNA_F303 $(INC) -o $@ $< -lm
$(OUT)/import_test: import_test.c | $(OUT)
	$(CC) -O1 -w -DNANOVNA_F303 $(INC) -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -lm

$(OUT):
	mkdir -p $@ out

check: $(OUT)/sim $(OUT)/storage_test $(OUT)/import_test
	./$(OUT)/sim --check golden.txt | tee $(OUT)/sim.log | tail -n 3
	@grep -q "ALL PASSED" $(OUT)/sim.log
	./$(OUT)/storage_test | tail -n 1
	./$(OUT)/import_test | tail -n 1
	@echo "ALL PASSED"

update-golden: $(OUT)/sim
	./$(OUT)/sim --update golden.txt | tail -n 3

run: $(OUT)/sim
	./$(OUT)/sim | tail -n 3

clean:
	rm -rf $(OUT) out

.PHONY: check update-golden run clean
