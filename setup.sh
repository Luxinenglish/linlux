#!/bin/sh
# Installe les outils de build (à lancer une seule fois)
set -e
LB_VER="20250505+deb13u1"
LB_DEB="live-build_${LB_VER}_all.deb"

sudo apt-get update
sudo apt-get install -y debootstrap debian-archive-keyring cpio wget \
  xorriso squashfs-tools mtools dosfstools qemu-system-x86 ovmf

# Le live-build d'Ubuntu est trop vieux : on prend celui de Debian 13
mkdir -p .cache
wget -nc -O ".cache/$LB_DEB" "http://deb.debian.org/debian/pool/main/l/live-build/$LB_DEB"
sudo apt-get install -y "./.cache/$LB_DEB"
lb --version
