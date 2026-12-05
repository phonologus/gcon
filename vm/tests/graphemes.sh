#!/bin/sh
# Checks the grapheme step (&graphemes, gnext, gprev; vm/src/wcwidth.c)
# against Unicode's own test, deps/unicode/GraphemeBreakTest.txt, of
# the version the classes were made from (vm/tools/mkwcwidth.sh):
# tests/graphemes.gcn reads it and reports every line it splits
# otherwise; and that vm/src/wcwidth.c, which reads them, compiles
# alone; and tests/emoji.gcn, that every sequence of Unicode's
# deps/unicode/emoji-test.txt is one grapheme, alone and in a string
# of them all. Needs a built gcon ($GCON, else this checkout's bin/gcon).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# wcwidth.c stands alone (libc only), to be copied: compile it so
mkdir "$tmp/alone"
cp "$here/src/wcwidth.c" "$here/src/wcwidth.h" "$here/src/wctab.h" "$tmp/alone"
${CC:-cc} -std=c11 -pedantic -Wall -Wextra -Werror -c -o "$tmp/alone/wcwidth.o" "$tmp/alone/wcwidth.c" ||
	{ echo "graphemes: wcwidth.c does not compile alone"; exit 1; }
"$gcon" build -o "$tmp/graphemes" "$here/tests/graphemes.gcn"
if "$tmp/graphemes" <"$here/../deps/unicode/GraphemeBreakTest.txt" >"$tmp/out"; then
	echo "graphemes: $(tail -1 "$tmp/out")"
else
	cat "$tmp/out"
	echo "graphemes: FAIL"
	exit 1
fi
# every emoji sequence of Unicode's emoji-test.txt, alone and together
"$gcon" build -o "$tmp/emoji" "$here/tests/emoji.gcn"
if "$tmp/emoji" <"$here/../deps/unicode/emoji-test.txt" >"$tmp/out"; then
	echo "graphemes: emoji: $(tail -1 "$tmp/out")"
else
	cat "$tmp/out"
	echo "graphemes: emoji: FAIL"
	exit 1
fi
