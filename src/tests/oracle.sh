#!/bin/sh
# The C front end against icont's own, the authority on Icon's syntax
# (design/design.md, "Two oracles"): for every .icn file of the Icon tree
# beside the checkout (../icon, or $ICON_SRC), the C (src/tests/oracle.c,
# built with the address and undefined-behaviour sanitizers) and icont's
# lexer and parser (tools/icontok, linked from a scratch build of that
# tree) must agree on the token stream, on whether the file is valid,
# and on the tree of every procedure. Then mutants (a token deleted,
# duplicated or swapped) must agree the same way. Last, the
# preprocessor: for every file of the Icon tree and the edge cases in
# src/tests/pp, the C's output and "icont -E"'s must have the same lines
# that are not blank, each from the same file and line (icont's from its
# #line markers), and the same errors. And name resolution: for every
# file of the Icon tree that stands alone (no link) and translates, and
# the programs in src/tests/sema (each file alone, each directory one
# program), the C's diagnostics must be icont -u's: its translator's
# redeclarations and invalid keywords, with their lines, and its
# linker's redeclarations across files and undeclared identifiers in
# the procedures it keeps. Last, the compiler's errors: for the files of
# src/tests/compile/err-*.icn, the C's must be icont -c's.
#
#   src/tests/oracle.sh [MUTANTS]     (default 300)
#
# Files that use the preprocessor (a directive, or a symbol icont
# predefines) are compared on their "icont -E" expansion; where that has
# #line comments, line numbers and positions are not compared. Files
# icont rejects only for errors that are not syntax (redeclarations,
# unknown keywords) are skipped. VERBOSE=1 shows each difference.
set -u
# gcon exits without freeing what it built, as icont does: no leak checks
# (ASan makes them on Linux, by default)
export ASAN_OPTIONS=detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
[ -f "$root/src/h/features.h" ] || { echo "oracle.sh: no Icon tree at $root" >&2; exit 2; }
mutants=${1:-300}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
$CC -std=c11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
	-o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c "$here"/src/token.c \
	"$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c "$here"/src/ipp.c \
	"$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c "$here"/src/compile.c \
	"$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
icontok=$("$here/tools/icontok/build.sh" "$root") || exit 2
icont=$(dirname "$icontok")/../../bin/icont
[ -x "$icont" ] || { echo "oracle.sh: no icont beside $icontok" >&2; exit 2; }
C=$tmp/oracle
LPATH="$root/ipl/incl $root/ipl/gincl"
export LPATH
# icont writes ucode (.u1, .u2) into its working directory, so it runs
# translations and links in a mirror of each source directory here:
# the Icon tree is read-only, and gcon's own tests stay clean.
mkdir -p "$tmp/mirror"
for m in "$root" "$here/src/tests"; do
	mkdir -p "$tmp/mirror$m"
	(cd "$m" && tar cf - --exclude .git --exclude '*.u1' --exclude '*.u2' .) | (cd "$tmp/mirror$m" && tar xf -)
done
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")

fail=0
say() { fail=$((fail + 1)); echo "$*"; }
show() { [ "${VERBOSE:-}" ] && diff "$1" "$2" | head -6; }
semantic() { grep -v -e 'inconsistent redeclaration' -e 'redeclared identifier' \
	-e 'invalid keyword' "$1" | grep -q . && return 1; grep -q . "$1"; }
# icont's lines for ";" and end of file are idiosyncratic: not compared.
semis() { awk -F'\t' 'BEGIN { OFS = "\t" } $1 == ";" || $1 == "end-of-file" { $2 = 0 } { print }'; }

# prepare FILE: sets src (the file to compare), lined (#line inside);
# false if icont cannot preprocess it.
prepare() {
	src=$1 lined=
	if $C needspp "$1" $predef; then
		(cd "$(dirname "$1")" && "$icont" -E "$(basename "$1")") >"$tmp/pp.icn" 2>/dev/null || return 1
		src=$tmp/pp.icn
		npp=$((npp + 1))
	fi
	$C linedirs "$src" && lined=1
	return 0
}

