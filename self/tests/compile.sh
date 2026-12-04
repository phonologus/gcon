#!/bin/sh
# Checks self/dis.gcn, gcon's compiler in Gcon, against the C compiler
# (gcon dis): the same listing, constants, globals and instructions, for
# every file of the Icon tree and of gcon's own that is a program alone
# (it links nothing and needs no preprocessing; lib/gcon's modules wait
# for the linker), and that the C compiles.
# Where the C rejects a program dis must too. Needs the reference clone
# (../icon, or ICON_SRC) and a built gcon ($GCON, else this checkout's
# bin/gcon). VERBOSE=1 shows each difference.
#
#   self/tests/compile.sh [FILE...]     (default: the corpus)
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "compile.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
IPATH="$here/self" "$gcon" build -o "$tmp/dis" "$here/self/dis.gcn" || exit 2
C=$tmp/oracle D=$tmp/dis
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
fail=0 nsame=0 nrej=0 nskip=0 ninstr=0
say() { fail=$((fail + 1)); echo "$*"; }
show() { [ "${VERBOSE:-}" ] && diff "$1" "$2" | head -8; }

if [ $# -gt 0 ]; then
	for f in "$@"; do echo "$f"; done >"$tmp/list"
else
	# Icon's tree and the oracle's .icn probes, presented as Gcon
	sh "$here/tools/asgcn.sh" "$root" "$tmp/corpus/icon"
	for d in pp sema compile; do sh "$here/tools/asgcn.sh" "$here/src/tests/$d" "$tmp/corpus/$d"; done
	{
		find "$tmp/corpus" -name '*.gcn'
		find "$here" -name '*.gcn' -not -path "$here/lib/gcon/*" -not -path '*/.git/*' \
			-not -path "$here/editors/zed/grammars/*"
	} | sort >"$tmp/list"
fi
while read -r f; do
	d=$(dirname "$f") b=$(basename "$f")
	if $C needspp "$f" $predef || grep -q '^[ 	]*link[ 	]' "$f"; then
		nskip=$((nskip + 1)); continue
	fi
	(cd "$d" && "$gcon" dis "$b") >"$tmp/c" 2>/dev/null; cs=$?
	# a program links lib/gcon/gcon.gcn, as gcon build links it
	set -- "$here/lib/gcon/gcon.gcn"
	(cd "$d" && "$D" "$b" "$@") >"$tmp/m" 2>"$tmp/me"; ms=$?
	if [ $ms = 3 ]; then nskip=$((nskip + 1)); continue; fi # links, after all
	if [ $cs != 0 ] || [ $ms != 0 ]; then
		if [ $cs != 0 ] && [ $ms != 0 ]; then nrej=$((nrej + 1))
		else say "VALIDITY ${f#$tmp/corpus/}: C $cs, dis $ms: $(head -1 "$tmp/me")"; fi
		continue
	fi
	if cmp -s "$tmp/c" "$tmp/m"; then
		nsame=$((nsame + 1)); ninstr=$((ninstr + $(grep -c '^  *[0-9][0-9]*  *[0-9][0-9]*  ' "$tmp/m")))
	else
		say "LISTING ${f#$tmp/corpus/}"; show "$tmp/c" "$tmp/m"
	fi
done <"$tmp/list"
echo "compile: $nsame programs identical ($ninstr instructions); $nrej rejected by both; $nskip skipped (link or preprocessing)"
echo "compile: $fail differences"
[ $fail = 0 ]
