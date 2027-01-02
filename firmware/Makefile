# GrimoireVNA firmware for the NanoVNA-H4 (STM32F303CC).
# Based on the NanoVNA-D / DipStick Makefile (GPLv3, see CREDITS.md).
#
#   make              firmware/build/grimoire.dfu, .hex, .elf (part A .bin alone)
#   make size-check   fail if part A, part B or fixed RAM is over budget (constitution II)
#   make flash        write the .dfu with dfu-util; a running unit is put in DFU mode first
#                     (PORT=/dev/ttyACMn if more than one unit is connected)
#
# Build times in the firmware are always UTC; SOURCE_DATE_EPOCH makes builds reproducible.
export TZ := UTC

USE_OPT = -Os -ggdb -fomit-frame-pointer --specs=nano.specs -fstack-usage -std=c11
USE_OPT+= -ffast-math -fsingle-precision-constant -fno-reorder-blocks
USE_COPT =
USE_CPPOPT = -fno-rtti
USE_LINK_GC = yes
USE_LDOPT = --defsym=__dt_mods=1
USE_LTO = no
USE_THUMB = yes
USE_VERBOSE_COMPILE ?= no
USE_SMART_BUILD = yes
USE_FPU = hard
# main() and the USB commands: 64 over ChibiOS's 512, the deepest calls are 532 with an interrupt (tools/memview)
USE_PROCESS_STACKSIZE = 0x240
USE_EXCEPTIONS_STACKSIZE = 0x100

ifeq ($(VERSION),)
  VERSION = "GrimoireVNA $(shell git describe --tags --always --dirty 2>/dev/null)"
endif

PROJECT = grimoire
CHIBIOS = ../third_party/ChibiOS
FATFS   = ../third_party/FatFs
PROJ    = .

include $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/mk/startup_stm32f3xx.mk
include $(CHIBIOS)/os/hal/hal.mk
include $(CHIBIOS)/os/hal/ports/STM32/STM32F3xx/platform.mk
include platform/board.mk
include $(CHIBIOS)/os/hal/osal/rt/osal.mk
include $(CHIBIOS)/os/rt/rt.mk
include $(CHIBIOS)/os/common/ports/ARMCMx/compilers/GCC/mk/port_v7m.mk
include $(CHIBIOS)/os/hal/lib/streams/streams.mk

LDSCRIPT = platform/h4.ld

# Firmware layers (plan.md). Several files still #include others from the DipStick layout;
# those are split into separately compiled files story by story.
FWDIRS = . platform drivers drivers/usb measure analysis storage ui ui/fonts ui/icons modules lib shell ../modules

# NanoVNA-D's own chprintf (lib/chprintf_vna.c) replaces ChibiOS's. DipStick got it by the order of
# its source folders; here a unique file name makes it explicit.
CSRC = $(STARTUPSRC) $(KERNSRC) $(PORTSRC) $(OSALSRC) $(HALSRC) $(PLATFORMSRC) $(BOARDSRC) \
       $(filter-out %/streams/chprintf.c,$(STREAMSSRC)) lib/chprintf_vna.c \
       $(FATFS)/ff.c $(FATFS)/ffunicode.c \
       ui/fonts/numfont16x22.c ui/fonts/Font5x7.c ui/fonts/Font6x10.c ui/fonts/Font7x11b.c \
       ui/fonts/Font11x14.c \
       drivers/usb/usbcfg.c drivers/usb/msc.c drivers/usb/usbdrive.c \
       main.c lib/common.c drivers/si5351.c drivers/tlv320aic3204.c measure/dsp.c measure/sweep.c measure/cal_apply.c ui/plot.c ui/ui.c \
       drivers/lcd_st7796s.c drivers/sd_spi.c drivers/buttons.c drivers/touch.c drivers/flash.c drivers/battery.c drivers/rtc.c drivers/i2c.c platform/hardware.c platform/memmap.c platform/chip.c measure/vna_math.c \
       ui/gfx.c ui/theme.c ui/text.c ui/text_table.c ui/text_keys.c ui/placeholder.c ui/fonts/fallback.c ui/icons/icons.c ui/fontfile.c ui/fontstore.c lib/crc32.c ui/input.c ui/fontset.c ui/screens/layouts.c ui/screens/registry.c ui/input_hw.c \
       ui/screens/screens.c ui/screens/menu.c ui/screens/calibrate.c ui/screens/calbands.c ui/screens/settings_screen.c ui/screens/keypad.c ui/screens/textpad.c ui/screens/check.c ui/screens/band_list.c ui/screens/tune.c ui/screens/multi.c ui/screens/saved.c ui/screens/about.c ui/screens/help.c ui/screens/datetime.c ui/screens/touchcal.c ui/screens/chart.c ui/screens/cable_screen.c analysis/cable.c storage/results.c platform/dfu.c storage/gvc1.c measure/calsel.c storage/settings.c storage/calfiles.c storage/helpfile.c measure/calstore.c measure/calwizard.c measure/calbulk.c \
       analysis/antenna.c analysis/bands.c \
       modules/loader.c modules/api.c measure/receiver.c modules/modrun.c modules/builtin.c ../modules/dips.c ../modules/lossgain.c ../modules/filtercheck.c ../modules/chokecheck.c ../modules/coaxtest.c ../modules/rlc.c analysis/port2.c storage/modfiles.c ui/screens/modules.c ui/screens/module_view.c ui/screens/circuit.c ui/screens/flyout.c ui/screens/usbdrive_screen.c

CPPSRC =
ASMSRC = $(STARTUPASM) $(PORTASM) $(OSALASM)
INCDIR = $(STARTUPINC) $(KERNINC) $(PORTINC) $(OSALINC) $(HALINC) $(PLATFORMINC) $(BOARDINC) \
         $(STREAMSINC) $(FATFS) $(FWDIRS)

