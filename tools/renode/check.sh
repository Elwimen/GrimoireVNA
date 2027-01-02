#!/bin/bash
# Renode regression check: runs the firmware exactly as built for the unit through a fixed script of
# inputs and compares what it shows and sets up with golden.txt. Virtual time makes every run the
# same, so any difference is a change in behaviour.
#
#   tools/renode/check.sh            compare with golden.txt, print ALL PASSED or the differences
#   tools/renode/check.sh --update   write golden.txt (only when a change is meant to alter them)
#
# Needs the firmware built (make -C firmware) and Renode built (third_party/renode/build.sh); the
# simulation is third_party/renode/nanovna-h4.
cd "$(dirname "$0")"
RENODE=${RENODE:-../../third_party/renode/renode}
# The NanoVNA-H4 simulation (models, platform, h4.resc): in the Renode submodule
SIM=$(cd ../../third_party/renode/nanovna-h4 && pwd)
GOLDEN=golden.txt
mkdir -p out

# A tap at portrait pixel x, y (ports on top) through the USB shell's touch and release
# A tap that only brings a chart's floating keys back: quick, they hide again after a second
wake() { echo "adc2 TouchPixel 160 200; emulation RunFor \"0.1\"; adc2 TouchRelease; emulation RunFor \"0.3\""; }
tap() {
  local lx=$2 ly=$((319 - $1))
  echo "usb HostSerialWrite \"touch $lx $ly\\r\"; emulation RunFor \"1\"; usb HostSerialWrite \"release $lx $ly\\r\"; emulation RunFor \"1.5\""
}

# The same on a key that opens a menu when held (CHART): let go before that
short() {
  local lx=$2 ly=$((319 - $1))
  echo "usb HostSerialWrite \"touch $lx $ly\\r\"; emulation RunFor \"0.25\"; usb HostSerialWrite \"release $lx $ly\\r\"; emulation RunFor \"1.5\""
}

