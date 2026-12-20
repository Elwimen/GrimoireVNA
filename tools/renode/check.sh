#!/bin/bash
# Renode regression check: runs the firmware exactly as built for the unit through a fixed script of
# inputs and compares what it shows and sets up with golden.txt. Virtual time makes every run the
# same, so any difference is a change in behaviour.
#
#   tools/renode/check.sh            compare with golden.txt, print ALL PASSED or the differences
#   tools/renode/check.sh --update   write golden.txt (only when a change is meant to alter them)
#
# Needs the firmware built (make -C firmware) and Renode built (third_party/renode/build.sh).
cd "$(dirname "$0")"
RENODE=${RENODE:-../../third_party/renode/renode}
GOLDEN=golden.txt
mkdir -p out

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
  "touch_up_key.screen|adc2 TouchPixel 40 462; emulation RunFor \"0.2\"; adc2 TouchRelease; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  # GrimoireVNA T046: the wizard on the screen, on HF, with the modelled parts; saved to the card, then used
  "|gpioPortA OnGPIO 3 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 3 false; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\""
  "|i2c1.codec Port0 \"open\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "|i2c1.codec Port0 \"short\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "|i2c1.codec Port0 \"load\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"4\""
  "wizard_thru.screen|spi1.bus.lcd ScreenHash"
  "|i2c1.codec Port1 \"thru\"; emulation RunFor \"1\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"5\""
  "wizard_done.screen|spi1.bus.lcd ScreenHash"
  "wizard_list.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "wizard_menu.screen|gpioPortA OnGPIO 2 true; emulation RunFor \"0.8\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; spi1.bus.lcd ScreenHash"
  "wizard_readout.screen|i2c1.codec Port1 \"none\"; i2c1.codec Port0 \"z 25 0\"; gpioPortA OnGPIO 2 true; emulation RunFor \"0.1\"; gpioPortA OnGPIO 2 false; emulation RunFor \"1.5\"; emulation RunFor \"3\"; spi1.bus.lcd ScreenHash"
  "meas.wizard_z25|usb HostSerialDiscard; usb HostSerialWrite \"data 0\\r\"; emulation RunFor \"2\"; usb HostSerialReadLine"
  "end.pixels|spi1.bus.lcd PixelsWritten"
)

# Every check starts like a freshly flashed unit with a new card: erased storage, blank FAT32.
rm -f out/check_flash.bin out/check_sd.img
./make_sd.sh out/check_sd.img > /dev/null
script="\$flashImage=@$(pwd)/out/check_flash.bin; \$sdImage=@$(pwd)/out/check_sd.img; i @$(pwd)/scripts/h4.resc; logLevel 3"
labels=()
for s in "${STEPS[@]}"; do
  label=${s%%|*}; cmds=${s#*|}
  script="$script; $cmds"
  [ -n "$label" ] && labels+=("$label")
  # a picture of every screen step, for people: tools/renode/out/<label>.png
  case "$label" in *.screen) script="$script; spi1.bus.lcd SaveScreenshot @$(pwd)/out/${label%.screen}.png";; esac
done
script="$script; spi1.bus.lcd SaveScreenshot @$(pwd)/out/check_end.png; q"

timeout ${TMO:-600} "$RENODE" --console --plain --disable-xwt -e "$script" > out/check.log 2>&1
# command results are the lines that are not log lines, the echoed command, or Renode's own messages
mapfile -t values < <(tr -d '\r' < out/check.log | grep -vE '^[0-9]{2}:[0-9]{2}:[0-9]{2}\.|^\(monitor\)|^Renode|^$|^\s+at ' )

if [ ${#values[@]} -lt ${#labels[@]} ]; then
  echo "FAILED: expected ${#labels[@]} values, got ${#values[@]} (see tools/renode/out/check.log)"
  printf '  %s\n' "${values[@]}"
  exit 1
fi

result=out/check_result.txt
: > $result
for i in "${!labels[@]}"; do echo "${labels[$i]} ${values[$i]}" >> $result; done

if [ "$1" = "--update" ]; then
  cp $result $GOLDEN
  echo "golden.txt updated:"; cat $GOLDEN
  exit 0
fi

if diff -u $GOLDEN $result > out/check.diff; then
  echo "ALL PASSED (${#labels[@]} checks)"
else
  echo "FAILED:"; cat out/check.diff
  exit 1
fi
