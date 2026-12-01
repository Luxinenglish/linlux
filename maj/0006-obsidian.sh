#!/bin/sh
# Ajout d'Obsidian (notes en Markdown) aux postes déjà installés
command -v obsidian >/dev/null && exit 0
exec linlux-logiciels --force obsidian
