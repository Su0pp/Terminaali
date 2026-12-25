# Terminaali shell integration for fish. Loaded automatically (Terminaali puts its folder on
# XDG_DATA_DIRS, and fish reads vendor_conf.d from there). It marks where each prompt,
# command and output starts (OSC 133) and reports the current folder (OSC 7).
# Harmless if fish marks prompts itself too: Terminaali ignores repeated marks.

if not status is-interactive; or test "$TERM_PROGRAM" != Terminaali; or set -q __terminaali_loaded
    exit
end
set -g __terminaali_loaded 1

function __terminaali_report_cwd --on-variable PWD
    printf '\e]7;file://%s%s\a' $hostname (string escape --style=url -- $PWD)
end

function __terminaali_prompt_start --on-event fish_prompt
    printf '\e]133;A\a'
    # Mark where the typed command starts: after the prompt. fish_prompt is usually defined
    # after this file runs (config.fish, a theme), so wrap it the first time round.
    if not functions -q __terminaali_original_prompt; and functions -q fish_prompt
        functions -c fish_prompt __terminaali_original_prompt
        function fish_prompt
            __terminaali_original_prompt
            printf '\e]133;B\a'
        end
    end
end

function __terminaali_preexec --on-event fish_preexec
    # With the exact text of the command, for the history panel
    printf '\e]133;C;cmdline_url=%s\a' (string join \n -- $argv[1] | string escape --style=url | string join %0A)
end

function __terminaali_postexec --on-event fish_postexec
    printf '\e]133;D;%s\a' $status
end

__terminaali_report_cwd
