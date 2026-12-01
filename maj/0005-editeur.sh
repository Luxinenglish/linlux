#!/bin/sh
# Éditeur de code pour les postes déjà installés : VS Code, JetBrains Toolbox
# ou aucun, au choix dans le terminal (sur un nouveau poste, le choix se
# fait pendant l'installation, dans Calamares).
CHOIX=/var/lib/linlux/editeur

# déjà choisi, ou un éditeur déjà là : rien à demander
[ -s "$CHOIX" ] && exit 0
if command -v code >/dev/null 2>&1 || [ -x /opt/jetbrains-toolbox/bin/jetbrains-toolbox ]; then
	exit 0
fi

# pas de terminal (mise à jour lancée depuis les Paramètres) : on reposera
# la question à la prochaine mise à jour faite dans un terminal
if [ ! -t 0 ]; then
	echo "Éditeur de code : lance « sudo linlux-maj --upgrade » dans un terminal pour choisir."
	exit 1
fi

echo
echo "Quel éditeur de code installer ?"
echo "  1) Visual Studio Code"
echo "  2) JetBrains Toolbox (IntelliJ IDEA, PyCharm, CLion…)"
echo "  3) Aucun"
while :; do
	printf "Ton choix [1-3] : "
	read -r r || exit 1
	case "$r" in
		1) e=vscode ;;
		2) e=jetbrains ;;
		3) e=aucun ;;
		*) echo "Réponds 1, 2 ou 3."; continue ;;
	esac
	break
done

mkdir -p "$(dirname "$CHOIX")"
if [ "$e" = aucun ]; then
	echo aucun > "$CHOIX"
	echo "Pas d'éditeur. Pour en installer un plus tard : Paramètres > Mises à jour."
	exit 0
fi
linlux-logiciels --force "$e" && echo "$e" > "$CHOIX"
