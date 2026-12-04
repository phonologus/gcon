#!/bin/sh
# Checks ksets (vm/src/kset.c) on random ones (tests/ksets.icn): the
# algebra against the meaning of each operator on probe strings, and
# images: that every image, compiled, makes a kset with the same members
# on the probes and the same image (an image reads back, and is
# canonical). Needs a built gcon ($GCON, else this checkout's bin/gcon).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/../bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$gcon" build -o "$tmp/ksets" "$here/tests/ksets.icn"
fail=0
out=$("$tmp/ksets" algebra)
echo "ksets algebra: $out"
[ "$out" = "bad: 0" ] || fail=1
for seed in 1 2 3; do
	"$tmp/ksets" images "$seed" 500 >"$tmp/rt$seed.icn"
	"$gcon" build -o "$tmp/rt$seed" "$tmp/rt$seed.icn"
	"$tmp/rt$seed" >"$tmp/out$seed"
	echo "ksets images (seed $seed): $(tail -1 "$tmp/out$seed")"
	if [ "$(tail -1 "$tmp/out$seed")" != "bad: 0" ]; then
		head -20 "$tmp/out$seed"
		fail=1
	fi
done
[ $fail = 0 ] || { echo "ksets: FAIL"; exit 1; }
