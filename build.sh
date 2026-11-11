#!/bin/sh
# Construit l'ISO de Linlux
set -e
cd "$(dirname "$0")"
sudo lb clean
# Sources de linwm -> compilées dans l'ISO par un hook
make -C linwm clean
rm -rf config/includes.chroot/usr/src/linwm
mkdir -p config/includes.chroot/usr/src
cp -r linwm config/includes.chroot/usr/src/linwm
sudo lb config
sudo lb build
ls -lh linlux-amd64.hybrid.iso
