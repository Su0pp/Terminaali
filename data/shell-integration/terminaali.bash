# Terminaali shell integration for bash. Add this to the end of ~/.bashrc:
#   [ -n "$TERMINAALI_SHELL_INTEGRATION" ] && source "$TERMINAALI_SHELL_INTEGRATION/terminaali.bash"
# It marks where each prompt, command and output starts (OSC 133) and reports the current
# folder (OSC 7).

if [[ $- == *i* && "$TERM_PROGRAM" == Terminaali && -z "$__terminaali_loaded" ]]; then
    __terminaali_loaded=1

    __terminaali_precmd() {
        local status=$?
        # Where bash's history is now, to tell whether the next command got added
        [[ "$(HISTTIMEFORMAT= builtin history 1)" =~ ^[[:space:]]*([0-9]+) ]] && __terminaali_last=${BASH_REMATCH[1]}
        # Plain keys again, in case a program that asked for others crashed
        printf '\e[=0u'
        # The command before this prompt has finished (ignored if none ran)
        printf '\e]133;D;%s\a\e]133;A\a\e]7;file://%s%s\a' "$status" "$HOSTNAME" "$PWD"
        return $status
    }

    # Keep $? intact for anything else in PROMPT_COMMAND
    if [[ "$(declare -p PROMPT_COMMAND 2>/dev/null)" == "declare -a"* ]]; then
        PROMPT_COMMAND=(__terminaali_precmd "${PROMPT_COMMAND[@]}")
    else
        PROMPT_COMMAND="__terminaali_precmd${PROMPT_COMMAND:+; $PROMPT_COMMAND}"
    fi
    # After the prompt: the command starts here. PS0 is printed when a command is run.
    PS1="$PS1"'\[\e]133;B\a\]'
    # With the exact text of the command, for the history panel. A command that isn't in
    # bash's own history (one with a space in front, or a repeat) goes without
    __terminaali_command() {
        local LC_ALL=C HISTTIMEFORMAT= entry number text out= c i
        entry=$(builtin history 1)
        [[ "$entry" =~ ^[[:space:]]*([0-9]+)[*[:space:]][[:space:]](.*) ]] || return
        number=${BASH_REMATCH[1]} text=${BASH_REMATCH[2]}
        [[ "$number" == "$__terminaali_last" ]] && return
        for ((i = 0; i < ${#text}; i++)); do
            c=${text:i:1}
            case "$c" in
                [a-zA-Z0-9/_.-]) out+=$c ;;
                *) printf -v c '%%%02X' "'$c"; out+=${c/FFFFFFFFFFFFFF/} ;;
            esac
        done
        printf ';cmdline_url=%s' "$out"
    }
    PS0="${PS0}"'\e]133;C$(__terminaali_command)\a'
fi
