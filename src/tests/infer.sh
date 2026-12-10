#!/bin/sh
# infer.sh: step 1 of infer (design/design.md, "Proposed (Sean,
# 2026-12-10): `infer`"): src/infer.c's ast_sem properties of every
# expression against Jcon's own (its translator's -pretty JSON, read by
# src/tests/jconsem.awk), file by file, over the IPL's procs, progs,
# gprocs and gprogs.
#
#   src/tests/infer.sh [-v] [FILE.icn ...]
#
# -v shows each difference. With files, only those (paths into the Icon
# tree, or anywhere). Needs Jcon ($JCON, else ../jcon beside gcon;
# read-only: its translator is built here, in a copy) and Arizona's
# icont ($ICONBIN, else tools/iconx/build.sh). Exit status 1 if any
# expression differs.
here=$(cd "$(dirname "$0")/../.." && pwd)
root=$(cd "$here/../icon" && pwd) || exit 2
jcon=${JCON:-$here/../jcon}
[ -d "$jcon/tran" ] || { echo "infer.sh: no Jcon at $jcon (set JCON)" >&2; exit 2; }
verbose=
[ "${1:-}" = -v ] && { verbose=1; shift; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
$CC -std=c11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
	-o "$tmp/inferdump" "$here"/src/tests/inferdump.c "$here"/src/infer.c "$here"/src/util.c \
	"$here"/src/token.c "$here"/src/lexer.c "$here"/src/lit.c "$here"/src/syntax.c \
	"$here"/src/ipp.c || exit 2
ICONBIN=${ICONBIN:-$(sh "$here/tools/iconx/build.sh" "$root")} || exit 2
[ -x "$ICONBIN/icont" ] || { echo "infer.sh: no icont in $ICONBIN" >&2; exit 2; }

# Jcon's translator, built in a copy with Arizona's icont
mkdir "$tmp/jcon"
(cd "$jcon" && tar cf - --exclude .git .) | (cd "$tmp/jcon" && tar xf -)
(cd "$tmp/jcon/tran" && make ICONT="$ICONBIN/icont -u -s" jtran >"$tmp/make.log" 2>&1) ||
	{ cat "$tmp/make.log" >&2; echo "infer.sh: Jcon's translator did not build" >&2; exit 2; }
jtran=$tmp/jcon/tran/jtran
BLKSIZE=6000000 STRSIZE=1000000 COEXPSIZE=1000000
export BLKSIZE STRSIZE COEXPSIZE

# the symbols jtran -icon predefines: those of the iconx running it
cat >"$tmp/feat.icn" <<'EOF'
procedure main()
   local t
   t := table()
   t["UNIX"] := "_UNIX"; t["Macintosh"] := "_MACINTOSH"; t["Haiku"] := "_HAIKU"
   t["MS Windows"] := "_MS_WINDOWS"; t["Cygwin"] := "_CYGWIN"; t["ASCII"] := "_ASCII"
   t["co-expressions"] := "_CO_EXPRESSIONS"; t["dynamic loading"] := "_DYNAMIC_LOADING"
   t["external values"] := "_EXTERNAL_VALUES"; t["keyboard functions"] := "_KEYBOARD_FUNCTIONS"
   t["large integers"] := "_LARGE_INTEGERS"; t["pipes"] := "_PIPES"
   t["system function"] := "_SYSTEM_FUNCTION"; t["graphics"] := "_GRAPHICS"
   t["X Windows"] := "_X_WINDOW_SYSTEM"
   writes("_V9")
   every writes(" ", \t[&features])
   write()
end
EOF
(cd "$tmp" && "$ICONBIN/icont" -s feat.icn && ./feat >predefs) || exit 2
PPDEFS=$(cat "$tmp/predefs")
LPATH="$root/ipl/incl $root/ipl/gincl"
PPPATH=$LPATH
export PPDEFS LPATH PPPATH

if [ $# -eq 0 ]; then
	set -- "$root"/ipl/procs/*.icn "$root"/ipl/progs/*.icn "$root"/ipl/gprocs/*.icn "$root"/ipl/gprogs/*.icn
fi
files=0 same=0 differ=0 exprs=0 bad=0
mkdir "$tmp/w"
for f in "$@"; do
	files=$((files + 1))
	b=$(basename "$f")
	cp "$f" "$tmp/w/$b"
	if ! (cd "$tmp/w" && "$jtran" preproc "$b" -icon : yylex : parse : ast_sem : ast_json -pretty \
		-out:j.json) >"$tmp/jerr" 2>&1 || [ ! -s "$tmp/w/j.json" ]; then
		echo "JCON FAILS $f: $(head -1 "$tmp/jerr")"
		bad=$((bad + 1))
		rm -f "$tmp/w/$b" "$tmp/w/j.json"
		continue
	fi
	awk -v file="$b" -f "$here/src/tests/jconsem.awk" "$tmp/w/j.json" | sort >"$tmp/j"
	if ! (cd "$tmp/w" && "$tmp/inferdump" "$b") >"$tmp/g.out" 2>"$tmp/gerr"; then
		echo "GCON FAILS $f: $(head -1 "$tmp/gerr")"
		bad=$((bad + 1))
		rm -f "$tmp/w/$b" "$tmp/w/j.json"
		continue
	fi
	sort "$tmp/g.out" >"$tmp/g"
	exprs=$((exprs + $(wc -l <"$tmp/j")))
	if cmp -s "$tmp/j" "$tmp/g"; then
		same=$((same + 1))
	else
		differ=$((differ + 1))
		n=$(diff "$tmp/j" "$tmp/g" | grep -c '^[<>]')
		echo "DIFFERS $f: $n lines"
		[ "$verbose" ] && diff "$tmp/j" "$tmp/g" | sed 's/^</  jcon/; s/^>/  gcon/' | grep '^  '
	fi
	rm -f "$tmp/w/$b" "$tmp/w/j.json"
done
echo "infer.sh: $files files, $exprs expressions: $same agree, $differ differ, $bad not compared"
[ "$differ" -eq 0 ] && [ "$bad" -eq 0 ]
