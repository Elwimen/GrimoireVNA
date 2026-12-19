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
