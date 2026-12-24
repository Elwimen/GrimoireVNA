# GrimoireVNA modules (T100), from DipStick's overlay-poc modules/Makefile. GPL v3 or later.
#   make              every module: build/<NAME>.GVM, ready for the card's GRIMOIRE/MODULES folder
#   make clean
# One .c file per module, named after it (dips.c gives DIPS.GVM), plus crt.c. Only the modules in
# CARD build as card files: the others are built in only (they use the firmware's analysis code;
# README.md lists which are which).

CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
# The firmware's CPU and float calling convention: hard float, so floats pass in FPU registers both ways
ARCH    = -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CFLAGS  = $(ARCH) -I. -Os -std=c11 -Wall -Wextra -ffreestanding -fno-common -ffunction-sections \
          -fdata-sections -ffast-math -fsingle-precision-constant
LDFLAGS = $(ARCH) -nostdlib -nostartfiles -T mod.ld -Wl,--gc-sections,--no-warn-rwx-segments,-Map=$(basename $@).map

CARD := dips rlc lcmatch
MODS := $(CARD)
OUT  := $(foreach m,$(MODS),build/$(shell echo $(m) | tr a-z A-Z).GVM)

all: $(OUT)

build/%.elf: %.c crt.c gv_mod.h grimoire_module.h mod.ld | build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< crt.c -lgcc
	$(SIZE) $@

.SECONDEXPANSION:
build/%.GVM: build/$$(shell echo % | tr A-Z a-z).elf
	$(OBJCOPY) -O binary $< build/$*.bin
	python3 gvm_pack.py build/$*.bin $@

build:
	mkdir -p build

clean:
	rm -rf build

.PRECIOUS: build/%.elf
.PHONY: all clean
