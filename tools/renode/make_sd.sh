#!/bin/bash
# make_sd.sh [image] : a blank 256 MB FAT32 SD card image for the simulation, if there is none yet.
cd "$(dirname "$0")"
IMG=${1:-out/sd.img}
mkdir -p "$(dirname "$IMG")"
[ -f "$IMG" ] && exit 0
truncate -s 256M "$IMG"
mkfs.vfat -F 32 -n GRIMOIRE "$IMG" > /dev/null
echo "created $IMG (256 MB, FAT32)"