# label | monitor commands; the last command of a labelled step prints the value
STEPS=(
  "|emulation RunFor \"4\""
  "boot.screen|spi1.bus.lcd ScreenHash"
  "boot.codec_fs|i2c1.codec FrameRateHz"
  "boot.mclk|i2c1.si5351 ClockHz 2"
  "jog_push.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "jog_long_back.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.8\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "jog_down.screen|gpioPortA OnGPIO 1 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 1 false; emulation RunFor \"1\"; spi1.bus.lcd ScreenHash"
  "touch_tap.screen|adc2 TouchPress 0.5 0.5; emulation RunFor \"0.3\"; adc2 TouchRelease; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "backlight_percent|dac BacklightPercent"
  "usb.enumerate|usb HostEnumerate; emulation RunFor \"1\"; usb HostStatus"
  "usb.banner|usb HostSerialReadLine"
  "usb.shell_version|usb HostSerialWrite \"version\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "usb.sd_list|usb HostSerialWrite \"sd_list\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  # sd_write (tools/unit.py put): kept when the CRC matches, into folders it makes; refused when not;
  # 130 bytes: three USB packets, a read across buffers (the hal_buffers.c fix)
  "usb.sd_write|usb HostSerialWrite \"sd_write GRIMOIRE/MODULES/T.TXT 5 0x3610a686\\r\"; emulation RunFor \"1\"; usb HostSerialWrite \"hello\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "usb.sd_write_130|usb HostSerialWrite \"sd_write GRIMOIRE/T130.TXT 130 0x226ca9e3\\r\"; emulation RunFor \"1\"; usb HostSerialWrite \"0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijkl\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "usb.sd_write_bad_crc|usb HostSerialWrite \"sd_write GRIMOIRE/MODULES/T.TXT 5 0x3610a686\\r\"; emulation RunFor \"1\"; usb HostSerialWrite \"hellX\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "usb.sd_list_after|usb HostSerialWrite \"sd_list\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  # What PORT 2 hears to a PC (gv_iq), stopped with a q: the shell answers again, and nothing crashed (2027-01-02: it did)
  "usb.gv_iq|usb HostSerialDiscard; usb HostSerialWrite \"gv_iq 7030000 24000\\r\"; emulation RunFor \"0.3\"; usb HostSerialWrite \"q\"; emulation RunFor \"0.5\"; usb HostSerialDiscard; usb HostSerialWrite \"version\\r\"; emulation RunFor \"1\"; usb HostSerialReadLine"
  # a calibration through the shell, then a 25-ohm load (true reflection -1/3)
  "|usb HostSerialWrite \"sweep 1000000 30000000 21\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard; usb HostSerialWrite \"cal reset\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|i2c1.codec Port0 \"open\"; emulation RunFor \"2\"; usb HostSerialWrite \"cal open\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|i2c1.codec Port0 \"short\"; emulation RunFor \"2\"; usb HostSerialWrite \"cal short\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|i2c1.codec Port0 \"load\"; emulation RunFor \"2\"; usb HostSerialWrite \"cal load\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|i2c1.codec Port1 \"thru\"; emulation RunFor \"2\"; usb HostSerialWrite \"cal thru\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|i2c1.codec Port1 \"none\"; emulation RunFor \"2\"; usb HostSerialWrite \"cal isoln\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  "|usb HostSerialWrite \"cal done\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard"
  # GrimoireVNA T043: that calibration as a file on the card, GRIMOIRE/CAL/SLOT0.GVC
  "|usb HostSerialWrite \"save 0\\r\"; emulation RunFor \"3\"; usb HostSerialDiscard"
  "meas.z25_calibrated|i2c1.codec Port0 \"z 25 0\"; emulation RunFor \"2\"; emulation RunFor \"2\"; usb HostSerialWrite \"data 0\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "meas.z25_uncalibrated|usb HostSerialWrite \"cal off\\r\"; emulation RunFor \"2\"; usb HostSerialDiscard; emulation RunFor \"2\"; usb HostSerialWrite \"data 0\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  # ... read back from the card: the same corrected data as before it went there
  "|usb HostSerialWrite \"recall 0\\r\"; emulation RunFor \"3\"; usb HostSerialDiscard"
  "meas.z25_recalled|emulation RunFor \"2\"; usb HostSerialWrite \"data 0\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  # a touch on the tile menu's bottom-left tile, About (the panel's own touch, not the shell's)
  "touch_up_key.screen|adc2 TouchPixel 40 462; emulation RunFor \"0.2\"; adc2 TouchRelease; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  # GrimoireVNA T046: the wizard on the screen, on HF, with the modelled parts; saved to the card, then used
  # (a long push back to the menu, a tap on the Calibrate tile, the jog's push for START)
  "|gpioPortA OnGPIO 2 true; emulation RunFor \"0.8\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; $(tap 54 376); emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\""
  "|i2c1.codec Port0 \"open\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "|i2c1.codec Port0 \"short\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "|i2c1.codec Port0 \"load\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "wizard_thru.screen|spi1.bus.lcd ScreenHash"
  "|i2c1.codec Port1 \"thru\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"5\""
  "wizard_done.screen|spi1.bus.lcd ScreenHash"
  "wizard_list.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "wizard_menu.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.8\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  # T064: Tune (the M0 readout's successor) on 14.2 MHz, 21 points, with the wizard's calibration
  "wizard_tune.screen|i2c1.codec Port1 \"none\"; i2c1.codec Port0 \"z 25 0\"; $(tap 159 80); emulation RunFor \"1.5\"; emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  "meas.wizard_z25|usb HostSerialDiscard; usb HostSerialWrite \"data 0\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  # T136: the built-in Dip Finder from part C: MENU, the Modules tile, OPEN
  "modules.list.screen|$(tap 33 455); emulation RunFor \"1\"; $(tap 54 441); emulation RunFor \"2\"; spi1.bus.lcd ScreenHash"
  "modules.dips.screen|$(tap 160 206); $(tap 260 455); emulation RunFor \"2\"; spi1.bus.lcd ScreenHash"
  "end.pixels|spi1.bus.lcd PixelsWritten"
)


