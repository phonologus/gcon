#!/bin/sh
# Checks self/sema.gcn, Icon's name resolution in Gcon, against icont's
# own (icont -s -u's diagnostics, normalized by src/tests/oracle.c's
# semanorm), as src/tests/oracle.sh checks the C's: every file of the
# Icon tree as a program alone, then the programs of src/tests/sema
# (each file alone, each directory one program). A file that needs
# icont's preprocessor is given as icont -E makes it, its #line comments
# naming its lines. Programs sema cannot resolve alone (a link, or
# errors before resolution: its exit status 3) are not compared, but it
# must agree with the C (oracle sema) on which they are. Also checks
# that self/builtins.gcn is current. Needs the reference clone (../icon,
# or ICON_SRC) and a built gcon ($GCON, else this checkout's bin/gcon).
# VERBOSE=1 shows each difference.
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
root=${ICON_SRC:-$here/../icon}
gcon=${GCON:-$here/bin/gcon}
[ -f "$root/src/h/features.h" ] || { echo "sema.sh: no Icon tree at $root" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/oracle" "$here"/src/tests/oracle.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c "$here"/src/builtin.c "$here"/src/sema.c "$here"/src/prog.c \
	"$here"/src/compile.c "$here"/vm/src/gen_tables.c -I"$here"/vm/src || exit 2
icontok=$("$here/tools/icontok/build.sh" "$root") || exit 2
icont=$(dirname "$icontok")/../../bin/icont
IPATH="$here/self" "$gcon" build -o "$tmp/sema" "$here/self/sema.gcn" || exit 2
C=$tmp/oracle M=$tmp/sema
fail=0
say() { fail=$((fail + 1)); echo "$*"; }
show() { [ "${VERBOSE:-}" ] && diff "$1" "$2" | head -6; }

"$here/self/builtins.sh" "$tmp/builtins.gcn"
cmp -s "$tmp/builtins.gcn" "$here/self/builtins.gcn" || say "STALE self/builtins.gcn: run self/builtins.sh"

LPATH="$root/ipl/incl $root/ipl/gincl"
export LPATH
CLPATH="$LPATH $(dirname "$icont")/../lib"
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$root/src/h/features.h")
for s in $predef; do printf '$ifdef %s\n"%s"\n$endif\n' "$s" "$s"; done >"$tmp/probe.icn"
defined=$(cd "$tmp" && "$icont" -E probe.icn 2>/dev/null | sed -n 's/^"\(.*\)"$/\1/p')
# icont writes ucode into its working directory: it runs in a mirror.
mkdir -p "$tmp/mirror"
for m in "$root" "$here/src/tests"; do
	mkdir -p "$tmp/mirror$m"
	(cd "$m" && tar cf - --exclude .git --exclude '*.u1' --exclude '*.u2' .) | (cd "$tmp/mirror$m" && tar xf -)
done

# Gcon's built-in functions (src/builtin.inc, marked Gcon's), as icont's
# message for an undeclared one
sed -n 's/^\t{"\([A-Za-z]*\)", .*, true},$/: "\1": undeclared identifier,/p' "$here/src/builtin.inc" >"$tmp/gconbuiltins"
nsame=0 nd=0 nskip=0 k=0
semaone() { # dir, files...: one program
	d=$1; shift
	(cd "$tmp/mirror$d" && "$icont" -s -u -o "$tmp/x" "$@") >"$tmp/i" 2>&1
	$C semanorm <"$tmp/i" >"$tmp/in"
	(cd "$d" && LPATH=$CLPATH $C sema "$@" "$defined") >/dev/null 2>&1; cs=$?
	args= ms=
	for b in "$@"; do
		if $C needspp "$d/$b" $predef; then
			k=$((k + 1))
			(cd "$d" && "$icont" -E "$b") >"$tmp/pp$k.icn" 2>/dev/null || ms=3
			args="$args $b=$tmp/pp$k.icn"
		else
			args="$args $b"
		fi
	done
	if [ -z "$ms" ]; then
		(cd "$d" && $M $args) >"$tmp/m0" 2>/dev/null; ms=$?
		# Gcon's own rule, which Icon 9.5 lacks: a global declared in two
		# files; and Gcon's built-in functions are names, which icont finds
		# undeclared (as src/tests/oracle.sh)
		grep -v ": declared in two files, also in " "$tmp/m0" >"$tmp/m"
		grep -v -f "$tmp/gconbuiltins" "$tmp/in" >"$tmp/in2"; mv "$tmp/in2" "$tmp/in"
	fi
	if [ $cs = 3 ] || [ $ms = 3 ]; then
		[ $cs = $ms ] || say "COMPARABLE ${d#$root/}: $*: C $cs, sema $ms"
		nskip=$((nskip + 1)); return
	fi
	if cmp -s "$tmp/in" "$tmp/m"; then
		nsame=$((nsame + 1)); nd=$((nd + $(wc -l <"$tmp/m")))
	else
		say "SEMA ${d#$root/}: $*"; show "$tmp/in" "$tmp/m"
	fi
}
find "$root" -name '*.icn' -not -path '*/.git/*' | sort >"$tmp/list"
while read -r f; do
	semaone "$(dirname "$f")" "$(basename "$f")"
done <"$tmp/list"
for f in "$here"/src/tests/sema/*.icn; do semaone "$(dirname "$f")" "$(basename "$f")"; done
for d in "$here"/src/tests/sema/*/; do
	d=${d%/}
	(cd "$d" && ls *.icn) >"$tmp/progfiles"
	semaone "$d" $(cat "$tmp/progfiles")
done
echo "sema: $nsame programs identical ($nd diagnostics); $nskip not comparable (links, or errors before resolution)"
echo "sema: $fail differences"
[ $fail = 0 ]
