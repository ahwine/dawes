# Enable Powerlevel10k instant prompt. Should stay close to the top of ~/.zshrc.
if [[ -r "${XDG_CACHE_HOME:-$HOME/.cache}/p10k-instant-prompt-${(%):-%n}.zsh" ]]; then
  source "${XDG_CACHE_HOME:-$HOME/.cache}/p10k-instant-prompt-${(%):-%n}.zsh"
fi

# Source distro Zsh base if available (CachyOS / Oh My Zsh / modular ~/.config/zsh)
if [[ -f /usr/share/cachyos-zsh-config/cachyos-config.zsh ]]; then
  source /usr/share/cachyos-zsh-config/cachyos-config.zsh
elif [[ -d "$HOME/.config/zsh" ]]; then
  for _zfile in options.zsh export.zsh alias.zsh binds.zsh completion.zsh functions.zsh plugins.zsh theme.zsh; do
    [[ -f "$HOME/.config/zsh/$_zfile" ]] && source "$HOME/.config/zsh/$_zfile"
  done
  unset _zfile
fi

# Prompt: Powerlevel10k or Starship fallback
if [[ -f "$HOME/.p10k.zsh" ]] && typeset -f p10k >/dev/null 2>&1; then
  source "$HOME/.p10k.zsh"
elif command -v starship >/dev/null 2>&1; then
  eval "$(starship init zsh)"
fi

# Modern CLI tool aliases & FZF theme
if command -v eza >/dev/null 2>&1; then
  alias ls='eza --icons --group-directories-first'
  alias ll='eza -lh --icons --group-directories-first'
  alias la='eza -a --icons --group-directories-first'
  alias lla='eza -lah --icons --group-directories-first'
  alias tree='eza --tree --icons'
fi

if command -v bat >/dev/null 2>&1; then
  alias cat='bat --paging=never --style=plain'
fi

[[ -f "$HOME/.config/fzf/fzf-theme.sh" ]] && source "$HOME/.config/fzf/fzf-theme.sh"
export PATH="$HOME/.local/bin:$PATH"