# GrimoireVNA T141: the fonts installed from a card with BASE.GVF, then used with a blank card
FONT_STEPS=(
  "|emulation RunFor \"6\""
  "fonts.area_magic|sysbus ReadDoubleWord 0x08035800"
  "fonts.menu.screen|spi1.bus.lcd ScreenHash"
  # T061, T060: Tune from its tile, then the keypad from its frequency; BACK, MENU
  "fonts.tune.screen|usb HostEnumerate; emulation RunFor \"1\"; $(tap 159 80); emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  "fonts.keypad.screen|$(tap 60 50); spi1.bus.lcd ScreenHash"
  "|$(tap 80 455); emulation RunFor \"1\"; $(tap 33 455); emulation RunFor \"1\""
)
KEPT_STEPS=(
  "|emulation RunFor \"6\""
  "fonts.kept_area_magic|sysbus ReadDoubleWord 0x08035800"
  "fonts.kept_menu.screen|spi1.bus.lcd ScreenHash"
  # T058: Antenna Check from its tile, on the real firmware and its sweep
  "fonts.check.screen|usb HostEnumerate; emulation RunFor \"1\"; $(tap 54 80); emulation RunFor \"4\"; spi1.bus.lcd ScreenHash"
  # T059: BAND, the list of 20m's group, on the real firmware's formatting
  "fonts.bands.screen|$(tap 160 455); emulation RunFor \"1\"; spi1.bus.lcd ScreenHash"
  # T062: BACK twice (the groups, then Antenna Check), MENU, then the Multi-band tile: every band NO CAL
  "fonts.multi.screen|$(tap 40 455); $(tap 40 455); emulation RunFor \"2\"; $(tap 33 455); emulation RunFor \"1\"; $(tap 264 80); emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  # T063: MENU, then the Saved tile: nothing saved on the blank card yet
  "fonts.saved.screen|$(tap 33 455); emulation RunFor \"1\"; $(tap 159 145); emulation RunFor \"2\"; spi1.bus.lcd ScreenHash"
  # T144: the menu, Charts (0.1-900 MHz, not set yet), and a band-pass filter between the ports (the port model's): S21, then Traces
  "chart.s21.screen|$(tap 40 455); emulation RunFor \"1\"; i2c1.codec Between \"bpf 433e6 60e6 3\"; $(tap 53 145); emulation RunFor \"3\"; $(wake); $(short 95 455); emulation RunFor \"2\"; $(wake); $(short 95 455); emulation RunFor \"2\"; $(wake); $(short 95 455); emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  "chart.traces.screen|$(wake); $(short 95 455); emulation RunFor \"2\"; $(wake); $(short 95 455); emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  # CHART held on the panel: the menu of every chart, there before the finger lifts; a tap on S21 phase in it
  "chart.menu.screen|$(wake); adc2 TouchPixel 95 455; emulation RunFor \"0.8\"; spi1.bus.lcd ScreenHash"
  "chart.picked.screen|emulation RunFor \"3\"; adc2 TouchRelease; emulation RunFor \"0.5\"; adc2 TouchPixel 95 340; emulation RunFor \"0.1\"; adc2 TouchRelease; emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
)

