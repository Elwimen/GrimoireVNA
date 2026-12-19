# PC simulator (constitution III): the firmware's screen code drawn on the PC.
# Since the DipStick screens were retired it draws the placeholder screen (screens.c), and the new
# screens join it as they are built (T034); storage_test.c tests the flash storage code.
#
#   make check          build with sanitizers, compare every screen with golden.txt, run the storage test
#   make update-golden  rewrite golden.txt (only when a screen is meant to change)
#   make run            draw the screens without comparing; pictures in out/ (PPM)
FW      = ../../firmware
INC     = -I. -Istub -I$(FW) -I$(FW)/ui -I$(FW)/analysis -I$(FW)/modules -I$(FW)/drivers/usb \
          -I$(FW)/storage -I$(FW)/platform -I$(FW)/measure -I$(FW)/drivers -I$(FW)/lib \
          -I../../third_party/FatFs
SAN     = -fsanitize=address,undefined -fno-sanitize=object-size -fno-sanitize-recover=undefined
CFLAGS  = -O1 -g -w $(SAN) -DNANOVNA_F303 -DVERSION='"GrimoireVNA sim"' -DDT_BUILD_DAY='"2026-01-01"'
OUT     = build
export ASAN_OPTIONS = detect_leaks=0

$(OUT)/screens: screens.c $(wildcard $(FW)/ui/*.c $(FW)/ui/fonts/fallback.*) $(HEADERS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ screens.c -lm

HEADERS = $(wildcard $(FW)/*.h $(FW)/*/*.h $(FW)/*/*/*.h stub/*.h)
$(OUT)/storage_test: storage_test.c $(HEADERS) | $(OUT)
	$(CC) -O1 -g -w $(SAN) -DNANOVNA_F303 $(INC) -o $@ $< -lm

$(OUT):
	mkdir -p $@ out

check: $(OUT)/screens $(OUT)/storage_test
	./$(OUT)/screens --check golden.txt | tee $(OUT)/screens.log | tail -n 3
	@grep -q "ALL PASSED" $(OUT)/screens.log
	./$(OUT)/storage_test | tail -n 1
	@echo "ALL PASSED"

update-golden: $(OUT)/screens
	./$(OUT)/screens --update golden.txt | tail -n 3

run: $(OUT)/screens
	./$(OUT)/screens | tail -n 3

clean:
	rm -rf $(OUT) out

.PHONY: check update-golden run clean
