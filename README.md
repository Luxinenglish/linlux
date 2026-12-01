<div align="center">

# 🐧 Linlux

### La distribution Linux française, taillée pour le dev et la cybersécurité.

*Basée sur Debian 13, avec un gestionnaire de fenêtres en mosaïque maison,*
*une centaine d'outils prêts à l'emploi et des mises à jour en un commit.*

![Debian](https://img.shields.io/badge/Debian-13_trixie-A81D33?style=for-the-badge&logo=debian&logoColor=white)
![linwm](https://img.shields.io/badge/WM-linwm_(maison)-2b6ea0?style=for-the-badge)
![Langue](https://img.shields.io/badge/🇫🇷-français-121830?style=for-the-badge)
![Build](https://img.shields.io/badge/ISO-GitHub_Actions-2088FF?style=for-the-badge&logo=githubactions&logoColor=white)
![Licence](https://img.shields.io/badge/licence-Ouverte_2.0_(Etalab)-E1000F?style=for-the-badge)

</div>

---

## ✨ Pourquoi Linlux ?

- 🪟 **linwm** — un gestionnaire de fenêtres en mosaïque écrit à la main (C + Xlib, ~900 lignes commentées). Rapide, clavier d'abord, multi-écran, avec sa propre barre.
- 🧰 **Tout est déjà là** — une centaine d'outils de cyber, de dev et de bureautique installés tout seuls. Pas de chasse aux paquets.
- ⚙️ **Des Paramètres maison** — Wi-Fi, Bluetooth, son, écrans, clavier, énergie… tout dans une seule fenêtre, plus un menu rapide en haut à droite, comme sur GNOME.
- 🔄 **À jour en un commit** — pousser un commit `STABLE` construit l'ISO et met à jour tous les postes. `linlux-maj --upgrade` et c'est fait.
- 🪶 **ISO légère** — l'image ne contient que le strict minimum ; le reste se télécharge pendant l'installation. Démarrage et gravure rapides.
- 🇫🇷 **En français**, du clavier AZERTY jusqu'au guide de bienvenue.

---

## 🚀 Démarrage rapide

```sh
./setup.sh        # une seule fois : installe les outils de construction
./build.sh        # construit linlux-amd64.hybrid.iso  (20–40 min la 1ʳᵉ fois)
./test.sh         # teste l'ISO dans une VM  (--uefi pour l'UEFI, --2ecrans pour deux écrans)
```

**Sur une clé USB :**
```sh
sudo dd if=linlux-amd64.hybrid.iso of=/dev/sdX bs=4M status=progress
```
> ⚠️ Vérifie bien `/dev/sdX` avec `lsblk` — `dd` ne pardonne pas.

**Session live** : utilisateur `linlux`, mot de passe `live`.
Sur l'écran de connexion, choisis la session **« Linlux (linwm) »**.

---

## 🪟 linwm — le gestionnaire de fenêtres

Les fenêtres se rangent toutes seules en mosaïque ; tout se pilote au clavier avec la touche **Super** (la touche Windows). Code dans [`linwm/`](linwm/), réglages dans [`linwm/config.h`](linwm/config.h).

### Les raccourcis essentiels

| Raccourci | Action |
|---|---|
| **Super + Entrée** · Ctrl+Alt+T | Terminal (coupe la fenêtre active en deux) |
| **Super, Super** (double appui) | Rechercher une appli, comme Spotlight |
| **Super + D** | Lanceur d'applis |
| **Super + I** | Paramètres (clic en haut à droite de la barre : menu rapide) |
| **Super + Q** | Fermer la fenêtre |
| **Super + J / K** | Fenêtre suivante / précédente |
| **Super + H / L** | Rétrécir / agrandir la fenêtre active |
| **Super + T** | Changer de disposition : arbre `[+]` → spirale `[@]` → principale + pile `[]=` → monocle `[M]` |
| **Super + Espace** | Fenêtre flottante / en mosaïque |
| **Super + ← → ↑ ↓** | Remettre une fenêtre flottante dans la mosaïque de ce côté, ou l'échanger avec sa voisine |
| **Super + F** | Plein écran |
| **Super + S** | Épingler : visible sur tous les bureaux, au-dessus |
| **Super + 1…9** | Aller au bureau 1…9 *(touches & é " … en AZERTY)* |
| **Super + Maj + 1…9** | Envoyer la fenêtre au bureau 1…9 |
| **Super + O** | Écran suivant · **Super + Maj + O** : y envoyer la fenêtre |
| **Super + Maj + E** | Quitter la session |

> 🖱️ À la souris aussi : glisser l'espace entre deux fenêtres les redimensionne, **Super + clic gauche** déplace (lâcher sur une autre fenêtre pour les échanger), **Super + clic droit** redimensionne.

### ⌨️ Touches de fonction

Les touches multimédia d'un portable marchent directement : **volume**, **micro**, **luminosité**, **lecture / pause**, **écrans** (F7), **mode avion** (F8), **pavé tactile** (F10), **calculatrice** (F12), **Impr. écran**.

```sh
cd linwm
make            # compile
make test       # teste dans une fenêtre Xephyr (Alt au lieu de Super)
```

---

## ⚙️ Les Paramètres de Linlux

Une seule fenêtre (`linlux-parametres`, ou **Super + I**) pour tout régler, sans ouvrir d'autre appli :

<div align="center">

| 📶 Wi-Fi & réseau | 🔵 Bluetooth | 🔊 Son | 🖥️ Écrans |
|:---:|:---:|:---:|:---:|
| ⌨️ **Clavier** | 🖱️ **Souris & pavé** | 🔋 **Énergie** | 🎨 **Apparence** |
| 🌐 **Applis par défaut** | 🕐 **Date & heure** | 🔄 **Mises à jour** | ℹ️ **À propos** |

</div>

Et un **menu rapide** en haut à droite de la barre (volume, Wi-Fi, Bluetooth, mode avion, verrouiller, veille, déconnexion, redémarrer, éteindre). Les réglages sont gardés et réappliqués à chaque session.

---

## 📦 Une centaine d'outils, déjà installés

> L'ISO ne contient que le minimum (linwm, un terminal, le Wi-Fi, l'installateur). **Tout le reste se télécharge pendant l'installation** (`linlux-logiciels`). Sans réseau à ce moment-là, le poste finit l'installation à son premier démarrage. Pour relancer : `sudo linlux-logiciels`.

<table>
<tr><td width="50%" valign="top">

**🖥️ Bureau**
XFCE complet · Firefox · Thunderbird · Obsidian · toutes les polices et firmwares

**💻 Développement**
gcc · clang · cmake · Python · Node.js · Go · gdb + pwndbg · radare2 · pwntools · podman · neovim · tmux · ripgrep · jq · gh
*+ au choix :* **VS Code** ou **JetBrains Toolbox**

**🔐 Clés & chiffrement**
VeraCrypt · GnuPG · OpenPGP dans Thunderbird · « Mots de passe et clés » (GPG & SSH) · agent SSH du trousseau

</td><td width="50%" valign="top">

**🛡️ Cybersécurité**
Metasploit · Burp Suite · Ghidra · nmap · Wireshark · sqlmap · ffuf · gobuster · nikto · hashcat · john · hydra · impacket · NetExec · evil-winrm · aircrack-ng · CyberChef
📚 **Listes de mots** dans `/usr/share/wordlists` (rockyou, SecLists, règles hashcat)

**📟 Bluetooth · dump · forensic**
bluez · bettercap · btlejack · Sniffle · flashrom · openocd · esptool · sleuthkit · ddrescue · Volatility 3 · adb · scrcpy · jadx · frida

**🤖 Et aussi**
Claude Code · headcoach · Discord · Spotify (+ Spicetify)

</td></tr>
</table>

L'utilisateur est ajouté aux groupes `wireshark` et `dialout` (capture réseau et ports série sans `sudo`).

---

## 🔄 Mises à jour via GitHub

Les postes installés suivent la dernière **version STABLE** de [github.com/Luxinenglish/linlux](https://github.com/Luxinenglish/linlux).

```sh
linlux-maj --update        # y a-t-il une mise à jour ?
linlux-maj --upgrade       # l'installer (demande confirmation)
linlux-maj --upgrade -y    # sans confirmation
```

Une mise à jour recopie `config/includes.chroot/` à la racine, installe les paquets ajoutés aux listes, met à jour Debian, recompile linwm, puis lance une seule fois les nouveaux scripts de [`maj/`](maj/). Journal : `/var/log/linlux-maj.log`.

### Publier une version STABLE

```sh
git commit -m "STABLE : ce que j'ai changé" && git push
```

GitHub Actions construit alors l'ISO et la publie dans une *release* `stable-AAAAMMJJ-HHMM` (ISO + somme SHA-256) — c'est cette version que `linlux-maj` installe. Les autres commits ne sont **pas** distribués.

> 🧪 Pour tester `master` sur un poste sans attendre une STABLE : `LINLUX_BRANCHE=master linlux-maj --upgrade`.

---

## 🗺️ Où personnaliser quoi

| Je veux changer… | Fichier |
|---|---|
| Base, langue, clavier, nom de l'ISO | `auto/config` |
| Ce qui est **dans l'ISO** (minimum) | `config/package-lists/*.list.chroot` |
| Les **logiciels installés** sur le poste | `config/includes.chroot/usr/share/linlux/logiciels/*.list` + `…/sbin/linlux-logiciels` |
| Nom / version de la distro | `config/hooks/normal/9000-linlux-branding.hook.chroot` |
| Fond d'écran | `config/includes.chroot/usr/share/backgrounds/linlux/` |
| Fichiers à ajouter au système | `config/includes.chroot/` *(copié tel quel à la racine)* |
| Config par défaut des utilisateurs | `config/includes.chroot/etc/skel/` |

---

## 🖥️ Écrans

- **Plusieurs écrans** : chacun affiche un bureau et a sa propre barre, allumés tout seuls côte à côte (`linlux-ecrans`), même branchés en cours de session. Disposition sur mesure dans **Paramètres → Écrans**.
- **Taille automatique** dans une VM (QEMU et VirtualBox, même sans les additions invité). Sur un écran 4K, textes, barre et curseur sont agrandis.

## 🐚 Terminal

Le shell est **zsh**, richement auto-complété :

- **Tab** : menu navigable qui ignore la casse et corrige les fautes (`gti` → `git`).
- **Suggestion grise** tirée de l'historique : **→** pour l'accepter.
- **fzf** : **Ctrl+R** (historique), **Ctrl+T** (fichier), **Alt+C** (dossier).
- Commande connue en vert, inconnue en rouge, pendant la frappe.

Tes alias personnels vont dans `~/.zsh_aliases`.

## 💾 Persistance (session live)

La session live garde tes fichiers d'un démarrage à l'autre si elle trouve une partition nommée **`persistence`** avec un `persistence.conf` contenant `/ union`.

- **VM** : `./test.sh` crée `persistence.img` (8 Go) tout seul — supprime-le pour repartir de zéro.
- **Clé USB** (dans l'espace libre après le `dd`) :
  ```sh
  sudo fdisk /dev/sdX            # n (nouvelle partition), Entrée ×3, w
  sudo mkfs.ext4 -L persistence /dev/sdX3
  sudo mount /dev/sdX3 /mnt && echo "/ union" | sudo tee /mnt/persistence.conf && sudo umount /mnt
  ```
  > ⚠️ Vérifie `/dev/sdX` et le numéro de partition avec `lsblk`.

---

## 📄 Licence

Linlux est publié sous **[Licence Ouverte 2.0](LICENSE.md)** (Etalab) : réutilisation libre et gratuite, y compris commerciale, à la seule condition de **mentionner la paternité** (« Linlux »). Compatible CC-BY, ODbL et OGL.

---

<div align="center">

*Construit avec [live-build](https://live-team.pages.debian.net/live-manual/) · Debian 13 (trixie) · fait en France 🇫🇷*

</div>
