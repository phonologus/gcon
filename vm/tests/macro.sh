#!/bin/sh
# The macro benchmark: a small troff-like macro expander in Gcon
# (tests/macro/macro.gcn: requests, macros with arguments, strings,
# registers, escapes, conditionals, filling and justifying) over a
# document made here: tests/macro/tmac's macro package, then, for each
# of tests/stepbench's texts (eleven languages, written for gcon), a
# section heading, paragraphs with font changes, characters (\(em),
# strings and registers, a list and an indented quotation, repeated to
# about SIZE bytes (default 1048576). Run under &bytes and &codepoints:
# the same program, lines measured in bytes or in code points.
#
#   tests/macro.sh [-record] [SIZE]
#
# Checks: under both steps the English sections format alike (made ASCII,
# where bytes are code points), and each step's output's checksum is
# the one recorded in tests/macro/sums (-record rewrites it; read the
# difference first: the expander's output is gcon's, no other Icon has
# steps). Times are the best of three, in seconds, and codepoints's
# over bytes's. Needs a built gcon ($GCON, else this checkout's
# bin/gcon); GCONVM, if set, names the gcon-vm to run.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
record=
[ "${1:-}" = -record ] && { record=1; shift; }
size=${1:-1048576}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/tests/besttime.c"
"$gcon" build -o "$tmp/macro" "$here/tests/macro/macro.gcn"
run() { # STEP DOC
	if [ "${GCONVM:-}" ]; then "$GCONVM" "$tmp/macro" "$@"; else "$tmp/macro" "$@"; fi
}

# section TEXT LANG REP: one section of the document, from TEXT's words:
# every 11th in bold, every 17th followed by a dash, every 23rd by the
# string co; a list of the first eight words in pairs; a quotation of
# the first line; wide paragraphs in odd repetitions.
section() {
	awk -v lang="$2" -v rep="$3" '
	{ text = text (NR > 1 ? " " : "") $0; if (NR == 1) first = $0 }
	END {
		n = split(text, w, " ")
		print ".SH \"" lang " " rep "\""
		print ".PP" (rep % 2 ? " wide" : "")
		line = ""
		for (i = 1; i <= n; i++) {
			x = w[i]
			if (i % 11 == 0) x = "\\fB" x "\\fR"
			if (i % 17 == 0) x = x " \\(em"
			if (i % 23 == 0) x = x " \\*[co]"
			line = line (line == "" ? "" : " ") x
			if (i % 9 == 0) { print line; line = "" }
		}
		if (line != "") print line
		for (i = 1; i + 1 <= n && i <= 8; i += 2)
			print ".LI " w[i] " " w[i + 1]
		gsub(/"/, "", first)
		print ".QP" (rep % 2 ? " wide" : " narrow") " \"" first "\""
		print text
		print "\\*[note]"
		print ".PP"
	}' "$1"
}
cp "$here/tests/macro/tmac" "$tmp/doc"
rep=0
while [ "$(wc -c <"$tmp/doc")" -lt "$size" ]; do
	rep=$((rep + 1))
	for f in "$here"/tests/stepbench/*.txt; do
		section "$f" "$(basename "$f" .txt)" $rep
	done >>"$tmp/doc"
done
# The English sections, made ASCII (the package's characters and the
# dashes as ASCII), where bytes are code points: both steps format them
# alike.
ascii() { sed 's/\\(bu/*/g; s/\\(co/(c)/g; s/\\(lq/"/g; s/\\(rq/"/g; s/\\(em/--/g'; }
{ ascii <"$here/tests/macro/tmac"; section "$here/tests/stepbench/en.txt" en 1 | ascii; } >"$tmp/en"

status=0
run bytes "$tmp/en" >"$tmp/en.bytes"
run codepoints "$tmp/en" >"$tmp/en.codepoints"
cmp -s "$tmp/en.bytes" "$tmp/en.codepoints" || { echo "macro: English differs under bytes and codepoints"; status=1; }
for st in bytes codepoints; do
	run $st "$tmp/doc" >"$tmp/out.$st"
	echo "$st $(cksum <"$tmp/out.$st" | awk '{ print $1, $2 }')"
done >"$tmp/sums"
if [ "$record" ]; then
	cp "$tmp/sums" "$here/tests/macro/sums"
elif [ "$size" = 1048576 ]; then
	cmp -s "$tmp/sums" "$here/tests/macro/sums" || {
		echo "macro: output differs from tests/macro/sums:"
		cat "$tmp/sums"
		status=1
	}
fi
vm=${GCONVM:-}
tb=$("$tmp/besttime" sh -c "exec $vm $tmp/macro bytes $tmp/doc >/dev/null")
tc=$("$tmp/besttime" sh -c "exec $vm $tmp/macro codepoints $tmp/doc >/dev/null")
echo "$(wc -c <"$tmp/doc") $(wc -l <"$tmp/out.bytes") $tb $tc" |
	awk '{ printf "macro: %d bytes of input, %d lines out; bytes %.3f s, codepoints %.3f s (%.2f)\n", $1, $2, $3 / 1e9, $4 / 1e9, $4 / $3 }'
exit $status
