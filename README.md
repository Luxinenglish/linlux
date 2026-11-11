# Linlux

Une distro basée sur **Debian 13 (trixie)** avec le bureau **XFCE**, en français,
construite avec [live-build](https://live-team.pages.debian.net/live-manual/).

## Démarrage rapide

```sh
./setup.sh        # une seule fois : installe les outils
./build.sh        # construit linlux-amd64.hybrid.iso (20-40 min la 1re fois)
./test.sh         # teste l'ISO dans une VM  (./test.sh --uefi pour l'UEFI)
```

Mettre l'ISO sur une clé USB : `sudo dd if=linlux-amd64.hybrid.iso of=/dev/sdX bs=4M status=progress`
(⚠️ vérifie bien `/dev/sdX` avec `lsblk`).

## Où personnaliser quoi

| Je veux changer…                 | Fichier                                              |
|----------------------------------|------------------------------------------------------|
| Base, langue, clavier, nom ISO   | `auto/config`                                        |
| Les logiciels installés          | `config/package-lists/*.list.chroot`                 |
| Nom/version de la distro         | `config/hooks/normal/9000-linlux-branding.hook.chroot` |
| Fond d'écran                     | `config/includes.chroot/usr/share/backgrounds/linlux/` |
| Fichiers à ajouter au système    | `config/includes.chroot/` (copié tel quel à la racine) |
| Config par défaut des utilisateurs | `config/includes.chroot/etc/skel/`                 |

Session live : utilisateur `linlux`, mot de passe `live`.

## linwm : le gestionnaire de fenêtres maison

Code dans `linwm/` (C + Xlib, ~900 lignes commentées). Configuration dans `linwm/config.h`.

```sh
cd linwm
make              # compile
make test         # teste dans une fenêtre Xephyr (touche Alt au lieu de Super)
```
Pour `make test` : `sudo apt install xserver-xephyr xterm suckless-tools`
`
| Raccourci             | Action                                           |
|-----------------------|--------------------------------------------------|
| Super + Entrée  ou  Ctrl + Alt + T | Terminal (coupe la fenêtre active en deux) |
| Super + D             | Lanceur d'applis (dmenu)                         |
| Super + Q             | Fermer la fenêtre                                |
| Super + J / K         | Fenêtre suivante / précédente                    |
| Super + Maj + J / K   | Déplacer la fenêtre dans la pile                 |
| Super + H / L         | Rétrécir / agrandir la fenêtre active (ou la zone principale) |
| Super + Maj + Entrée  | Mettre la fenêtre en principale                  |
| Super + T             | Changer de disposition : arbre [+] → spirale [@] → principale + pile []= → monocle [M] |
| Super + R             | Tourner la découpe de la fenêtre active (côte à côte ↔ haut/bas) |
| Super + M             | Mode monocle (une fenêtre à la fois)             |
| Super + Espace        | Fenêtre flottante / en mosaïque                  |
| Super + F             | Plein écran                                      |
| Super + 1…9           | Aller au bureau 1…9 (touches & é " … en AZERTY)  |
| Super + Maj + 1…9     | Envoyer la fenêtre au bureau 1…9                 |
| Glisser l'espace entre deux fenêtres | Redimensionner (le curseur devient ↔ ou ↕) |
| Super + clic droit glissé | Redimensionner la fenêtre (bords les plus proches de la souris) |
| Super + clic gauche glissé | Déplacer : lâcher sur une autre fenêtre pour échanger leurs places |
| Super + Maj + glisser | Détacher la fenêtre (flottante), puis déplacer / redimensionner |
| Super + Maj + E       | Quitter                                          |
`
Dans l'ISO, choisis la session **« Linlux (linwm) »** sur l'écran de connexion.
Démarrage perso : `cp /etc/xdg/linwm/autostart ~/.config/linwm/autostart`.

## Persistance

La session live garde tes fichiers et tes réglages d'un démarrage à l'autre
si elle trouve une partition nommée **`persistence`** contenant un fichier
`persistence.conf` avec la ligne `/ union`. Sans cette partition, Linlux démarre normalement.

- **Dans la VM** : `./test.sh` crée tout seul `persistence.img` (8 Go).
  Supprime ce fichier pour repartir de zéro.
- **Sur une clé USB** (après le `dd` de l'ISO), dans l'espace libre de la clé :
  ```sh
  sudo fdisk /dev/sdX            # n (nouvelle partition), Entrée x3, w
  sudo mkfs.ext4 -L persistence /dev/sdX3
  sudo mount /dev/sdX3 /mnt && echo "/ union" | sudo tee /mnt/persistence.conf && sudo umount /mnt
  ```
  (⚠️ vérifie `/dev/sdX` et le numéro de partition avec `lsblk`)
