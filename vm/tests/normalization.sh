#!/bin/sh
# Checks Unicode normalization (unormal, lib/gcon/unicode.gcn, generated
# by tools/unicode.sh) against Unicode's own test,
# deps/unicode/NormalizationTest.txt, of the version the module was
# made from: tests/normalization.gcn reads it and reports every line
# a form gets wrong, and any code point Part 1 does not list that a
# form changes. Needs a built gcon ($GCON, else this checkout's
# bin/gcon).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$gcon" build -o "$tmp/normalization" "$here/tests/normalization.gcn"
if "$tmp/normalization" <"$here/../deps/unicode/NormalizationTest.txt" >"$tmp/out"; then
	echo "normalization: $(tail -1 "$tmp/out")"
else
	head -40 "$tmp/out"
	echo "normalization: FAIL"
	exit 1
fi
