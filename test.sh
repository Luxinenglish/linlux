#!/bin/sh
# Lance l'ISO dans une VM QEMU.  ./test.sh        -> BIOS
#                               ./test.sh --uefi -> UEFI
ISO="$(dirname "$0")/linlux-amd64.hybrid.iso"
EXTRA=""
if [ "$1" = "--uefi" ]; then
  EXTRA="-bios /usr/share/ovmf/OVMF.fd"
fi
# Disque de persistance : tout ce que tu fais dans la VM y est gardé.
# (supprime persistence.img pour repartir de zéro)
PERSIST="$(dirname "$0")/persistence.img"
if [ ! -f "$PERSIST" ]; then
  echo "Création du disque de persistance (8 Go)..."
  CONF="$(mktemp -d)"
  echo "/ union" > "$CONF/persistence.conf"
  /usr/sbin/mkfs.ext4 -q -F -L persistence -d "$CONF" "$PERSIST" 8G
  rm -rf "$CONF"
fi

# Socket de contrôle : permet des captures d'écran de la VM
# (echo "screendump capture.ppm" | socat - UNIX-CONNECT:/tmp/linlux-qemu.sock)
exec qemu-system-x86_64 -enable-kvm -cpu host -m 4096 -smp 2 \
  -monitor unix:/tmp/linlux-qemu.sock,server,nowait \
  -cdrom "$ISO" -boot d \
  -drive file="$PERSIST",format=raw,if=virtio \
  -virtfs local,path="$(realpath "$(dirname "$0")/linwm")",mount_tag=linwm,security_model=none,readonly=on \
  -device VGA,edid=on,xres=1920,yres=1080 -display gtk,zoom-to-fit=on \
  -audiodev pipewire,id=snd -device intel-hda -device hda-duplex,audiodev=snd \
  $EXTRA
