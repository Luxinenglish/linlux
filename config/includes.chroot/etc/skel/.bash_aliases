# Alias Linlux
alias ll='ls -alF --color=auto'
alias maj='sudo apt update && sudo apt full-upgrade'

# Invite de commande Linlux : « linlux_🎀:~$ »
# (\w = dossier courant ; en vert et bleu)
PS1='\[\e[01;32m\]linlux_🎀\[\e[00m\]:\[\e[01;34m\]\w\[\e[00m\]\$ '
case "$TERM" in
  xterm*|rxvt*) PS1="\[\e]0;linlux_🎀: \w\a\]$PS1" ;;  # titre de la fenêtre
esac