# A touch on the panel itself: in USB drive mode there is no shell to tap through
ptap() { echo "adc2 TouchPixel $1 $2; emulation RunFor \"0.2\"; adc2 TouchRelease; emulation RunFor \"1.2\""; }
# A reset inside the command reading sector 100 (made at the $1-th card read, by a hook on the
# firmware's disk_read), then two more commands: they must pass, on their own data
reset_in_read() {
  echo "usb HostStorageClear; usb HostStorageResetAfter $1; usb HostStorageCompare 100 16 \"$(pwd)/out/drive_sd.img\"; usb HostStorageReady; usb HostStorageCompare 0 40 \"$(pwd)/out/drive_sd.img\"; emulation RunFor \"1.5\"; usb HostStorageStatus"
}
# GrimoireVNA T098, T099: USB drive mode, the model's host as the PC (contracts/usb-drive.md)
DRIVE_STEPS=(
  "|emulation RunFor \"4\"; $(ptap 266 376)"
  "drive.waiting.screen|spi1.bus.lcd ScreenHash"
  "drive.enumerate|usb HostEnumerate; emulation RunFor \"1\"; usb HostStatus"
  "drive.identity|usb HostStorageInquiry; usb HostStorageCapacity; emulation RunFor \"0.5\"; usb HostStorageStatus"
  # a reset between packets: the endpoints start again at DATA0; then resets while the card is read
  "drive.reset_between|usb HostStorageClear; usb HostStorageReadCut 100 16 1; usb HostStorageReady; usb HostStorageCompare 0 40 \"$(pwd)/out/drive_sd.img\"; emulation RunFor \"1.5\"; usb HostStorageStatus"
  "|cpu AddHook \`sysbus GetSymbolAddress \"disk_read\"\` \"self.GetMachine()['sysbus.usb'].HostStorageResetHere()\""
  "drive.reset_in_read_1|$(reset_in_read 1)"
  "drive.reset_in_read_5|$(reset_in_read 5)"
  # the PC copies a newer Dip Finder to the card: what that changes is written, read back and compared
  "drive.changes|usb HostStorageClear; usb HostStorageWriteChanges \"$(pwd)/out/drive_sd.img\" \"$(pwd)/out/drive_new.img\""
  "drive.copied|emulation RunFor \"3\"; usb HostStorageStatus"
  "drive.unplugged.screen|usb HostConnected false; emulation RunFor \"0.5\"; spi1.bus.lcd ScreenHash"
  "drive.replugged|usb HostConnected true; emulation RunFor \"0.5\"; usb HostStorageClear; usb HostEnumerate; emulation RunFor \"1\"; usb HostStorageReady; emulation RunFor \"0.3\"; usb HostStorageStatus"
  "drive.ejected.screen|usb HostStorageEject; emulation RunFor \"0.8\"; spi1.bus.lcd ScreenHash"
  # DONE: the serial port and its shell again, and the copied module on the list, opened (its CRC checks)
  "drive.shell|$(ptap 160 455); usb HostEnumerate; emulation RunFor \"1\"; usb HostSerialDiscard; usb HostSerialWrite \"version\\r\"; emulation RunFor \"1\"; usb HostSerialReadLine"
  "drive.modules.screen|$(ptap 54 441); emulation RunFor \"1\"; spi1.bus.lcd ScreenHash"
  "drive.module_opened.screen|$(ptap 160 206); $(ptap 260 455); emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
)

# T145, T146: the full range calibrated on the screen (1,001 points, five sweeps a part), then the
# tools' shared range, which is all of it: a filter 400 kHz wide at 14.1 MHz found in it, and Loss/Gain
jog_push() { echo "gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"$1\""; }
jog_next() { echo "gpioPortA OnGPIO 3 true; emulation RunFor \"0.08\"; gpioPortA OnGPIO 3 false; emulation RunFor \"0.5\""; }
FULL_STEPS=(
  "|emulation RunFor \"4\"; $(jog_push 1.5); $(jog_next); $(jog_next); $(jog_next); $(jog_push 1.5)"
  "full.start.screen|spi1.bus.lcd ScreenHash"
  # a help page from the card (storage/helpfile.h), and back
  "full.help.screen|$(ptap 60 12); emulation RunFor \"1\"; spi1.bus.lcd ScreenHash"
  "|$(ptap 160 455)"
  "|i2c1.codec Port0 \"open\"; $(jog_push 16)"
  "|i2c1.codec Port0 \"short\"; $(jog_push 16)"
  "|i2c1.codec Port0 \"load\"; $(jog_push 16)"
  "|i2c1.codec Coax \"both\"; $(jog_push 24)"
  "full.done.screen|spi1.bus.lcd ScreenHash"
  "full.list.screen|$(jog_push 2); spi1.bus.lcd ScreenHash"
  "|i2c1.codec Coax \"off\"; i2c1.codec Between \"bpf 14.1e6 0.4e6 3\"; $(ptap 50 455); $(ptap 53 310); $(ptap 250 455); emulation RunFor \"12\""
  "full.filter.screen|spi1.bus.lcd ScreenHash"
  "full.lossgain.screen|i2c1.codec Between \"atten 10\"; $(ptap 50 455); $(ptap 264 245); $(ptap 250 455); emulation RunFor \"5\"; spi1.bus.lcd ScreenHash"
)

result=out/check_result.txt
: > $result
n_checks=0

