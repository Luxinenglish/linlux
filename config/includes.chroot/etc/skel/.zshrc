# ~/.zshrc — terminal Linlux : beaucoup d'auto-complétion.
#
#   Tab ............ compléter (menu navigable avec les flèches, Tab / Maj+Tab)
#   → ou Fin ....... accepter la suggestion grise (tirée de l'historique)
#   Ctrl + →  ...... n'en accepter qu'un mot
#   ↑ / ↓ .......... remonter l'historique des commandes qui commencent pareil
#   Ctrl + R ....... chercher dans tout l'historique (fzf, recherche floue)
#   Ctrl + T ....... insérer un fichier (fzf)     Alt + C : aller dans un dossier
#   cd **<Tab> ..... recherche floue de dossiers (marche aussi : vim **<Tab>…)
#
# Les fautes de frappe sont corrigées pendant la complétion (« gti » -> git),
# les majuscules ne comptent pas, et « d/l/s<Tab> » complète Documents/linlux/src.

# ---------- Historique ----------
HISTFILE=~/.zsh_history
HISTSIZE=50000
SAVEHIST=50000
setopt extended_history share_history hist_ignore_all_dups hist_ignore_space \
       hist_reduce_blanks hist_verify

# ---------- Confort ----------
setopt auto_cd auto_pushd pushd_ignore_dups pushd_silent   # « Documents » suffit pour y aller
setopt interactive_comments no_beep extended_glob
setopt complete_in_word always_to_end auto_menu auto_list auto_param_slash list_packed
unsetopt menu_complete flow_control       # Ctrl+S ne fige plus le terminal

# ---------- Complétion ----------
fpath=(/usr/share/zsh/vendor-completions $fpath)
zmodload zsh/complist
autoload -Uz compinit
compinit -d "${XDG_CACHE_HOME:-$HOME/.cache}/zcompdump-$ZSH_VERSION"
_comp_options+=(globdots)                 # fichiers cachés aussi

[ -n "$LS_COLORS" ] || eval "$(dircolors -b)"

zstyle ':completion:*' completer _extensions _complete _approximate
zstyle ':completion:*' use-cache on
zstyle ':completion:*' cache-path "${XDG_CACHE_HOME:-$HOME/.cache}/zsh-complétion"
zstyle ':completion:*' menu select
# majuscules/minuscules, puis morceaux de mots (« f-b » -> foo-bar), puis n'importe où dans le nom
zstyle ':completion:*' matcher-list 'm:{a-zA-Z}={A-Za-z}' 'r:|[._-]=* r:|=*' 'l:|=* r:|=*'
zstyle ':completion:*' list-colors "${(s.:.)LS_COLORS}"
zstyle ':completion:*' group-name ''
zstyle ':completion:*' verbose yes
zstyle ':completion:*' squeeze-slashes true
zstyle ':completion:*' special-dirs true
zstyle ':completion:*' rehash true        # nouveaux programmes installés : complétés tout de suite
zstyle ':completion:*:descriptions' format '%F{blue}%B── %d ──%b%f'
zstyle ':completion:*:messages'     format '%F{magenta}%d%f'
zstyle ':completion:*:warnings'     format '%F{red}rien ne correspond : %d%f'
zstyle ':completion:*:corrections'  format '%F{yellow}%B── %d (fautes : %e) ──%b%f'
zstyle ':completion:*:approximate:*' max-errors 'reply=($(( ($#PREFIX + $#SUFFIX) / 3 > 3 ? 3 : ($#PREFIX + $#SUFFIX) / 3 )))'
zstyle ':completion:*:options' description yes
zstyle ':completion:*:options' auto-description '%d'
zstyle ':completion:*:*:-command-:*:*' group-order aliases builtins functions commands
zstyle ':completion:*:*:cd:*' tag-order local-directories directory-stack path-directories
zstyle ':completion:*:sudo:*' command-path /usr/local/sbin /usr/local/bin /usr/sbin /usr/bin /sbin /bin
zstyle ':completion:*:*:kill:*:processes' list-colors '=(#b) #([0-9]#) ([0-9a-z-]#)*=01;34=0=01'
zstyle ':completion:*:*:kill:*' menu yes select
zstyle ':completion:*:*:kill:*' force-list always
zstyle ':completion:*:processes' command 'ps -u $USER -o pid,user,comm -w'
zstyle ':completion:*:manuals' separate-sections true

