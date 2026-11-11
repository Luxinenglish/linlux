#!/bin/sh
# Teste linwm dans une fenêtre (Xephyr), sans toucher à ta session.
# Touche principale : Alt.  Alt+Maj+E pour quitter.
set -e
cd "$(dirname "$0")"
make -s linwm-test
for cmd in Xephyr xterm dmenu_run; do
	command -v "$cmd" >/dev/null || echo "⚠️  $cmd manquant : sudo apt install xserver-xephyr xterm suckless-tools"
done

D=:7
Xephyr $D -screen 1280x800 -ac -br -noreset -resizeable 2>/dev/null &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT INT TERM
sleep 1

export DISPLAY=$D
unset WAYLAND_DISPLAY   # les applis lancées doivent aller dans Xephyr
xsetroot -solid '#121830'
xrdb -merge Xresources   # terminal noir
(while xsetroot -name "test linwm  |  $(date +%H:%M:%S)"; do sleep 1; done) 2>/dev/null &
./linwm-test
