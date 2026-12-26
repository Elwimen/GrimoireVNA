#!/bin/bash
# GrimoireVNA dev tool (GPL v3 or later): boot an ELF in Renode, send 46 shell commands over USB, print the replies.
# Compare two builds by diffing their outputs (T025: the shell move must not change any reply).
# usage: shell_run.sh ELF OUTDIR — boot once in Renode, send shell commands, print replies
ELF=$1; OUT=$2; mkdir -p $OUT; rm -f $OUT/flash.bin
cd "$(dirname "$0")/../renode"
R=$(pwd)/../../third_party/renode/renode
./make_sd.sh $OUT/sd.img >/dev/null
w() { echo "usb HostSerialWrite \"$1\\r\"; emulation RunFor \"${2:-2}\"; usb HostSerialRead"; }
cmds="\$elf=@$ELF; \$flashImage=@$OUT/flash.bin; \$sdImage=@$OUT/sd.img; i @$(pwd)/scripts/h4.resc; logLevel 3; emulation RunFor \"4\"; usb HostEnumerate; emulation RunFor \"1\"; usb HostSerialDiscard"
for c in "help" "info" "version" "foo" "scan" "sweep" "sweep 1000000 30000000 21" "frequencies" \
         "pause" "data 0" "data 1" "scan 1000000 2000000 11 7" "resume" "bandwidth" "bandwidth 100" "bandwidth" \
         "power" "power 1" "edelay" "edelay 1e-9" "s21offset" "trace" "trace 0 swr" "marker" "marker 1 5" "marker" \
         "transform" "threshold" "tcxo" "config" "vbat" "vbat_offset" "smooth" "offset" "measure" "color" \
         "sd_list" "cal" "cal reset" "cal" "save 2" "recall 2" "saveconfig" "freq 7100000" "sweep" "reset x"; do
  cmds="$cmds; $(w "$c")"
done
timeout 600 $R --console --plain --disable-xwt -e "$cmds; q" 2>&1 | tr -d '\r' | grep -vE '^\[?[0-9]{2}:[0-9]{2}:[0-9]{2}\.|^\(monitor\)|^Renode|^$|^\s+at '