MCU  = cortex-m4
TRGT = arm-none-eabi-
CC   = $(TRGT)gcc
CPPC = $(TRGT)g++
LD   = $(TRGT)gcc
CP   = $(TRGT)objcopy
AS   = $(TRGT)gcc -x assembler-with-cpp
AR   = $(TRGT)ar
OD   = $(TRGT)objdump
SZ   = $(TRGT)size
HEX  = $(CP) -O ihex
BIN  = $(CP) -O binary -R .partb -R .gv_partc -R .gvb_dips -R .gvb_lossgain -R .gvb_filtercheck -R .gvb_chokecheck -R .gvb_coaxtest -R .gvb_rlc -R .gv_partc_end
ELF  = $(CP) -O elf
AOPT =
TOPT = -mthumb -DTHUMB
CWARN = -Wall -Wextra -Wundef -Wstrict-prototypes
CPPWARN = -Wall -Wextra -Wundef

BUILD_EPOCH := $(shell echo $${SOURCE_DATE_EPOCH:-$$(date +%s)})
BUILD_ID    := 0x$(shell printf '%08x' $(BUILD_EPOCH))
BUILD_DAY   := $(shell date -u -d @$(BUILD_EPOCH) +%Y-%m-%d)
BUILD_HM    := $(shell date -u -d @$(BUILD_EPOCH) +%H:%M)
export SOURCE_DATE_EPOCH := $(BUILD_EPOCH)

# Modules and USB drive mode are core features of GrimoireVNA (spec Story 6)
UDEFS = -DARM_MATH_CM4 -DVERSION=\"$(VERSION)\" -DNANOVNA_F303 \
        -DGV_MOD_BUILTIN -DBUILD_ID=$(BUILD_ID)u -DBUILD_DAY=\"$(BUILD_DAY)\" -DBUILD_HM=\"$(BUILD_HM)\" \
        -DVNA_AUTO_SELECT_RTC_SOURCE
ifeq ($(DEBUG),1)
  UDEFS += -DGRIMOIRE_DEBUG
endif
# The i2cspeed command (tools/dev/i2c_speed.py), for trying the bus: never in a release
ifeq ($(I2C_SPEED_TEST),1)
  UDEFS += -DI2C_SPEED_TEST
endif
UADEFS =
UINCDIR =
ULIBDIR =
ULIBS = -lm

RULESPATH = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC
include $(RULESPATH)/rules.mk

# What runs per sweep point or per pixel is built for speed
HOT_SRC = dsp vna_math
$(addprefix $(OBJDIR)/,$(addsuffix .o,$(HOT_SRC))): OPT := $(subst -Os,-O2,$(OPT))

DFU = $(BUILDDIR)/$(PROJECT).dfu
all: $(DFU)
$(DFU): $(BUILDDIR)/$(PROJECT).elf $(BUILDDIR)/$(PROJECT).bin ../tools/dfuse_pack.py
	@echo Creating $@
	@$(CP) -O binary -j .partb -j .gv_partc -j .gvb_dips -j .gvb_lossgain -j .gvb_filtercheck -j .gvb_chokecheck -j .gvb_coaxtest -j .gvb_rlc -j .gv_partc_end $< $(BUILDDIR)/$(PROJECT)-partB.bin
	@python3 ../tools/dfuse_pack.py $@ \
	   0x08000000:$(BUILDDIR)/$(PROJECT).bin \
	   0x$$($(TRGT)nm $< | awk '$$3 == "__partb_start" {print $$1}'):$(BUILDDIR)/$(PROJECT)-partB.bin

# Budgets (constitution II; research R3). The linker script also asserts the hard limits.
PART_A_MAX  = 145408
PART_B_MAX  = 55296
RAM_END_MAX = 0x20006800
size-check: $(DFU)
	@a=$$(stat -c %s $(BUILDDIR)/$(PROJECT).bin); b=$$(stat -c %s $(BUILDDIR)/$(PROJECT)-partB.bin); \
	 t=$$(( 0x$$($(TRGT)nm $(BUILDDIR)/$(PROJECT).elf | awk '$$3 == "__gv_partc_start" {print $$1}') - 0x08028000 )); \
	 h=$$(grep -oP '0x[0-9a-f]+(?=\s+__heap_base__ = )' $(BUILDDIR)/$(PROJECT).map | head -1); \
	 printf "part A %6d / %d bytes\npart B %6d / %d bytes (fonts and texts %d, modules %d)\nfixed RAM ends %s (module RAM starts %s)\n" \
	   $$a $(PART_A_MAX) $$b $(PART_B_MAX) $$t $$(( b - t )) $$h $(RAM_END_MAX); \
	 [ $$a -le $(PART_A_MAX) ] && [ $$b -le $(PART_B_MAX) ] && [ $$(( h )) -le $$(( $(RAM_END_MAX) )) ] \
	   || { echo "OVER BUDGET"; exit 1; }

# A running unit is sent `reset dfu` over USB serial first (tools/to_dfu.py); one already in DFU
# mode is flashed as it is. The leave request reads 4 bytes into a file dfu-util will not overwrite.
flash: $(DFU)
	python3 ../tools/to_dfu.py $(if $(PORT),--port $(PORT))
	dfu-util -d 0483:df11 -a 0 -D $(DFU)
	@rm -f $(BUILDDIR)/leave.tmp
	-dfu-util -d 0483:df11 -a 0 -s 0x08000000:4:leave -U $(BUILDDIR)/leave.tmp
	@rm -f $(BUILDDIR)/leave.tmp

.PHONY: size-check flash
