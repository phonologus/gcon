#!/bin/sh
# The Cocoa display server's tests: graphics.sh, ref.sh and window.sh,
# run with gcon-graphics-cocoa (../graphics/cocoa; built here unless
# $GCONGRAPHICS names one). window.sh opens real windows, briefly. The
# Cocoa server draws in copy mode with Core Graphics (aliased in ref.sh,
# which turns gcon's antialias attribute off), so ref.sh allows the edges
# of slanted lines and curves to differ from
# Arizona Icon's X11 reference, and text (tests/ref/tolerance-cocoa);
# graphics.sh's output is the SDL server's (the same fonts, through
# CoreText); then typing.gcn, characters composed by macOS's text input
# (typing.script: the server's method called, no keyboard layout needed).
#
#   tests/cocoa.sh
#
# Off macOS it says so and does nothing.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "$here/.." && pwd)

if [ -z "${GCONGRAPHICS:-}" ]; then
	if ! sh "$src/graphics/cocoa/build.sh" -check; then
		echo "cocoa: not macOS: the Cocoa server is not checked"
		exit 0
	fi
	sh "$src/graphics/cocoa/build.sh" >/dev/null || exit 2
	GCONGRAPHICS=$src/graphics/bin/gcon-graphics-cocoa
fi
export GCONGRAPHICS

fail=0
sh "$here/tests/graphics.sh" || fail=1
sh "$here/tests/utext.sh" || fail=1
sh "$here/tests/ref.sh" || fail=1
sh "$here/tests/window.sh" || fail=1

# typing: characters from macOS's text input, composed text (none of it an
# event until it is done; a click ends it), and &meta
gcon=${GCON:-$src/bin/gcon}
vm=${GCONVM:-$src/libexec/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" && "$gcon" build -o "$tmp/typing" "$here/tests/typing.gcn" || exit 2
ICONSDL_TEST_EVENTS=$(cat "$here/tests/typing.script") "$tmp/timeout" 30 "$vm" "$tmp/typing" >"$tmp/out" 2>&1 || echo "exit status $?" >>"$tmp/out"
if diff "$here/tests/typing.std" "$tmp/out"; then echo "typing: pass"; else echo "typing: FAIL"; fail=1; fi
[ $fail = 0 ] && echo "cocoa: pass" || echo "cocoa: FAIL"
exit $fail
