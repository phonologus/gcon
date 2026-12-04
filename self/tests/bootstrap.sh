#!/bin/sh
# The self-hosting milestone: Gcon's front end, compiler and encoder in
# Gcon (self/build.gcn) build themselves. Stage 1: gcon build (the C)
# builds self/build.gcn. Stage 2: stage 1 builds every program of self/,
# each byte-identical with gcon build's. Stage 3: stage 2's build builds
# self/build.gcn again, the same bytes (the fixed point). With -corpus,
# stage 2's build then builds the whole corpus (self/tests/build.sh).
# Needs a built gcon ($GCON, else this checkout's bin/gcon).
#
#   self/tests/bootstrap.sh [-corpus]
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
gcon=${GCON:-$here/bin/gcon}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0
say() { fail=$((fail + 1)); echo "$*"; }
cd "$here" || exit 2

# stage 1, and the header and information the C writes, which the
# others are given
IPATH=self "$gcon" build -o "$tmp/c-build" self/build.gcn || exit 2
gbin=$(sed -n "2s/^GCBIN='\(.*\)'$/\1/p" "$tmp/c-build")
gvm=$(sed -n "3s/^GCVM='\(.*\)'$/\1/p" "$tmp/c-build")
groot=$(dirname "$(dirname "$gvm")")
info=$("$gcon" dis "$tmp/c-build" | sed -n 's/^info \(predefined\): /\1=/p')
ver=$("$gcon" dis "$tmp/c-build" | sed -n 's/^info gcon: /gcon=/p')
selfbuild() { # BUILDER OUT FILE
	IPATH=self "$1" -root "$groot" -gcon "$gbin" -vm "$gvm" -info "$ver" -info "$info" -o "$2" "$3"
}

# stage 2: every main of self/
n=0
for f in self/*.gcn; do
	grep -q '^procedure main' "$f" || continue
	m=$(basename "$f" .gcn)
	IPATH=self "$gcon" build -o "$tmp/c-$m" "$f" || { say "C cannot build $f"; continue; }
	if ! selfbuild "$tmp/c-build" "$tmp/s-$m" "$f"; then say "stage 2: $f not built"
	elif ! cmp -s "$tmp/c-$m" "$tmp/s-$m"; then say "stage 2: $f differs"
	else n=$((n + 1)); fi
done
echo "bootstrap: stage 2: $n programs of self/ byte-identical with gcon build"

# stage 3: the fixed point
if [ -f "$tmp/s-build" ]; then
	selfbuild "$tmp/s-build" "$tmp/s2-build" self/build.gcn &&
		cmp -s "$tmp/s-build" "$tmp/s2-build" &&
		echo "bootstrap: stage 3: build.gcn built by itself, the same $(wc -c <"$tmp/s-build" | tr -d ' ') bytes" ||
		say "stage 3: no fixed point"
fi

if [ "${1:-}" = -corpus ] && [ -f "$tmp/s-build" ]; then
	BUILD=$tmp/s-build sh self/tests/build.sh || fail=$((fail + 1))
fi
echo "bootstrap: $fail differences"
[ $fail = 0 ]
