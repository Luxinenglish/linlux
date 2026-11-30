#!/bin/sh
# Construit l'ISO de Linlux
set -e
cd "$(dirname "$0")"
sudo lb clean
# Pour linlux-maj : commit de l'ISO et fichiers posés par Linlux
# (les fichiers retirés du dépôt plus tard seront supprimés des postes)
D=config/includes.chroot/usr/share/linlux
rm -f "$D/commit" "$D/fichiers"
( cd config/includes.chroot && find . ! -type d ! -path './usr/src/*' | sed 's|^\.||' | sort ) > "$D/fichiers.tmp"
mv "$D/fichiers.tmp" "$D/fichiers"
git rev-parse HEAD > "$D/commit" 2>/dev/null || rm -f "$D/commit"
# Sources de linwm -> compilées dans l'ISO par un hook
make -C linwm clean
rm -rf config/includes.chroot/usr/src/linwm
mkdir -p config/includes.chroot/usr/src
cp -r linwm config/includes.chroot/usr/src/linwm
sudo lb config
sudo lb build
ls -lh linlux-amd64.hybrid.iso

# Remplace la VM linlux de virt-manager par ce nouveau build (pas sur GitHub)
[ -n "${CI:-}" ] || ./vm.sh
