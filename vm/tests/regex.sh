#!/bin/sh
# Checks lib/gcon/regex.gcn: tests/regex/steps.gcn, its errors, groups and
# characters under each step, against steps.std (recorded, and read);
# brute.gcn, random expressions on random texts against the definition,
# under each step, forward, back and in a scan; and where plan9port's sam
# is ($PLAN9/bin/sam, or 9's on the PATH), sam.gcn, more of them by sam -d,
# its groups too. Seeds are fixed. sam is not followed where it is wrong:
# its lists overflow on some small expressions, and it may lose the longest
# match (regex.gcn, _add; other seeds show it). Needs a built gcon ($GCON,
# else this checkout's bin/gcon). -record writes steps.std.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
gcon=${GCON:-$here/../../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0
for p in steps brute sam; do
	"$gcon" build -o "$tmp/$p" "$here/regex/$p.gcn"
done
"$tmp/steps" >"$tmp/steps.out" 2>&1 || fail=1
if [ "${1:-}" = -record ]; then
	cp "$tmp/steps.out" "$here/regex/steps.std"
fi
diff "$here/regex/steps.std" "$tmp/steps.out" || { echo "regex: steps: FAIL"; fail=1; }
for seed in 1 2 3; do
	"$tmp/brute" $seed 3000 >"$tmp/out" 2>&1 || fail=1
	grep -q ', all as defined$' "$tmp/out" || { echo "regex: brute $seed: FAIL"; tail -5 "$tmp/out"; fail=1; }
done
sam=${PLAN9:-$(9 sh -c 'echo $PLAN9' 2>/dev/null || true)}/bin/sam
if [ -x "$sam" ]; then
	for seed in 1 4 5 7; do
		"$tmp/sam" $seed 2500 "$tmp/s"
		(cd "$tmp" && "$sam" -d <s.in >s.sam 2>&1) || true
		LC_ALL=C awk -f "$here/regex/sam.awk" "$tmp/s.sam" "$tmp/s.our" || fail=1
	done
	with=" and sam"
else
	with=" (no sam: not compared with it)"
fi
[ $fail = 0 ] || { echo "regex: FAIL"; exit 1; }
echo "regex: pass, by the definition$with"
