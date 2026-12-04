#!/bin/sh
# Checks self/lex.gcn, Icon's lexer in Gcon, against icont's own token
# stream (tools/icontok) over the corpus, as src/tests/oracle.sh checks
# the C lexer: each file preprocessed by icont where it needs it, ";"
# and end of file at line 0, lines dropped where #line directives
# rename them; a file one rejects the other must reject. Needs the
# reference clone (../icon, or ICON_SRC) and a built gcon ($GCON, else
# this checkout's bin/gcon). VERBOSE=1 shows each difference.
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "lex.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
icontok=$("$here/tools/icontok/build.sh" "$root") || exit 2
icont=$(dirname "$icontok")/../../bin/icont
IPATH="$here/self" "$gcon" build -o "$tmp/lex" "$here/self/lex.gcn" || exit 2
C=$tmp/oracle
LPATH="$root/ipl/incl $root/ipl/gincl"
export LPATH
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
semis() { awk -F'\t' 'BEGIN { OFS = "\t" } $1 == ";" || $1 == "end-of-file" { $2 = 0 } { print }'; }
show() { [ "${VERBOSE:-}" ] && diff "$1" "$2" | head -6; }
same=0 both=0 npp=0 nprep=0 fail=0
find "$root" -name '*.icn' -not -path '*/.git/*' | sort >"$tmp/list"
while read -r f; do
	src=$f lined=
	if $C needspp "$f" $predef; then
		(cd "$(dirname "$f")" && "$icont" -E "$(basename "$f")") >"$tmp/pp.gcn" 2>/dev/null ||
			{ nprep=$((nprep + 1)); continue; }
		src=$tmp/pp.gcn npp=$((npp + 1))
	fi
	$C linedirs "$src" && lined=1
	(cd "$(dirname "$f")" && "$icontok" "$src") 2>/dev/null | semis >"$tmp/i"; iok=$(test -s "$tmp/i" && (cd "$(dirname "$f")" && "$icontok" "$src") >/dev/null 2>&1; echo $?)
	"$tmp/lex" "$src" >"$tmp/m" 2>/dev/null; mok=$?
	if [ "$iok" != 0 ] || [ $mok != 0 ]; then
		if [ "$iok" != 0 ] && [ $mok != 0 ]; then both=$((both + 1)); continue; fi
		fail=$((fail + 1)); echo "LEXICAL ${f#$root/}: icont $iok, lex $mok"; continue
	fi
	if [ "$lined" ]; then
		$C strip tokens <"$tmp/i" >"$tmp/i2"; mv "$tmp/i2" "$tmp/i"
		$C strip tokens <"$tmp/m" >"$tmp/m2"; mv "$tmp/m2" "$tmp/m"
	fi
	if cmp -s "$tmp/i" "$tmp/m"; then same=$((same + 1)); else
		fail=$((fail + 1)); echo "TOKENS ${f#$root/}"; show "$tmp/i" "$tmp/m"
	fi
done <"$tmp/list"
echo "lex: tokens identical in $same files ($npp preprocessed); $both rejected by both; $nprep not preprocessable; $fail differences"

# Mutants, as oracle.sh makes them (a token deleted, duplicated or
# swapped), which reach the lexer's errors that the corpus does not.
n=$(wc -l <"$tmp/list") k=0 made=0 msame=0 mboth=0
while [ $made -lt "${MUTANTS:-300}" ] && [ $k -lt 1200 ]; do
	k=$((k + 1))
	f=$(sed -n "$(( (k * 7919) % n + 1 ))p" "$tmp/list")
	$C needspp "$f" $predef && continue
	$C linedirs "$f" && continue
	$C mutate $k "$f" >"$tmp/mut.icn" 2>/dev/null || continue
	made=$((made + 1))
	(cd "$(dirname "$f")" && "$icontok" "$tmp/mut.icn") >"$tmp/i0" 2>/dev/null; iok=$?
	semis <"$tmp/i0" >"$tmp/i"
	"$tmp/lex" "$tmp/mut.icn" >"$tmp/m" 2>/dev/null; mok=$?
	if [ $iok != 0 ] && [ $mok != 0 ]; then mboth=$((mboth + 1))
	elif [ $iok != 0 ] || [ $mok != 0 ]; then fail=$((fail + 1)); echo "LEXICAL mutant $k of ${f#$root/}: icont $iok, lex $mok"
	elif cmp -s "$tmp/i" "$tmp/m"; then msame=$((msame + 1))
	else fail=$((fail + 1)); echo "TOKENS mutant $k of ${f#$root/}"; show "$tmp/i" "$tmp/m"
	fi
