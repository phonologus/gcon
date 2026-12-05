#!/bin/sh
# Stress tests of the steps (design/design.md, "Decision (Sean,
# 2026-12-02): `with p do e`"): tests/wordbreak.gcn checks the word
# step of tests/words.gcn, a user's step written from UAX #29, against
# Unicode's deps/unicode/WordBreakTest.txt; tests/steps.gcn runs inputs
# at the edges of UAX #29 and of the boundary arrays (a base with
# thousands of marks, a long ZWJ chain, a run of flags, a long subject,
# nested and suspended steps, set tests under segmenting steps, ksets of
# a thousand words) under &codepoints, &graphemes and the word step;
# and user steps that are not segmentations each end in their run-time
# error, never a crash. The word step's classes are made by
# tests/wbclass.sh.
#
#   tests/steps.sh [size]      # size scales steps.gcn's inputs (default 1)
#
# Needs a built gcon ($GCON, else this checkout's bin/gcon).
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0
sh "$here/tests/wbclass.sh" "$tmp/wbclass.gcn" || exit 2
IPATH="$tmp $here/tests"
export IPATH

if "$gcon" run "$here/tests/wordbreak.gcn" <"$here/../deps/unicode/WordBreakTest.txt" >"$tmp/out" 2>&1; then
	echo "steps: words: $(tail -1 "$tmp/out")"
else
	cat "$tmp/out"
	echo "steps: words: FAIL"
	fail=1
fi

if "$gcon" run "$here/tests/steps.gcn" "${1:-1}" >"$tmp/out" 2>&1; then
	tail -1 "$tmp/out"
else
	cat "$tmp/out"
	echo "steps: FAIL"
	fail=1
fi

# A user's step that does not segment: NAME|BODY|ERROR, the step's body
# and the run-time error it must end in.
n=0
while IFS='|' read -r name body want; do
	n=$((n + 1))
	{
		echo "procedure bad(s, i)"
		echo "   $body"
		echo "end"
		echo "procedure main()"
		echo "   with bad do write(*\"abcdef\")"
		echo "end"
	} >"$tmp/$name.gcn"
	got=$("$gcon" run "$tmp/$name.gcn" 2>&1 | sed -n 's/^Run-time error \([0-9]*\)$/\1/p')
	if [ "$got" != "$want" ]; then
		echo "steps: a step that $name: run-time error ${got:-none}, want $want"
		fail=1
	fi
done <<'EOF'
goes back|return i|205
goes past the end|return *s + 5|205
fails|fail|205
is not an integer|return "x"|205
is zero|return 0|205
is huge|return 2^70|205
segments under itself|with bad do *s; return i + 1|301
EOF
echo "steps: $n steps that do not segment, each its error"
[ $fail = 0 ] || { echo "steps: FAIL"; exit 1; }
