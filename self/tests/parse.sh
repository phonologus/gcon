#!/bin/sh
# Checks self/parse.gcn, Icon's grammar in Gcon, against icont's own
# parser (tools/icontok -t) over the corpus and mutants, as
# src/tests/oracle.sh checks the C parser: the same trees for every
# procedure, positions dropped where #line directives rename lines;
# a file one rejects the other must reject, except that a file icont
# rejects only for errors that are not syntax (redeclarations, unknown
# keywords) is skipped. Then gcon's own sources, whose syntax icont
# does not know, against the C parser (src/tests/oracle.c). Needs the
# reference clone (../icon, or ICON_SRC) and a built gcon ($GCON, else
# this checkout's bin/gcon). VERBOSE=1 shows each difference.
#
#   self/tests/parse.sh [MUTANTS]     (default 300)
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
mutants=${1:-300}
[ -f "$root/src/h/features.h" ] || { echo "parse.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
icontok=$("$here/tools/icontok/build.sh" "$root") || exit 2
icont=$(dirname "$icontok")/../../bin/icont
IPATH="$here/self" "$gcon" build -o "$tmp/parse" "$here/self/parse.gcn" || exit 2
C=$tmp/oracle P=$tmp/parse
LPATH="$root/ipl/incl $root/ipl/gincl"
export LPATH
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
show() { [ "${VERBOSE:-}" ] && diff "$1" "$2" | head -6; }
semantic() { grep -v -e 'inconsistent redeclaration' -e 'redeclared identifier' \
	-e 'invalid keyword' "$1" | grep -q . && return 1; grep -q . "$1"; }
fail=0
say() { fail=$((fail + 1)); echo "$*"; }

# prepare FILE: sets src (the file to compare), lined (#line inside);
# false if icont cannot preprocess it.
prepare() {
	src=$1 lined=
	if $C needspp "$1" $predef; then
		(cd "$(dirname "$1")" && "$icont" -E "$(basename "$1")") >"$tmp/pp.gcn" 2>/dev/null || return 1
		src=$tmp/pp.gcn
	fi
	$C linedirs "$src" && lined=1
	return 0
}

# compare DIR LABEL: src's trees, icont's (run in DIR) against parse's
compare() {
	(cd "$1" && "$icontok" -t "$src") >"$tmp/i" 2>"$tmp/ie"; iok=$?
	"$P" "$src" >"$tmp/m" 2>"$tmp/me"; mok=$?
	if [ $iok != 0 ] && [ $mok != 0 ]; then nrej=$((nrej + 1)); return; fi
	if [ $iok != 0 ] && semantic "$tmp/ie"; then nsem=$((nsem + 1)); return; fi
	if [ $iok != 0 ]; then say "ACCEPTS $2: icont: $(head -1 "$tmp/ie")"; return; fi
	if [ $mok != 0 ]; then say "REJECTS $2: parse: $(head -1 "$tmp/me")"; return; fi
	if [ "$lined" ]; then
		$C strip trees <"$tmp/i" >"$tmp/i2"; mv "$tmp/i2" "$tmp/i"
		$C strip trees <"$tmp/m" >"$tmp/m2"; mv "$tmp/m2" "$tmp/m"
	fi
	if cmp -s "$tmp/i" "$tmp/m"; then
		ntree=$((ntree + 1)); nproc=$((nproc + $(wc -l <"$tmp/m")))
	else
		say "TREES $2"; show "$tmp/i" "$tmp/m"
	fi
}

find "$root" -name '*.icn' -not -path '*/.git/*' | sort >"$tmp/list"
ntree=0 nproc=0 nrej=0 nsem=0 nprep=0
while read -r f; do
	prepare "$f" || { nprep=$((nprep + 1)); continue; }
	compare "$(dirname "$f")" "${f#$root/}"
done <"$tmp/list"
echo "parse: trees identical in $ntree files ($nproc procedures); $nrej rejected by both; $nsem with only non-syntax errors; $nprep not preprocessable"

# Mutants, as oracle.sh makes them (a token deleted, duplicated or
# swapped), which reach the grammar's errors that the corpus does not.
n=$(wc -l <"$tmp/list")
ntree=0 nproc=0 nrej=0 nsem=0 k=0 made=0
while [ $made -lt "$mutants" ] && [ $k -lt $((mutants * 4)) ]; do
	k=$((k + 1))
	f=$(sed -n "$(( (k * 7919) % n + 1 ))p" "$tmp/list")
	prepare "$f" || continue
	$C mutate $k "$src" >"$tmp/mut.icn" 2>"$tmp/what" || continue
	made=$((made + 1))
	src=$tmp/mut.icn
	compare "$(dirname "$f")" "${f#$root/}, $(cat "$tmp/what")"
done
echo "parse: mutants: $made made; trees identical in $ntree; $nrej rejected by both; $nsem with only non-syntax errors"

# Gcon's own sources (all of gcon's tree but the IPL's copy), against
# the C parser, unpreprocessed.
gsame=0 gboth=0
find "$here" \( -name '*.icn' -o -name '*.gcn' \) -not -path "$here/lib/ipl/*" -not -path "*/.git/*" -not -path "$here/editors/zed/grammars/*" | sort >"$tmp/glist"
while read -r f; do
	$C trees "$f" >"$tmp/c" 2>/dev/null; cok=$?
	"$P" "$f" >"$tmp/m" 2>/dev/null; mok=$?
	if $C linedirs "$f"; then # #line renames lines for self, not the C
		$C strip trees <"$tmp/c" >"$tmp/c2"; mv "$tmp/c2" "$tmp/c"
		$C strip trees <"$tmp/m" >"$tmp/m2"; mv "$tmp/m2" "$tmp/m"
	fi
	if [ $cok != 0 ] || [ $mok != 0 ]; then
		if [ $cok != 0 ] && [ $mok != 0 ]; then gboth=$((gboth + 1))
		else say "VALIDITY ${f#$here/}: C $cok, parse $mok"; fi
	elif cmp -s "$tmp/c" "$tmp/m"; then gsame=$((gsame + 1))
	else say "TREES ${f#$here/}"; show "$tmp/c" "$tmp/m"
	fi
done <"$tmp/glist"
echo "parse: gcon's sources: trees identical in $gsame files; $gboth rejected by both"
echo "parse: $fail differences"
[ $fail = 0 ]
