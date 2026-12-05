#!/bin/sh
# The step benchmark: string kernels (a fresh string's elements found,
# *s, !s, s[i], s[i:j], move, find, tokens by a kset, reverse) under
# &bytes, &codepoints, &graphemes and the word step of tests/words.gcn
# (a user's step, UAX #29 in Gcon), on texts of many scripts: the
# passages in tests/stepbench (written for gcon; one text, eleven
# languages), Vietnamese decomposed too, and the emoji of Unicode's
# deps/unicode/emoji-test.txt (all but the components, ten to a line).
# Each text is repeated to SIZE bytes (default 262144). Milliseconds
# from &time, so for comparing runs on one machine; each step's time
# over &bytes's beside it.
#
#   tests/stepbench.sh [SIZE]
#
# Needs a built gcon ($GCON, else this checkout's bin/gcon).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sh "$here/tests/wbclass.sh" "$tmp/wbclass.gcn"
grep -v '^#' "$here/../deps/unicode/emoji-test.txt" | grep -v '; component' |
	awk -F'# ' 'NF > 1 { split($2, f, " "); printf "%s%s", f[1], (++n % 10 ? " " : "\n") } END { print "" }' >"$tmp/emoji.txt"
IPATH="$tmp $here/tests" "$gcon" build -o "$tmp/stepbench" "$here/tests/stepbench.gcn"
"$tmp/stepbench" "${1:-262144}" "$here"/tests/stepbench/*.txt "$tmp/emoji.txt"
