#!/bin/sh
# Run inside Terminaali by check.sh: asks the terminal questions and writes what it answers
# to the file given, with ESC shown as <ESC>.
out=$1
esc=$(printf '\033')
ask() {
    printf "$1" >/dev/tty
    sleep 0.2
    dd bs=256 count=1 2>/dev/null </dev/tty | sed "s/$esc/<ESC>/g" >>"$out"
    echo >>"$out"
}
echo "env $TERM $COLORTERM $TERM_PROGRAM" >"$out"
stty raw -echo min 0 time 20
ask '\033[3;5H\033[6n'
ask '\033[c'
ask '\033[16t'
ask '\033[>5u\033[?u\033[<u'
ask '\033]11;?\033\\'
ask '\033_Ga=q,i=31,s=1,v=1,f=24;AAAA\033\\'
stty sane
sleep 5 # stay open for the picture
