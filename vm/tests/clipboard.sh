#!/bin/sh
# The clipboard between programs, under X11 or Wayland, where the program that
# copied must hand the text over itself: cliptalk.gcn with another of itself
# and with the system's own tools (xclip; wl-copy and wl-paste), texts short,
# empty, long and in Unicode. cliptalk waits for its standard input throughout,
# not for events, so that the server must answer for a program busy elsewhere.
# x11.sh and wayland.sh run it, with the display server $GCONGRAPHICS.
#
#   tests/clipboard.sh x11|wayland
#
# Under Wayland only a program just typed in may copy: wtype types.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
GCON=${GCON:-$here/../bin/gcon}
vm=${GCONVM:-$here/../libexec/gcon-vm}
tmp=$(mktemp -d)
pids=
trap 'kill $pids 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"' EXIT
unset ICONSDL_TEST_EVENTS
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" || exit 2
"$GCON" build -o "$tmp/talk" "$here/tests/cliptalk.gcn" || exit 2
fail=0
bad() { echo "clipboard: $*"; fail=1; }

case $1 in
x11)
	put() { xclip -selection clipboard -in "$1" >/dev/null 2>&1; }
	get() { "$tmp/timeout" 10 xclip -selection clipboard -out >"$1" 2>/dev/null; }
	typed() { :; }
	command -v xclip >/dev/null 2>&1 && tools=1 || tools= ;;
wayland)
	put() { wl-copy --type 'text/plain;charset=utf-8' <"$1" >/dev/null 2>&1; }
	get() { "$tmp/timeout" 10 wl-paste --no-newline >"$1" 2>/dev/null; }
	typed() { wtype a; sleep 0.3; }
	command -v wl-copy >/dev/null 2>&1 && tools=1 || tools=
	# a keyboard throughout, as typed's goes with it
	wtype -s 120000 a >/dev/null 2>&1 &
	pids=$!
	sleep 0.3 ;;
esac

printf 'two\nlines\n' >"$tmp/short"
printf 'caf\303\251 \346\227\245\346\234\254 \360\237\230\200' >"$tmp/unicode"
awk 'BEGIN { for (i = 1; i <= 300000; i++) print "line", i, "\303\251" }' >"$tmp/long"
: >"$tmp/empty"

# two of cliptalk, a and b, each asked and answered by a pair of pipes
mkfifo "$tmp/ain" "$tmp/aout" "$tmp/bin" "$tmp/bout"
start() {	# start a|b
	"$tmp/timeout" 120 "$vm" "$tmp/talk" <"$tmp/$1in" >"$tmp/$1out" 2>"$tmp/$1err" &
	pids="$pids $!"
}
start a
exec 3>"$tmp/ain" 4<"$tmp/aout"
read -r r <&4
[ "$r" = open ] || { bad "no window: $(cat "$tmp/aerr")"; exit 1; }
a() { echo "$*" >&3; read -r r <&4 || r="nothing: $(cat "$tmp/aerr")"; }
b() { echo "$*" >&5; read -r r <&6 || r="nothing: $(cat "$tmp/berr")"; }
same() { cmp -s "$2" "$3" || bad "$1: not the same: $(wc -c <"$2") bytes, $(wc -c <"$3")"; }

a get "$tmp/o"; [ "$r" = no ] || bad "at first: $r"
if [ -n "$tools" ]; then
	for t in short unicode long; do
		put "$tmp/$t"; sleep 0.3
		a get "$tmp/o"; [ "$r" = yes ] || bad "get $t: $r"
		same "get $t" "$tmp/$t" "$tmp/o"
	done
	sleep 0.3; typed
	for t in short unicode empty long; do
		a put "$tmp/$t"; [ "$r" = yes ] || bad "put $t: $r"
		get "$tmp/o"
		same "put $t" "$tmp/$t" "$tmp/o"
	done
	if [ $1 = x11 ]; then	# as Latin-1, for an old program, and from one
		printf 'caf\303\251' >"$tmp/utf"
		printf 'caf\351' >"$tmp/latin"
		a put "$tmp/utf"
		"$tmp/timeout" 10 xclip -selection clipboard -out -target STRING >"$tmp/o"
		same "put as STRING" "$tmp/latin" "$tmp/o"
	fi
	# one that stops reading is no hindrance
	a put "$tmp/long"
	get /dev/stdout | head -c 10 >/dev/null
	a get "$tmp/o"; same "after one that left" "$tmp/long" "$tmp/o"
	get "$tmp/o"; same "and for the next" "$tmp/long" "$tmp/o"
fi

typed
for t in short empty unicode long; do
	a put "$tmp/$t"; [ "$r" = yes ] || bad "a puts $t: $r"
done
start b
exec 5>"$tmp/bin" 6<"$tmp/bout"
read -r r <&6
sleep 0.3
b get "$tmp/o"; [ "$r" = yes ] || bad "b gets: $r"
same "a to b" "$tmp/long" "$tmp/o"
if [ $1 = x11 ]; then
	a put "$tmp/short"
else			# a has not the keyboard now: refused, its last text kept
	a put "$tmp/short"; [ "$r" = no ] || bad "a puts without the keyboard: $r"
	b get "$tmp/o"; same "a's last text" "$tmp/long" "$tmp/o"
fi
typed
b put "$tmp/short"; [ "$r" = yes ] || bad "b puts: $r"
if [ $1 = x11 ]; then	# a's window has not the keyboard, under Wayland
	a get "$tmp/o"; same "b to a" "$tmp/short" "$tmp/o"
fi
exec 5>&- 6<&-		# b ends, and its text with it
sleep 0.5
a get "$tmp/o"; [ "$r" = no ] || bad "after b: $r"
exec 3>&- 4<&-
if [ $fail = 0 ]; then
	echo "clipboard: pass${tools:+ (and with xclip or wl-clipboard)}"
else
	echo "clipboard: FAIL"
	exit 1
fi
