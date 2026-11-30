#!/bin/sh
# Lance l'ISO dans une VM QEMU.
#   ./test.sh                  -> BIOS, un écran
#   ./test.sh --uefi           -> UEFI
#   ./test.sh --2ecrans        -> deux écrans (menu « Affichage » de la fenêtre QEMU
#                                 pour voir le 2e : Virtio-1 / Virtio-2)
# Les options se combinent : ./test.sh --uefi --2ecrans
#
# L'écran de la VM s'adapte tout seul à la taille de la fenêtre :
# redimensionne-la (ou mets-la en plein écran), Linlux suit.
ISO="$(dirname "$0")/linlux-amd64.hybrid.iso"
EXTRA=""
ECRANS=1
for opt in "$@"; do
  case "$opt" in
    --uefi)    EXTRA="$EXTRA -bios /usr/share/ovmf/OVMF.fd" ;;
    --2ecrans) ECRANS=2 ;;
    *) echo "Option inconnue : $opt (--uefi, --2ecrans)"; exit 1 ;;
  esac
done

# Disque de persistance : tout ce que tu fais dans la VM y est gardé.
# (supprime persistence.img pour repartir de zéro)
PERSIST="$(dirname "$0")/persistence.img"
if [ ! -f "$PERSIST" ]; then
  echo "Création du disque de persistance (30 Go)..."
  CONF="$(mktemp -d)"
  echo "/ union" > "$CONF/persistence.conf"
  /usr/sbin/mkfs.ext4 -q -F -L persistence -d "$CONF" "$PERSIST" 30G
  rm -rf "$CONF"
fi

# Socket de contrôle : permet des captures d'écran de la VM
# (echo "screendump capture.ppm" | socat - UNIX-CONNECT:/tmp/linlux-qemu.sock)
#
# Affichage :
#  - virtio-vga : la VM reçoit la taille de la fenêtre comme résolution
#    préférée, linwm la détecte et linlux-ecrans l'applique ;
#  - zoom-to-fit=off : pas d'image étirée (c'est ce qui rendait le curseur
#    et les textes flous / de travers) ;
#  - usb-tablet : souris « absolue », le curseur suit exactement celui du PC,
#    sans clic pour capturer la souris.
exec qemu-system-x86_64 -enable-kvm -cpu host -m 4096 -smp 2 \
  -monitor unix:/tmp/linlux-qemu.sock,server,nowait \
  -cdrom "$ISO" -boot d \
  -drive file="$PERSIST",format=raw,if=virtio \
  -virtfs local,path="$(realpath "$(dirname "$0")/linwm")",mount_tag=linwm,security_model=none,readonly=on \
  -device virtio-vga,max_outputs=$ECRANS,xres=1920,yres=1080 \
  -display gtk,zoom-to-fit=off,show-cursor=off \
  -device qemu-xhci -device usb-tablet \
  -audiodev pipewire,id=snd -device intel-hda -device hda-duplex,audiodev=snd \
  $EXTRA
