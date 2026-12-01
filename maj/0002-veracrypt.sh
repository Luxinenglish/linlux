#!/bin/sh
# Ajout de VeraCrypt (chiffrement de disques et de conteneurs) aux postes déjà installés
command -v veracrypt >/dev/null && exit 0
exec linlux-logiciels --force veracrypt
