#!/bin/sh
# Checks the grapheme step (&graphemes, gend, gstart; vm/src/step.c)
# against Unicode's own test, deps/unicode/GraphemeBreakTest.txt, of
# the version the classes were made from (vm/tools/mkgrapheme.sh):
# tests/graphemes.icn reads it and reports every line it splits
# otherwise. Needs a built gcon ($GCON, else this checkout's bin/gcon).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$gcon" build -o "$tmp/graphemes" "$here/tests/graphemes.icn"
if "$tmp/graphemes" <"$here/../deps/unicode/GraphemeBreakTest.txt" >"$tmp/out"; then
	echo "graphemes: $(tail -1 "$tmp/out")"
else
	cat "$tmp/out"
	echo "graphemes: FAIL"
	exit 1
fi
