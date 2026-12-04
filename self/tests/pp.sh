#!/bin/sh
# Checks self/pp.gcn, Icon's preprocessor in Gcon, against the C's
# (src/tests/oracle.c's "oracle pp"): the same lines from the same files
# and lines, the same errors and exit status, for every file of the Icon
# tree and of gcon's own, with the predefined symbols of Icon's
# features.h and $include searching the IPL's incl and gincl. Needs the
# reference clone (../icon, or ICON_SRC) and a built gcon ($GCON, else
# this checkout's bin/gcon). VERBOSE=1 shows each difference.
#
#   self/tests/pp.sh [FILE...]     (default: the corpus)
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "pp.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
IPATH="$here/self" "$gcon" build -o "$tmp/pp" "$here/self/pp.gcn" || exit 2
C=$tmp/oracle P=$tmp/pp
LPATH="$root/ipl/incl $root/ipl/gincl"
export LPATH
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
fail=0 nsame=0 nerr=0 nlines=0
say() { fail=$((fail + 1)); echo "$*"; }
if [ $# -gt 0 ]; then
	for f in "$@"; do echo "$f"; done >"$tmp/list"
else
	{
		find "$root" -name '*.icn' -not -path '*/.git/*'
		find "$here" \( -name '*.icn' -o -name '*.gcn' \) -not -path '*/.git/*' -not -path "$here/editors/zed/grammars/*"
	} | sort >"$tmp/list"
fi
while read -r f; do
	d=$(dirname "$f") b=$(basename "$f")
	(cd "$d" && $C pp "$b" $predef) >"$tmp/c" 2>"$tmp/ce"; cs=$?
	(cd "$d" && $P "$b" $predef) >"$tmp/m" 2>"$tmp/me"; ms=$?
	if [ $cs = $ms ] && cmp -s "$tmp/c" "$tmp/m" && cmp -s "$tmp/ce" "$tmp/me"; then
		nsame=$((nsame + 1)); nlines=$((nlines + $(wc -l <"$tmp/m")))
		[ $cs = 0 ] || nerr=$((nerr + 1))
	else
		say "PP ${f#$root/}: C $cs, pp $ms"
		[ "${VERBOSE:-}" ] && { diff "$tmp/c" "$tmp/m"; diff "$tmp/ce" "$tmp/me"; } | head -8
	fi
done <"$tmp/list"
echo "pp: $nsame files identical ($nlines lines; $nerr with errors)"
echo "pp: $fail differences"
[ $fail = 0 ]
