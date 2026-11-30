#!/bin/sh
# vm.sh — (re)crée la VM « linlux » dans virt-manager avec l'ISO qui vient d'être construite.
# Lancé automatiquement à la fin de build.sh ; peut aussi se lancer seul.
#
# Supprime toutes les VM dont le nom commence par « linlux » (et leur disque),
# puis en crée une neuve et ouvre sa fenêtre dans virt-manager.
# L'ISO n'est jamais supprimée.
set -e
cd "$(dirname "$0")"

C="qemu:///system"
NOM=linlux
ISO="$PWD/linlux-amd64.hybrid.iso"
DISQUE="$PWD/$NOM.qcow2"      # dans le pool libvirt « linlux » (= ce dossier)

command -v virsh >/dev/null 2>&1 || { echo "virsh absent : VM non créée"; exit 0; }
[ -f "$ISO" ] || { echo "ISO introuvable : $ISO"; exit 1; }

# 1. Supprimer les anciennes VM linlux*
for vm in $(virsh -c "$C" list --all --name | grep '^linlux'); do
	echo "Suppression de la VM $vm"
	virsh -c "$C" destroy "$vm" >/dev/null 2>&1 || true
	# leurs disques durs (jamais le lecteur CD, qui contient l'ISO)
	for d in $(virsh -c "$C" domblklist "$vm" --details | awk '$2 == "disk" { print $4 }'); do
		[ "$d" = "$ISO" ] && continue
		echo "  disque supprimé : $d"
		virsh -c "$C" vol-delete "$d" >/dev/null 2>&1 || rm -f "$d"
	done
	virsh -c "$C" undefine "$vm" --nvram >/dev/null 2>&1 || virsh -c "$C" undefine "$vm" >/dev/null
done
rm -f "$DISQUE"
virsh -c "$C" pool-refresh linlux >/dev/null 2>&1 || true

# 2. Résolution de départ = celle de cet écran (sinon 1920x1080)
RES="$(xrandr --current 2>/dev/null | awk '/\*/ { print $1; exit }')"
case "$RES" in *x*) ;; *) RES=1920x1080 ;; esac
RX="${RES%x*}"; RY="${RES#*x}"

# 3. Nouvelle VM : 4 Go, 4 CPU, disque de 30 Go (pour tester l'installateur),
#    carte graphique virtio (taille d'écran adaptable), tablette USB (curseur
#    sans décalage), SPICE (copier-coller avec spice-vdagent).
#    L'ISO est montée comme un vrai lecteur CD : elle reste après le 1er démarrage.
echo "Création de la VM $NOM ($RX x $RY)"
virt-install --connect "$C" \
	--name "$NOM" --osinfo debian13 \
	--memory 4096 --vcpus 4 --cpu host-passthrough \
	--disk path="$DISQUE",size=30,format=qcow2,bus=virtio \
	--disk path="$ISO",device=cdrom,bus=sata,readonly=on \
	--boot cdrom,hd \
	--network network=default,model=virtio \
	--graphics spice --video virtio \
	--xml "./devices/video/model/resolution/@x=$RX" \
	--xml "./devices/video/model/resolution/@y=$RY" \
	--channel spicevmc --input tablet,bus=usb \
	--import --noautoconsole >/dev/null

# 4. L'afficher dans virt-manager (redimensionnement auto avec la fenêtre)
gsettings set org.virt-manager.virt-manager.console resize-guest 1 2>/dev/null || true
if [ -n "$DISPLAY" ] && command -v virt-manager >/dev/null 2>&1; then
	setsid virt-manager --connect "$C" --show-domain-console "$NOM" >/dev/null 2>&1 < /dev/null &
fi
echo "VM $NOM prête."
