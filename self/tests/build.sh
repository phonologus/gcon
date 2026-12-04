#!/bin/sh
# Checks self/build.icn, gcon's compiler and encoder in Gcon, against
# gcon build: the same built program, byte for byte (its header naming
# the same gcon and gcon-vm, its build information the same), for every
# file of the Icon tree and of gcon's own that is a program alone (it
# links nothing and needs no preprocessing; lib/gcon's modules wait for
# the linker), and that the C builds. Where the C rejects a program
# build must too. Needs the reference clone (../icon, or ICON_SRC) and a
# built gcon ($GCON, else this checkout's bin/gcon). VERBOSE=1 shows
# where each difference begins.
#
#   self/tests/build.sh [FILE...]     (default: the corpus)
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "build.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
IPATH="$here/self" "$gcon" build -o "$tmp/build" "$here/self/build.icn" || exit 2
C=$tmp/oracle B=$tmp/build
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
fail=0 nsame=0 nrej=0 nskip=0 nbytes=0
say() { fail=$((fail + 1)); echo "$*"; }

if [ $# -gt 0 ]; then
	for f in "$@"; do echo "$f"; done >"$tmp/list"
else
	{
		find "$root" -name '*.icn' -not -path '*/.git/*'
		find "$here" -name '*.icn' -not -path "$here/lib/ipl/*" -not -path "$here/lib/gcon/*" \
			-not -path '*/.git/*' -not -path "$here/editors/zed/grammars/*"
	} | sort >"$tmp/list"
fi
info=
while read -r f; do
	d=$(dirname "$f") b=$(basename "$f")
	if $C needspp "$f" $predef || grep -q '^[ 	]*link[ 	]' "$f"; then
		nskip=$((nskip + 1)); continue
	fi
	rm -f "$tmp/c" "$tmp/m"
	(cd "$d" && "$gcon" build -o "$tmp/c" "$b") >/dev/null 2>&1; cs=$?
	if [ $cs = 0 ] && [ -z "$info" ]; then # the header's paths and the information, once
		gbin=$(sed -n "2s/^GCBIN='\(.*\)'$/\1/p" "$tmp/c")
		gvm=$(sed -n "3s/^GCVM='\(.*\)'$/\1/p" "$tmp/c")
		info=$("$gcon" dis "$tmp/c" | sed -n 's/^info \([^:]*\): /\1=/p')
	fi
	(cd "$d" && "$B" -gcon "${gbin:-}" -vm "${gvm:-}" -info "$info" -o "$tmp/m" "$b") \
		>/dev/null 2>"$tmp/me"; ms=$?
	if [ $ms = 3 ]; then nskip=$((nskip + 1)); continue; fi # links, after all
	if [ $cs != 0 ] || [ $ms != 0 ]; then
		if [ $cs != 0 ] && [ $ms != 0 ]; then nrej=$((nrej + 1))
		else say "VALIDITY ${f#$root/}: C $cs, build $ms: $(head -1 "$tmp/me")"; fi
		continue
	fi
	if cmp -s "$tmp/c" "$tmp/m"; then
		nsame=$((nsame + 1)); nbytes=$((nbytes + $(wc -c <"$tmp/m")))
	else
		say "BYTES ${f#$root/}"; [ "${VERBOSE:-}" ] && cmp "$tmp/c" "$tmp/m"
	fi
done <"$tmp/list"
echo "build: $nsame programs identical ($nbytes bytes); $nrej rejected by both; $nskip skipped (link or preprocessing)"
echo "build: $fail differences"
[ $fail = 0 ]