# compare FILE LABEL: tokens, then validity and trees
compare() {
	(cd "$(dirname "$1")" && "$icontok" "$src") >"$tmp/it0" 2>/dev/null; iok=$?
	semis <"$tmp/it0" >"$tmp/it"
	$C tokens "$src" >"$tmp/ct" 2>/dev/null; cok=$?
	if [ $iok = 0 ] && [ $cok = 0 ]; then
		if [ "$lined" ]; then
			$C strip tokens <"$tmp/it" >"$tmp/it2"; mv "$tmp/it2" "$tmp/it"
			$C strip tokens <"$tmp/ct" >"$tmp/ct2"; mv "$tmp/ct2" "$tmp/ct"
		fi
		if cmp -s "$tmp/it" "$tmp/ct"; then ntok=$((ntok + 1)); else say "TOKENS $2"; show "$tmp/it" "$tmp/ct"; fi
	elif [ $iok != $cok ]; then
		say "LEXICAL $2: icont $iok, C $cok"
	fi

	(cd "$(dirname "$1")" && "$icontok" -t "$src") >"$tmp/i" 2>"$tmp/ie"; iok=$?
	$C trees "$src" >"$tmp/c" 2>"$tmp/ce"; cok=$?
	if [ $iok != 0 ] && [ $cok != 0 ]; then
		nrej=$((nrej + 1)); return
	fi
	if [ $iok != 0 ] && semantic "$tmp/ie"; then
		nsem=$((nsem + 1)); return
	fi
	if [ $iok != 0 ]; then
		say "ACCEPTS $2: icont: $(head -1 "$tmp/ie")"; return
	fi
	if [ $cok != 0 ]; then
		say "REJECTS $2: C: $(head -1 "$tmp/ce")"; return
	fi
	if [ "$lined" ]; then
		$C strip trees <"$tmp/i" >"$tmp/i2"; mv "$tmp/i2" "$tmp/i"
		$C strip trees <"$tmp/c" >"$tmp/c2"; mv "$tmp/c2" "$tmp/c"
	fi
	if cmp -s "$tmp/i" "$tmp/c"; then
		ntree=$((ntree + 1)); nproc=$((nproc + $(wc -l <"$tmp/c")))
	else
		say "TREES $2"; show "$tmp/i" "$tmp/c"
	fi
}

find "$root" -name '*.icn' -not -path '*/.git/*' | sort >"$tmp/list"
ntok=0 ntree=0 nproc=0 nrej=0 nsem=0 npp=0 nprep=0
while read -r f; do
	prepare "$f" || { nprep=$((nprep + 1)); continue; }
	compare "$f" "${f#$root/}"
done <"$tmp/list"
echo "corpus: tokens identical in $ntok files ($npp preprocessed); trees identical in $ntree files ($nproc procedures); $nrej rejected by both; $nsem with only non-syntax errors; $nprep not preprocessable"

# Mutants: the k-th takes file (k * 7919) mod n of the corpus, seed k.
n=$(wc -l <"$tmp/list")
ntok=0 ntree=0 nproc=0 nrej=0 nsem=0 npp=0 nprep=0 k=0 made=0
while [ $made -lt "$mutants" ] && [ $k -lt $((mutants * 4)) ]; do
	k=$((k + 1))
	f=$(sed -n "$(( (k * 7919) % n + 1 ))p" "$tmp/list")
	prepare "$f" || continue
	$C mutate $k "$src" >"$tmp/m.icn" 2>"$tmp/what" || continue
	made=$((made + 1))
	src=$tmp/m.icn
	compare "$f" "${f#$root/}, $(cat "$tmp/what")"
done
echo "mutants: $made made; trees identical in $ntree; $nrej rejected by both; $nsem with only non-syntax errors"

