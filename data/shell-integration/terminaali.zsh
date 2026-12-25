# Terminaali shell integration for zsh. Add this to the end of ~/.zshrc:
#   [ -n "$TERMINAALI_SHELL_INTEGRATION" ] && source "$TERMINAALI_SHELL_INTEGRATION/terminaali.zsh"
# It marks where each prompt, command and output starts (OSC 133) and reports the current
# folder (OSC 7).

if [[ -o interactive && "$TERM_PROGRAM" == Terminaali && -z "$__terminaali_loaded" ]]; then
    __terminaali_loaded=1

    __terminaali_precmd() {
        local exit_status=$?
        # Plain keys again, in case a program that asked for others crashed
        print -n "\e[=0u"
        print -n "\e]133;D;${exit_status}\a\e]133;A\a\e]7;file://${HOST}${PWD}\a"
        # Prompt themes rebuild PS1 each time; add the mark after the prompt again
        [[ "$PS1" == *$'\e]133;B\a'* ]] || PS1="${PS1}%{"$'\e]133;B\a'"%}"
        return $exit_status
    }
    # With the exact text of the command, for the history panel
    __terminaali_preexec() {
        emulate -L zsh
        setopt extended_glob no_multibyte
        local text="${1//(#m)[^a-zA-Z0-9\/_.-]/%${(l:2::0:)$(([##16]#MATCH))}}"
        print -rn -- $'\e]133;C;cmdline_url='"$text"$'\a'
    }

    # First in line, so it sees the command's exit status before other hooks change it
    precmd_functions=(__terminaali_precmd $precmd_functions)
    preexec_functions+=(__terminaali_preexec)
fi
