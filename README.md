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
| Ce qui est dans l'ISO (minimum)  | `config/package-lists/*.list.chroot`                 |
| Les logiciels installés sur le poste | `config/includes.chroot/usr/share/linlux/logiciels/*.list` + `usr/local/sbin/linlux-logiciels` |
| Nom/version de la distro         | `config/hooks/normal/9000-linlux-branding.hook.chroot` |
| Fond d'écran                     | `config/includes.chroot/usr/share/backgrounds/linlux/` |
| Fichiers à ajouter au système    | `config/includes.chroot/` (copié tel quel à la racine) |
| Config par défaut des utilisateurs | `config/includes.chroot/etc/skel/`                 |

Session live : utilisateur `linlux`, mot de passe `live`.

## Mises à jour (via GitHub)

Les postes installés suivent la dernière **version STABLE** de
[github.com/Luxinenglish/linlux](https://github.com/Luxinenglish/linlux) :

```sh
linlux-maj --update        # y a-t-il une mise à jour ? (Linlux + apt-get update)
linlux-maj --upgrade       # l'installer (demande confirmation)
linlux-maj --upgrade -y    # sans confirmation
```

Une mise à jour copie `config/includes.chroot/` à la racine (et supprime les
fichiers retirés du dépôt), installe les paquets ajoutés aux listes de
`logiciels/`, met à jour Debian (`apt-get update` + `full-upgrade` ;
`--sans-debian` pour l'éviter), recompile linwm, puis lance une seule fois les
nouveaux scripts de `maj/` (voir `maj/LISEZMOI`). Si Linlux est déjà à jour,
`--upgrade` met quand même à jour les paquets Debian. Journal : `/var/log/linlux-maj.log`.

**Publier une version STABLE** : pousser sur `master` un commit dont le message
commence par `STABLE` :

```sh
git commit -m "STABLE : nouvelle barre de linwm" && git push
```

GitHub Actions (`.github/workflows/iso-stable.yml`) construit alors l'ISO et la
publie dans une *release* `stable-AAAAMMJJ-HHMM` (ISO + somme SHA-256) ; c'est
cette version que `linlux-maj` installe. Les autres commits ne sont pas distribués.
Build à la main : onglet *Actions* → *ISO stable* → *Run workflow*.
Pour tester `master` directement sur un poste : `LINLUX_BRANCHE=master linlux-maj --upgrade`.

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
| Super, Super (double appui) | Rechercher une appli, comme Spotlight (Échap pour fermer) |
| Super + D             | Lanceur d'applis (dmenu)                         |
| Super + I             | Paramètres (clic en haut à droite de la barre : menu rapide) |
| Super + Q             | Fermer la fenêtre                                |
| Super + J / K         | Fenêtre suivante / précédente                    |
| Super + Maj + J / K   | Déplacer la fenêtre dans la pile                 |
| Super + H / L         | Rétrécir / agrandir la fenêtre active (ou la zone principale) |
| Super + Maj + Entrée  | Mettre la fenêtre en principale                  |
| Super + T             | Changer de disposition : arbre [+] → spirale [@] → principale + pile []= → monocle [M] |
| Super + R             | Tourner la découpe de la fenêtre active (côte à côte ↔ haut/bas) |
| Super + M             | Mode monocle (une fenêtre à la fois)             |
| Super + Espace        | Fenêtre flottante / en mosaïque                  |
| Super + ← → ↑ ↓       | Remettre une fenêtre flottante dans la mosaïque, de ce côté ; sinon l'échanger avec sa voisine dans cette direction |
| Super + F             | Plein écran                                      |
| Super + S             | Épingler : visible sur tous les bureaux, au-dessus |
| Super + 1…9           | Aller au bureau 1…9 (touches & é " … en AZERTY)  |
| Super + Maj + 1…9     | Envoyer la fenêtre au bureau 1…9                 |
| Glisser l'espace entre deux fenêtres | Redimensionner (le curseur devient ↔ ou ↕) |
| Super + clic droit glissé | Redimensionner la fenêtre (bords les plus proches de la souris) |
| Super + clic gauche glissé | Déplacer : lâcher sur une autre fenêtre pour échanger leurs places |
| Super + Maj + glisser | Détacher la fenêtre (flottante), puis déplacer / redimensionner |
| Super + O             | Passer à l'écran suivant                         |
| Super + Maj + O       | Envoyer la fenêtre sur l'écran suivant           |
| Super + Maj + E       | Quitter                                          |
`
Dans l'ISO, choisis la session **« Linlux (linwm) »** sur l'écran de connexion.
Démarrage perso : `cp /etc/xdg/linwm/autostart ~/.config/linwm/autostart`.

## Écrans

- **Plusieurs écrans** : chacun affiche un bureau et a sa propre barre. Ils sont
  allumés tout seuls côte à côte (`linlux-ecrans`), même quand on en branche un
  en cours de session. Disposition sur mesure : `arandr`.
  Glisser une fenêtre (Super + clic) sur l'autre écran l'y envoie.
- **Taille automatique** : dans la VM, l'écran suit la taille de la fenêtre QEMU.
  Sur un écran 4K, textes, barre et curseur sont agrandis.
- Tester deux écrans dans la VM : `./test.sh --2ecrans` (menu *Affichage* de QEMU).

## ISO légère : les logiciels s'installent sur le poste

L'ISO ne contient que le minimum : linwm, un terminal, le Wi-Fi et l'installateur.
**Tout le reste est téléchargé pendant l'installation**, par une étape ajoutée à la fin de
Calamares (`linlux-logiciels`, 10 à 40 min selon la connexion). Il faut donc être connecté à Internet :
en Wi-Fi, ouvre **« Wi-Fi et réseau »** (Super, Super) ou tape `nmtui` dans un terminal.

Sans réseau pendant l'installation, ce n'est pas grave : le service `linlux-logiciels` termine
le travail au premier démarrage du poste, dès qu'il y a Internet. Journal : `/var/log/linlux-logiciels.log`.
Pour relancer à la main : `sudo linlux-logiciels`.

Ce qui est installé :

- **Bureau** : XFCE complet, Firefox, toutes les polices et tous les firmwares.
- **Terminal** : zsh (auto-complétion), micro, vim, git, htop…
- **Cyber** : Metasploit (`msfconsole`, base avec `msfdb init`), Burp Suite Community, Ghidra, nmap,
  Wireshark, sqlmap, ffuf, gobuster, nikto, hashcat, john, hydra, impacket, NetExec, evil-winrm,
  aircrack-ng, CyberChef, SecLists (`/usr/share/seclists`)…
- **Bluetooth / dump** : bluez, bettercap, btlejack, Sniffle, flashrom, openocd, esptool, sleuthkit,
  ddrescue, Volatility 3, adb, scrcpy, jadx, frida…
- **Dev** : gcc, clang, cmake, Python, Node.js, Go, gdb + pwndbg, radare2, pwntools, podman,
  neovim, tmux, ripgrep, jq, gh…
- **Autres** : Claude Code (`claude`), headcoach (`hc`, tableau de bord des sessions Claude Code : `hc hooks install && hc service install` une fois par utilisateur), Discord, Spotify (+ Spicetify).

L'utilisateur est ajouté aux groupes `wireshark` et `dialout` (capture réseau et ports série sans sudo).

**Installateur** : `installer-linlux` (Super + D), aux couleurs de Linlux.

## Vidéo en incrustation (Picture-in-Picture)

Dans Firefox, le bouton d'incrustation apparaît sur toutes les vidéos (ou **Ctrl+Maj+]**). La petite fenêtre vidéo :

- s'ouvre en bas à droite de l'écran et reste au-dessus des autres fenêtres ;
- reste visible quand on change de bureau ;
- se déplace en l'attrapant n'importe où avec la souris (ou avec **Super + glisser**), y compris vers un autre écran. **Super + clic droit** permet de la redimensionner.

**Super + S** épingle n'importe quelle fenêtre de la même façon.

## Terminal

Le shell est **zsh**, avec beaucoup d'auto-complétion (config : `/etc/skel/.zshrc`, copiée dans `~/.zshrc`) :

- **Tab** : menu de complétion navigable (flèches, Maj+Tab). Il ignore les majuscules, corrige les fautes (`gti` → `git`) et complète les chemins abrégés (`d/l<Tab>` → `Documents/linlux`).
- **Suggestion grise** tirée de l'historique pendant la frappe : **→** ou **Fin** pour l'accepter, **Ctrl+→** pour un seul mot.
- **↑ / ↓** : historique des commandes qui commencent pareil.
- **fzf** : **Ctrl+R** pour l'historique, **Ctrl+T** pour un fichier, **Alt+C** pour un dossier, `**<Tab>` pour une recherche floue.
- Couleurs pendant la frappe : une commande connue s'affiche en vert, une inconnue en rouge.

Tes alias personnels vont dans `~/.zsh_aliases`.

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