# One Renode session: flash and card images, a log name, then the steps. Appends "label value"
# to $result for each labelled step.
session() {
  local flash=$1 sd=$2 log=$3; shift 3
  local script="\$flashImage=@$(pwd)/$flash; \$sdImage=@$(pwd)/$sd; i @$SIM/scripts/h4.resc; logLevel 3"
  local labels=() s label cmds values i
  for s in "$@"; do
    label=${s%%|*}; cmds=${s#*|}
    script="$script; $cmds"
    [ -n "$label" ] && labels+=("$label")
    # a picture of every screen step, for people: tools/renode/out/<label>.png
    case "$label" in *.screen) script="$script; spi1.bus.lcd SaveScreenshot @$(pwd)/out/${label%.screen}.png";; esac
  done
  script="$script; spi1.bus.lcd SaveScreenshot @$(pwd)/out/${log}_end.png; q"
  timeout ${TMO:-600} "$RENODE" --console --plain --disable-xwt -e "$script" > out/$log.log 2>&1
  # command results are the lines that are not log lines, the echoed command or script, or Renode's
  # own messages (at times Renode echoes the whole script, a line starting with $flashImage=)
  mapfile -t values < <(tr -d '\r' < out/$log.log | grep -vE '^\[?[0-9]{2}:[0-9]{2}:[0-9]{2}\.|^\(monitor\)|^Renode|^$|^\s+at |^\$flashImage=' )
  if [ ${#values[@]} -lt ${#labels[@]} ]; then
    echo "FAILED: expected ${#labels[@]} values, got ${#values[@]} (see tools/renode/out/$log.log)"
    printf '  %s\n' "${values[@]}"
    exit 1
  fi
  for i in "${!labels[@]}"; do echo "${labels[$i]} ${values[$i]}" >> $result; done
  n_checks=$((n_checks + ${#labels[@]}))
}

# Every session starts like a freshly flashed unit with a new card: erased storage, blank FAT32.
rm -f out/check_flash.bin out/check_sd.img out/fonts_flash.bin out/fonts_sd.img out/fonts_blank_sd.img
$SIM/make_sd.sh out/check_sd.img > /dev/null
session out/check_flash.bin out/check_sd.img check "${STEPS[@]}"

# The font sessions: a card with the font file tools/fontgen packs (needs tools/requirements.txt
# and mtools), then the same flash with a blank card
python3 ../fontgen/fontgen.py --pack out/BASE.GVF > out/fontgen.log 2>&1 || { echo "FAILED: tools/fontgen (see tools/renode/out/fontgen.log)"; exit 1; }
$SIM/make_sd.sh out/fonts_sd.img > /dev/null
mmd -i out/fonts_sd.img ::/GRIMOIRE ::/GRIMOIRE/FONTS && mcopy -i out/fonts_sd.img out/BASE.GVF ::/GRIMOIRE/FONTS/BASE.GVF \
  || { echo "FAILED: could not put BASE.GVF on the card image (mtools)"; exit 1; }
session out/fonts_flash.bin out/fonts_sd.img fonts "${FONT_STEPS[@]}"
$SIM/make_sd.sh out/fonts_blank_sd.img > /dev/null
session out/fonts_flash.bin out/fonts_blank_sd.img fonts_kept "${KEPT_STEPS[@]}"

# The USB drive session: a blank card, and the same card after a PC copied a module to it (Dip Finder
# with version 9, so that the card's copy is the one that runs)
rm -f out/drive_flash.bin out/drive_sd.img out/drive_new.img
$SIM/make_sd.sh out/drive_sd.img > /dev/null
make -s -C ../../modules > out/modules.log 2>&1 \
  && python3 -c "import sys; d = bytearray(open(sys.argv[1], 'rb').read()); d[92:94] = b'\\x09\\x00'; open(sys.argv[2], 'wb').write(d)" ../../modules/build/DIPS.GVM out/drive_v9.img \
  && python3 ../../modules/gvm_pack.py out/drive_v9.img out/DIPS9.GVM >> out/modules.log \
  && cp --sparse=always out/drive_sd.img out/drive_new.img \
  && mmd -i out/drive_new.img ::/GRIMOIRE ::/GRIMOIRE/MODULES && mcopy -i out/drive_new.img out/DIPS9.GVM ::/GRIMOIRE/MODULES/DIPS9.GVM \
  || { echo "FAILED: could not make the card with a copied module (modules/, mtools)"; exit 1; }
session out/drive_flash.bin out/drive_sd.img drive "${DRIVE_STEPS[@]}"

# The clock runs over every 11.9 hours: jumped to just before that, four times over, the sweep goes on. The
# firmware before 2026-12-24 stood still from the first of them on (measure/sweep.c, the I2S interrupt)
clock_to() { printf 'sysbus WriteDoubleWord 0x40000024 0x%X; sysbus WriteDoubleWord 0x40000034 0x%X' $(($1)) $(($1 + 16)); }
# In the menu nothing is measured and PORT 1 is silent (CLK1, and the LO, CLK0), the codec's clock goes on; in
# Tune they run; back in the menu they are off again. Tune then is where the sweep must go on
WRAP_STEPS=("|emulation RunFor \"4\"" "menu.port1|i2c1.si5351 ClockHz 1" "menu.lo|i2c1.si5351 ClockHz 0" "menu.mclk|i2c1.si5351 ClockHz 2"
  "tune.port1|$(ptap 159 80); emulation RunFor \"2\"; i2c1.si5351 ClockHz 1" "back.port1|$(ptap 40 455); emulation RunFor \"1\"; i2c1.si5351 ClockHz 1"
  "|$(ptap 159 80); emulation RunFor \"2\"")
for at in 0xFFFFB000 0xFFFFA123 0xFFFF9777 0xFFFF8456; do
  # forwards only, in steps of less than half its range: set back, it is the past to a reading under way.
  # The kernel's next alarm (CCR1) goes along: jumped over, it would not come for 11.9 hours, and a
  # thread asleep would stay so. The clock of a real unit does not jump
  WRAP_STEPS+=("|$(clock_to 0x60000000); emulation RunFor \"0.05\"; $(clock_to 0xC0000000); emulation RunFor \"0.05\"")
  WRAP_STEPS+=("|$(clock_to $at); emulation RunFor \"0.55\"")
  WRAP_STEPS+=("wrap.$at.point|sysbus ReadWord \`sysbus GetSymbolAddress \"p_sweep\"\`")
  WRAP_STEPS+=("wrap.$at.point_later|emulation RunFor \"0.037\"; sysbus ReadWord \`sysbus GetSymbolAddress \"p_sweep\"\`")
done
rm -f out/wrap_flash.bin out/wrap_sd.img
$SIM/make_sd.sh out/wrap_sd.img > /dev/null
session out/wrap_flash.bin out/wrap_sd.img wrap "${WRAP_STEPS[@]}"
# Which point it is at shifts with every change of how long drawing takes: kept is only that it moved
awk '/^wrap\..*\.point /{ at = $2; next }
     /^wrap\..*\.point_later /{ sub(/\.point_later$/, "", $1); print $1, at != $2 ? "sweeps on" : "STANDS STILL"; next } 1' "$result" > "$result.tmp" && mv -f "$result.tmp" "$result"

# The full range: a blank card, calibrated in the session
rm -f out/full_flash.bin out/full_sd.img
$SIM/make_sd.sh out/full_sd.img > /dev/null
mmd -i out/full_sd.img ::/GRIMOIRE ::/GRIMOIRE/HELP && mcopy -i out/full_sd.img ../../card/GRIMOIRE/HELP/EN.TXT ::/GRIMOIRE/HELP/EN.TXT \
  || { echo "FAILED: could not put the help file on the card image (mtools)"; exit 1; }
session out/full_flash.bin out/full_sd.img full "${FULL_STEPS[@]}"

# The fonts drawn with a blank card are the ones installed: the same menu, pixel for pixel
menu=$(grep '^fonts.menu.screen ' $result | cut -d' ' -f2); kept=$(grep '^fonts.kept_menu.screen ' $result | cut -d' ' -f2)
if [ -z "$menu" ] || [ "$menu" != "$kept" ]; then
  echo "FAILED: the menu with a blank card ($kept) is not the one drawn after the install ($menu)"; exit 1
fi

if [ "$1" = "--update" ]; then
  cp $result $GOLDEN
  echo "golden.txt updated:"; cat $GOLDEN
  exit 0
fi

if diff -u $GOLDEN $result > out/check.diff; then
  echo "ALL PASSED ($n_checks checks)"
else
  echo "FAILED:"; cat out/check.diff
  exit 1
fi
