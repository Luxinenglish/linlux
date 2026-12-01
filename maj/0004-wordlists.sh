#!/bin/sh
# Listes de mots (/usr/share/wordlists, rockyou…) et SecLists complété
# (identifiants par défaut, Wi-Fi WPA) sur les postes déjà installés
exec linlux-logiciels --force seclists wordlists
