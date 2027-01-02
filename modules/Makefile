# GrimoireVNA modules (T100), from DipStick's overlay-poc modules/Makefile. GPL v3 or later.
#   make              every module: build/<NAME>.GVM, ready for the card's GRIMOIRE/MODULES folder
#   make clean
# One .c file per module, named after it (dips.c gives DIPS.GVM), plus crt.c, and the firmware's
# analysis code where a module uses it (SRC_ below). The names are 8 letters at most, for the card.

CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
# The firmware's CPU and float calling convention: hard float, so floats pass in FPU registers both ways
ARCH    = -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CFLAGS  = $(ARCH) -I. -Os -std=c11 -Wall -Wextra -ffreestanding -fno-common -ffunction-sections \
          -fdata-sections -ffast-math -fsingle-precision-constant
LDFLAGS = $(ARCH) -nostdlib -nostartfiles -T mod.ld -Wl,--gc-sections,--no-warn-rwx-segments,-Map=$(basename $@).map

CARD := dips rlc lcmatch crystal lossgain filter choke coaxtest counter modmeter siggen packet digital sstv textrx dcf77 picrx nav mesh meshtas
MODS := $(CARD)
OUT  := $(foreach m,$(MODS),build/$(shell echo $(m) | tr a-z A-Z).GVM)

# What a module uses of the firmware's analysis code goes into its file (only the functions it calls)
FW    = ../firmware
MATH  = $(FW)/measure/vna_math.c
SRC_lossgain = lossgain.c $(FW)/analysis/port2.c $(MATH)
SRC_filter   = filtercheck.c $(FW)/analysis/port2.c $(MATH)
SRC_choke    = chokecheck.c $(FW)/analysis/port2.c $(MATH)
SRC_counter  = counter.c $(MATH)
SRC_modmeter = modmeter.c $(MATH)
FT8 = ../third_party/ft8_lib
SRC_dcf77 = dcf77.c $(MATH)
SRC_picrx = picrx.c $(MATH)
SRC_nav = nav.c $(MATH)
SRC_mesh = mesh.c $(MATH)
SRC_meshtas = meshtas.c $(MATH)
SRC_textrx = textrx.c $(MATH)
SRC_packet = packet.c $(MATH)
SRC_digital = digital.c $(FT8)/ft8_tx.c
SRC_coaxtest = coaxtest.c $(FW)/analysis/cable.c $(MATH)
src   = $(or $(SRC_$(1)),$(1).c)
CFLAGS += -DGV_MOD_CARD -I../third_party/ft8_lib -I$(FW)/analysis -I$(FW)/measure -D__USE_VNA_MATH__ -D__FPU_PRESENT=1 -D__FPU_USED=1 '-D__STATIC_INLINE=static inline'

all: $(OUT)

.SECONDEXPANSION:
# Counter, Packet, Pictures and Meshtastic fill their 14 KB: compiled as one piece they are some 100 bytes smaller (2027-01-02)
build/counter.elf build/packet.elf build/picrx.elf build/meshtas.elf: CFLAGS += -flto
build/meshtas.elf: CFLAGS += -fno-tree-loop-distribute-patterns   # (no memmove here)

build/%.elf: $$(call src,%) crt.c gv_mod.h port2rx.h setup.h fm_rx.h ax25_rx.h lora_rx.h fold_rx.h slow_tx.h $(FW)/measure/simd.h grimoire_module.h mod.ld Makefile | build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(call src,$*) crt.c -lgcc
	$(SIZE) $@

build/%.GVM: build/$$(shell echo % | tr A-Z a-z).elf
	$(OBJCOPY) -O binary $< build/$*.bin
	python3 gvm_pack.py build/$*.bin $@

build:
	mkdir -p build

clean:
	rm -rf build

.PRECIOUS: build/%.elf
.PHONY: all clean
