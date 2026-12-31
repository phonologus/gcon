#!/bin/sh
# Dead keys, composed by the display server ($GCONGRAPHICS): tests/window's
# text.gcn with the keys of deadkeys.script, on a US International keyboard
# (the circumflex is there shift and 6), which x11.sh and wayland.sh, who
# run it, have set. An accent and a letter it goes on, twice;
# an accent and one it does not (nothing).
#
#   tests/deadkeys.sh
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
GCON=${GCON:-$here/../bin/gcon}
vm=${GCONVM:-$here/../libexec/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" || exit 2
"$GCON" build -o "$tmp/text" "$here/tests/window/text.gcn" || exit 2
ICONSDL_TEST_EVENTS=$(cat "$here/tests/deadkeys.script") "$tmp/timeout" 30 "$vm" "$tmp/text" >"$tmp/out" 2>&1 ||
	echo "exit status $?" >>"$tmp/out"
if diff "$here/tests/deadkeys.std" "$tmp/out"; then
	echo "deadkeys: pass"
else
	echo "deadkeys: FAIL"
	exit 1
fi
