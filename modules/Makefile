# DipStick modules for the NanoVNA-H4 firmware built with MODS=1.
#   make              every module: build/<NAME>.DSM, ready for the card's DIPSTICK/MODS folder
#   make clean
# One .c file per module, named after it (dips.c gives DIPS.DSM), plus crt.c.

CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
# The firmware's CPU and float calling convention: hard float, so floats pass in FPU registers both ways
ARCH    = -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CFLAGS  = $(ARCH) -I../firmware/modules -Os -std=c11 -Wall -Wextra -ffreestanding -fno-common -ffunction-sections \
          -fdata-sections -ffast-math -fsingle-precision-constant
LDFLAGS = $(ARCH) -nostdlib -nostartfiles -T mod.ld -Wl,--gc-sections,--no-warn-rwx-segments,-Map=$(basename $@).map

MODS := $(filter-out crt,$(basename $(wildcard *.c)))
OUT  := $(foreach m,$(MODS),build/$(shell echo $(m) | tr a-z A-Z).DSM)

all: $(OUT)

build/%.elf: %.c crt.c dt_mod.h ../firmware/modules/dt_mod_api.h mod.ld | build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< crt.c -lgcc
	$(SIZE) $@

.SECONDEXPANSION:
build/%.DSM: build/$$(shell echo % | tr A-Z a-z).elf
	$(OBJCOPY) -O binary $< build/$*.bin
	python3 dsm_pack.py build/$*.bin $@

build:
	mkdir -p build

clean:
	rm -rf build

.PRECIOUS: build/%.elf
.PHONY: all clean