# ---------- Clavier ----------
bindkey -e
autoload -Uz up-line-or-beginning-search down-line-or-beginning-search
zle -N up-line-or-beginning-search
zle -N down-line-or-beginning-search
bindkey '^[[A' up-line-or-beginning-search    ; bindkey '^[OA' up-line-or-beginning-search
bindkey '^[[B' down-line-or-beginning-search  ; bindkey '^[OB' down-line-or-beginning-search
bindkey '^[[H' beginning-of-line  ; bindkey '^[OH' beginning-of-line ; bindkey '^[[1~' beginning-of-line
bindkey '^[[F' end-of-line        ; bindkey '^[OF' end-of-line       ; bindkey '^[[4~' end-of-line
bindkey '^[[3~' delete-char
bindkey '^[[1;5C' forward-word    ; bindkey '^[[1;5D' backward-word
bindkey '^H' backward-kill-word                 # Ctrl + Retour arrière
bindkey '^[[Z' reverse-menu-complete            # Maj + Tab
bindkey -M menuselect '^[[Z' reverse-menu-complete
bindkey -M menuselect '^[' send-break           # Échap ferme le menu

# ---------- Invite : « linlux_🎀:~$ » (comme avant) ----------
PROMPT='%F{green}%Blinlux_🎀%b%f:%F{blue}%B%~%b%f%(?..%F{red} [%?]%f)%(!.#.$) '
precmd() { print -Pn '\e]0;linlux_🎀: %~\a' }   # titre de la fenêtre

# ---------- Alias ----------
alias ls='ls --color=auto' grep='grep --color=auto' ip='ip --color=auto'
alias ll='ls -alF --color=auto' la='ls -A' l='ls -CF'
alias maj='sudo apt update && sudo apt full-upgrade'
alias ..='cd ..' ...='cd ../..'
[ -f ~/.zsh_aliases ] && . ~/.zsh_aliases     # tes alias à toi

# ---------- fzf : recherche floue (Ctrl+R, Ctrl+T, Alt+C, **<Tab>) ----------
export FZF_DEFAULT_OPTS='--height=40% --layout=reverse --border=rounded --info=inline
  --color=bg+:#2b6ea0,fg+:#ffffff,hl:#5fa8e0,hl+:#ffffff,border:#5fa8e0,prompt:#5fa8e0,pointer:#5fa8e0'
if command -v fzf >/dev/null 2>&1; then
	if fzf --zsh >/dev/null 2>&1; then
		source <(fzf --zsh)
	else
		for f in /usr/share/doc/fzf/examples/key-bindings.zsh /usr/share/doc/fzf/examples/completion.zsh; do
			[ -f "$f" ] && . "$f"
		done
	fi
fi

# ---------- Suggestions grises pendant la frappe ----------
if [ -f /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh ]; then
	ZSH_AUTOSUGGEST_STRATEGY=(history completion)
	ZSH_AUTOSUGGEST_HIGHLIGHT_STYLE='fg=#6b789c'
	ZSH_AUTOSUGGEST_BUFFER_MAX_SIZE=80
	. /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh
	bindkey '^[[1;5C' forward-word               # Ctrl+→ : un mot de la suggestion
	bindkey '^ ' autosuggest-accept              # Ctrl+Espace : toute la suggestion
fi

# ---------- Couleurs pendant la frappe (vert = commande connue, rouge = inconnue) ----------
# (doit rester en dernier)
if [ -f /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]; then
	ZSH_HIGHLIGHT_HIGHLIGHTERS=(main brackets)
	. /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
fi
