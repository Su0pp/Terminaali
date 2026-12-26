#!/bin/sh
# Runs Terminaali without a screen and checks that it works as a terminal: programs run in
# it, it answers their questions, its pages open, and none of it prints a QML error.
#   tools/check.sh [path to terminaali]
bin=$(realpath "${1:-build/terminaali}") || exit 1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d) || exit 1
pid=
trap '[ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -rf "$tmp"' EXIT

export HOME="$tmp" XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" XDG_STATE_HOME="$tmp/state"
export XDG_CACHE_HOME="$tmp/cache" XDG_RUNTIME_DIR="$tmp/run" SHELL=/bin/sh LC_ALL=C.UTF-8
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1
unset DISPLAY WAYLAND_DISPLAY
mkdir -m 700 "$XDG_RUNTIME_DIR"
cd "$tmp" || exit 1

failed=0
pass() { echo "ok      $1"; }
fail() {
    echo "FAILED  $1"
    [ -f "$tmp/log" ] && sed 's/^/        /' "$tmp/log"
    failed=1
}
clean() { ! grep -qE 'qrc:/|QQmlApplicationEngine|QQmlComponent|is not installed' "$tmp/log"; }

# Draws a window and saves a picture of it: snapshot <name> <page to open, or ""> [arguments…]
snapshot() {
    name=$1 page=$2
    shift 2
    rm -f "$tmp/shot.png"
    TERMINAALI_SNAPSHOT="$tmp/shot.png" TERMINAALI_SNAPSHOT_DELAY=2500 TERMINAALI_SNAPSHOT_PAGE=$page \
        timeout 60 "$bin" "$@" >"$tmp/log" 2>&1
    code=$?
    if [ $code -eq 0 ] && [ -s "$tmp/shot.png" ] && clean; then pass "$name"; else fail "$name (exit code $code)"; fi
}

# Waits up to 15 seconds for a file to have something in it
appears() {
    n=0
    while [ ! -s "$1" ] && [ $n -lt 150 ]; do sleep 0.1; n=$((n + 1)); done
    [ -s "$1" ]
}

timeout 20 "$bin" --version >"$tmp/log" 2>&1 && grep -q '^terminaali [0-9]' "$tmp/log" && pass "--version" || fail "--version"

snapshot "a window" ""
snapshot "the settings page" settings
snapshot "the shortcuts page" shortcuts
snapshot "the command history" history
snapshot "the command palette" palette
snapshot "saving a layout" layout
snapshot "the quick terminal" "" --quick

# What programs get back when they ask the terminal about itself
snapshot "running a program" "" -e sh "$here/check_replies.sh" "$tmp/replies"
expect() {
    if grep -qF -- "$2" "$tmp/replies" 2>/dev/null; then
        pass "$1"
    else
        fail "$1: expected $2, got $(cat "$tmp/replies" 2>/dev/null)"
    fi
}
expect "TERM and colours" 'env xterm-256color truecolor Terminaali'
expect "cursor position" '<ESC>[3;5R'
expect "sixel and clipboard support" '<ESC>[?62;4;22;52c'
expect "cell size in pixels" '<ESC>[6;'
expect "kitty keyboard" '<ESC>[?5u'
expect "background colour" '<ESC>]11;rgb:'
expect "kitty graphics" '<ESC>_Gi=31;OK<ESC>\'

# A saved layout: its tabs and panes open and run their commands, also the ones out of sight
mkdir -p "$XDG_CONFIG_HOME/terminaali"
cat > "$XDG_CONFIG_HOME/terminaali/layouts.json" <<END
{ "layouts": [{ "name": "Two tabs", "tabs": [
  { "tree": { "leaf": { "dir": "~", "command": "echo one > '$tmp/one'" } } },
  { "tree": { "leaf": { "dir": "~", "command": "echo two > '$tmp/two'" } } }] }] }
END
TERMINAALI_SNAPSHOT="$tmp/shot.png" TERMINAALI_SNAPSHOT_DELAY=5000 timeout 60 "$bin" --layout "two tabs" >"$tmp/log" 2>&1
if [ -s "$tmp/one" ] && [ -s "$tmp/two" ] && clean; then pass "a saved layout"; else fail "a saved layout"; fi

# One process for all windows: a second launch hands its command to the first
"$bin" >"$tmp/log" 2>&1 &
pid=$!
sleep 3
timeout 20 "$bin" -e sh -c "echo \$PPID > '$tmp/second'; sleep 30"
if appears "$tmp/second" && [ "$(cat "$tmp/second")" = "$pid" ] && clean; then
    pass "a second launch opens in the same process"
else
    fail "a second launch opens in the same process"
fi

# Asked to stop (logging out), it saves the session and goes
kill "$pid" 2>/dev/null
n=0
while kill -0 "$pid" 2>/dev/null && [ $n -lt 100 ]; do sleep 0.1; n=$((n + 1)); done
if ! kill -0 "$pid" 2>/dev/null && [ -s "$XDG_STATE_HOME/terminaali/session.json" ]; then
    pass "saves the session when stopped"
    pid=
else
    fail "saves the session when stopped"
fi

exit $failed