done
echo "lex: mutants: $made made; tokens identical in $msame; $mboth rejected by both"

# Hand-made cases (self/tests/lex), each against gcon's C lexer, which
# oracle.sh proves icont's, unpreprocessed: directive lines, digraphs,
# continued literals, and each lexical error.
hsame=0
for f in "$here"/self/tests/lex/*.icn "$here"/self/tests/lex/*.gcn; do
	$C tokens "$f" >"$tmp/c" 2>/dev/null; cok=$?
	"$tmp/lex" "$f" >"$tmp/m" 2>/dev/null; mok=$?
	if $C linedirs "$f"; then # #line renames lines for self, not the C
		$C strip tokens <"$tmp/c" >"$tmp/c2"; mv "$tmp/c2" "$tmp/c"
		$C strip tokens <"$tmp/m" >"$tmp/m2"; mv "$tmp/m2" "$tmp/m"
	fi
	if [ $cok != 0 ] || [ $mok != 0 ]; then
		if [ $cok != 0 ] && [ $mok != 0 ]; then hsame=$((hsame + 1))
		else fail=$((fail + 1)); echo "LEXICAL $(basename "$f"): C $cok, lex $mok"; fi
	elif cmp -s "$tmp/c" "$tmp/m"; then hsame=$((hsame + 1))
	else fail=$((fail + 1)); echo "TOKENS $(basename "$f")"; show "$tmp/c" "$tmp/m"
	fi
done
echo "lex: $hsame hand-made cases agree; $fail differences in all"

# Gcon's own sources (all of gcon's tree but the IPL's copy), whose
# tokens icont does not know: against the C lexer, unpreprocessed.
gsame=0 gboth=0
find "$here" \( -name '*.icn' -o -name '*.gcn' \) -not -path "$here/lib/ipl/*" -not -path "*/.git/*" -not -path "$here/editors/zed/grammars/*" | sort >"$tmp/glist"
while read -r f; do
	$C tokens "$f" >"$tmp/c" 2>/dev/null; cok=$?
	"$tmp/lex" "$f" >"$tmp/m" 2>/dev/null; mok=$?
	if $C linedirs "$f"; then # #line renames lines for self, not the C
		$C strip tokens <"$tmp/c" >"$tmp/c2"; mv "$tmp/c2" "$tmp/c"
		$C strip tokens <"$tmp/m" >"$tmp/m2"; mv "$tmp/m2" "$tmp/m"
	fi
	if [ $cok != 0 ] || [ $mok != 0 ]; then
		if [ $cok != 0 ] && [ $mok != 0 ]; then gboth=$((gboth + 1))
		else fail=$((fail + 1)); echo "LEXICAL ${f#$here/}: C $cok, lex $mok"; fi
	elif cmp -s "$tmp/c" "$tmp/m"; then gsame=$((gsame + 1))
	else fail=$((fail + 1)); echo "TOKENS ${f#$here/}"; show "$tmp/c" "$tmp/m"
	fi
done <"$tmp/glist"
echo "lex: gcon's sources: tokens identical in $gsame files; $gboth rejected by both; $fail differences in all"
[ $fail = 0 ]
