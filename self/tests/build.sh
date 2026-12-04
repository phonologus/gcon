#!/bin/sh
# Checks self/build.gcn, gcon's front end, compiler and encoder in Gcon,
# against gcon build: the same built program, byte for byte (its header
# naming the same gcon and gcon-vm, its build information the same),
# for every file of the Icon tree and of gcon's own that the C builds as
# a program, linked files and all; where the C rejects a program build
# must too. Needs the reference clone (../icon, or ICON_SRC) and a
# built gcon ($GCON, else this checkout's bin/gcon). VERBOSE=1 shows
# where each difference begins; TIMEOUT (seconds, default 120) limits
# each build; BUILD names a built build.gcn to use (a self-built one,
# self/tests/bootstrap.sh) instead of the C's build of it.
#
#   self/tests/build.sh [FILE...]     (default: the corpus)
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "build.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/vm/tests/timeout.c" || exit 2
if [ "${BUILD:-}" ]; then cp "$BUILD" "$tmp/build" || exit 2
else IPATH="$here/self" "$gcon" build -o "$tmp/build" "$here/self/build.gcn" || exit 2; fi
B=$tmp/build
fail=0 nsame=0 nrej=0 nbytes=0
say() { fail=$((fail + 1)); echo "$*"; }

if [ $# -gt 0 ]; then
	for f in "$@"; do echo "$f"; done >"$tmp/list"
else
	# Icon's tree and the oracle's .icn probes, presented as Gcon
	sh "$here/tools/asgcn.sh" "$root" "$tmp/corpus/icon"
	for d in pp sema compile; do sh "$here/tools/asgcn.sh" "$here/src/tests/$d" "$tmp/corpus/$d"; done
	{
		find "$tmp/corpus" -name '*.gcn'
		find "$here" -name '*.gcn' -not -path '*/.git/*' \
			-not -path "$here/editors/zed/grammars/*"
	} | sort >"$tmp/list"
fi
info=
while read -r f; do
	d=$(dirname "$f") b=$(basename "$f")
	rm -f "$tmp/c" "$tmp/m"
	(cd "$d" && "$gcon" build -o "$tmp/c" "$b") >/dev/null 2>&1; cs=$?
	if [ $cs = 0 ] && [ -z "$info" ]; then # the header's paths and the information, once
		gbin=$(sed -n "2s/^GCBIN='\(.*\)'$/\1/p" "$tmp/c")
		gvm=$(sed -n "3s/^GCVM='\(.*\)'$/\1/p" "$tmp/c")
		groot=$(dirname "$(dirname "$gvm")")
		info=$("$gcon" dis "$tmp/c" | sed -n 's/^info \(predefined\): /\1=/p')
		ver=$("$gcon" dis "$tmp/c" | sed -n 's/^info gcon: /gcon=/p')
	fi
	(cd "$d" && "$tmp/timeout" "${TIMEOUT:-120}" "$B" -root "${groot:-}" -gcon "${gbin:-}" -vm "${gvm:-}" -info "${ver:-}" -info "$info" -o "$tmp/m" "$b") \
		>/dev/null 2>"$tmp/me"; ms=$?
	if [ $ms -ge 128 ]; then say "KILLED ${f#$tmp/corpus/}: build ran past ${TIMEOUT:-120}s or crashed ($ms)"; continue; fi
	if [ $cs != 0 ] || [ $ms != 0 ]; then
		if [ $cs != 0 ] && [ $ms != 0 ]; then nrej=$((nrej + 1))
		else say "VALIDITY ${f#$tmp/corpus/}: C $cs, build $ms: $(head -1 "$tmp/me")"; fi
		continue
	fi
	if cmp -s "$tmp/c" "$tmp/m"; then
		nsame=$((nsame + 1)); nbytes=$((nbytes + $(wc -c <"$tmp/m")))
	else
		say "BYTES ${f#$tmp/corpus/}"; [ "${VERBOSE:-}" ] && cmp "$tmp/c" "$tmp/m"
	fi
done <"$tmp/list"
echo "build: $nsame programs identical ($nbytes bytes); $nrej rejected by both"
echo "build: $fail differences"
[ $fail = 0 ]
