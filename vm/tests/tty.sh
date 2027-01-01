#!/bin/sh
# tty.sh: a terminal held open, open("/dev/tty", "k", bye), on a terminal of its
# own (pty.c): keys as they are typed, the size and its changes, and the terminal
# put back however the program ends, before what it has to say.
set -u
cd "$(dirname "$0")"
GCON=${GCON:-../../bin/gcon}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
${CC:-cc} -o "$T/pty" pty.c || exit 1
"$GCON" build -o "$T/tty" tty/tty.gcn || exit 1
bad=0
# try NAME WANT STEP...: the program told NAME, its output and end, on one line
try() {
	name=$1 want=$2
	shift 2
	got=$("$T/pty" 24x80 "$@" -- "$T/tty" "$name" 2>&1 | tr -d '\r' | tr '\n' '|')
	if [ "$got" != "$want" ]; then
		printf '%s: wanted %s\n%s:    got %s\n' "$name" "$want" "$name" "$got"
		bad=$((bad + 1))
	fi
}
try none 'fails|no size||as it was|exit 0|'
try end 'ready 24 80 key "a" key "q" <bye>|as it was|exit 0|' on:ready type:a on:key type:q
try end 'ready 24 80 key "\x03\x1a\x11\x13\r\x1c" key "\e[A" key "q" <bye>|as it was|exit 0|' \
	on:ready 'type:\x03\x1a\x11\x13\r\x1c' on:key 'type:\e[A' on:key type:q
try end 'ready 24 80 sized 30 100 key "q" <bye>|as it was|exit 0|' on:ready size:30x100 on:sized type:q
try close 'ready 24 80 key "q" <bye>closed||as it was|exit 0|' on:ready type:q
try again 'ready 24 80 key "q" <bye>ready2 key "q" <again>|as it was|exit 0|' on:ready type:q on:ready2 type:q
try stop 'ready 24 80 key "q" <bye>stopped||as it was|exit 1|' on:ready type:q
try exit 'ready 24 80 key "q" <bye>|as it was|exit 3|' on:ready type:q
try stopped 'ready 24 80 key "q" <bye>back key "q" <bye>|as it was|exit 0|' \
	on:ready type:q 'on:<bye>' rest:300 kill:CONT on:back type:q
for sig in 1 2 3 15; do
	try end "ready 24 80 <bye>|as it was|signal $sig|" on:ready kill:$sig
done
try abort 'ready 24 80 key "q" <bye>|as it was|signal 6|' on:ready type:q
# the line dropped: the signal, or the end of its keys, whichever it sees first
got=$("$T/pty" 24x80 on:ready hangup -- "$T/tty" end 2>&1 | tr '\n' '|')
case $got in
'|signal 1|'|'|exit 0|') ;;
*) echo "hangup: got $got"; bad=$((bad + 1)) ;;
esac
# a run-time error's message comes after
got=$("$T/pty" 24x80 on:ready type:q -- "$T/tty" error 2>&1 | tr -d '\r' | sed -n '1p;/^Run-time/p;/^as it/p;/^exit/p' | tr '\n' '|')
want='ready 24 80 key "q" <bye>|Run-time error 102|as it was|exit 1|'
[ "$got" = "$want" ] || { echo "error: got $got"; bad=$((bad + 1)); }
# the text by a pipe, the keys by hand
got=$("$T/pty" 24x80 on:ready type:q -- sh -c "echo text | $T/tty end; stty -a | grep -c ' icanon'" | tr -d '\r' | tr '\n' '|')
[ "$got" = 'ready 24 80 key "q" <bye>1||as it was|exit 0|' ] || { echo "pipe: got $got"; bad=$((bad + 1)); }
# no terminal at all, and Icon's own open
echo 'procedure main(); open("/dev/tty", "k"); end' >"$T/i.icn"
"$GCON" run "$T/i.icn" 2>&1 | grep -q 'error 209' || { echo "a .icn file's open takes \"k\""; bad=$((bad + 1)); }
echo "tty: $bad problems"
[ $bad = 0 ]
