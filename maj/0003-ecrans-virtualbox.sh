#!/bin/sh
# Taille d'écran automatique sous VirtualBox : applique la règle udev de
# /dev/vboxuser (linlux-ecrans-vbox est compilé avec linwm).
command -v udevadm >/dev/null || exit 0
udevadm control --reload
[ -e /dev/vboxuser ] && udevadm trigger --name-match=vboxuser
exit 0