# The preprocessor. icont searches LPATH, then its own lib directory;
# of the symbols of features.h it defines those its build has: ask it.
CLPATH="$LPATH $(dirname "$icont")/../lib"
# (Quoted, so that the names are not themselves expanded.)
for s in $predef; do printf '$ifdef %s\n"%s"\n$endif\n' "$s" "$s"; done >"$tmp/probe.icn"
defined=$(cd "$tmp" && "$icont" -E probe.icn 2>/dev/null | sed -n 's/^"\(.*\)"$/\1/p')
{ cat "$tmp/list"; ls "$here"/src/tests/pp/*.icn; } >"$tmp/pplist"
npp=0 nerr=0 nlines=0
while read -r f; do
	d=$(dirname "$f") b=$(basename "$f")
	(cd "$d" && "$icont" -E "$b") >"$tmp/i" 2>"$tmp/ie"
	(cd "$d" && LPATH=$CLPATH $C pp "$b" $defined) >"$tmp/c" 2>"$tmp/ce"
	$C ppnorm <"$tmp/i" >"$tmp/in"
	grep '^File ' "$tmp/ie" >"$tmp/ie2"
	if ! cmp -s "$tmp/in" "$tmp/c"; then
		say "PP TEXT ${f#$root/}"; show "$tmp/in" "$tmp/c"
	elif ! cmp -s "$tmp/ie2" "$tmp/ce"; then
		say "PP ERRORS ${f#$root/}"; show "$tmp/ie2" "$tmp/ce"
	else
		npp=$((npp + 1)); nlines=$((nlines + $(wc -l <"$tmp/c")))
		[ -s "$tmp/ce" ] && nerr=$((nerr + $(wc -l <"$tmp/ce")))
	fi
done <"$tmp/pplist"
echo "preprocessor: $npp files identical ($nlines lines with their positions, $nerr errors)"
# Name resolution
semaone() { # dir, files...: one program
	d=$1; shift
	(cd "$tmp/mirror$d" && "$icont" -s -u -o "$tmp/x" "$@") >"$tmp/i" 2>&1
	$C semanorm <"$tmp/i" >"$tmp/in"
	(cd "$d" && LPATH=$CLPATH $C sema "$@" "$defined") >"$tmp/c0" 2>&1; cs=$?
	# Gcon's own rule, which Icon 9.5 lacks: a global declared in two files
	grep -v ": declared in two files, also in " "$tmp/c0" >"$tmp/c"
	# and Gcon's built-in functions are names, which icont finds undeclared
	grep -v -f "$tmp/gconbuiltins" "$tmp/in" >"$tmp/in2"; mv "$tmp/in2" "$tmp/in"
	[ $cs = 3 ] && { nsskip=$((nsskip + 1)); return; }
	if cmp -s "$tmp/in" "$tmp/c"; then
		nsema=$((nsema + 1)); nsd=$((nsd + $(wc -l <"$tmp/c")))
	else
		say "SEMA ${d#$root/}: $*"; show "$tmp/in" "$tmp/c"
	fi
}
# Gcon's built-in functions (src/builtin.inc, marked Gcon's), as icont's
# message for an undeclared one
sed -n 's/^\t{"\([A-Za-z]*\)", .*, true},$/: "\1": undeclared identifier,/p' "$here/src/builtin.inc" >"$tmp/gconbuiltins"
nsema=0 nsd=0 nsskip=0
while read -r f; do
	semaone "$(dirname "$f")" "$(basename "$f")"
done <"$tmp/list"
for f in "$here"/src/tests/sema/*.icn; do semaone "$(dirname "$f")" "$(basename "$f")"; done
for d in "$here"/src/tests/sema/*/; do (cd "$d" && ls *.icn) >"$tmp/progfiles"; semaone "$d" $(cat "$tmp/progfiles"); done
echo "name resolution: $nsema programs identical ($nsd diagnostics); $nsskip not comparable (links, or errors before resolution)"

# The compiler's errors
ncerr=0
for f in "$here"/src/tests/compile/err-*.icn; do
	(cd "$tmp/mirror$(dirname "$f")" && "$icont" -s -c "$(basename "$f")") 2>&1 | grep '^File ' >"$tmp/ie"
	(cd "$(dirname "$f")" && LPATH=$CLPATH $C build "$(basename "$f")" "$defined") | grep '^File ' >"$tmp/ce"
	if cmp -s "$tmp/ie" "$tmp/ce"; then ncerr=$((ncerr + 1)); else say "COMPILE ERRORS ${f#$here/}"; show "$tmp/ie" "$tmp/ce"; fi
done
echo "compiler errors: $ncerr files identical"

[ $fail -eq 0 ] && echo "oracle: no differences" || echo "oracle: $fail differences"
[ $fail -eq 0 ]
