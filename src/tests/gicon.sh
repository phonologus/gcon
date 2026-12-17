#!/bin/sh
# gicon's test: builds a gicon root (./build.sh --gicon, Icon 9.5 alone:
# design/design.md, "Proposed (Sean, 2026-12-12): ./build.sh --gicon")
# from this checkout, in a scratch copy, and checks it:
#
#   - The root: bin/gicon and no bin/gcon; the programs Arizona builds
#     into its bin, built from lib/ipl; gicon/doc/html.
#   - The command is Icon 9.5's alone: a .gcn file is not a source file
#     to run, build, fmt or vet; vet -icon95 is not a command (nor cvt);
#     Gcon's keywords are invalid and its functions no names; links find
#     no Gcon library; &version names gicon.
#   - Its help (src/tests/help.sh -gicon) and documentation (gicon doc
#     -check, -test, and the IPL's pages from lib/ipl).
#   - The language server: a .icn document served; a .gcn one given one
#     diagnostic, "not a source file", and nothing else.
#   - fmt formats the Icon tree beside the checkout as gcon fmt does.
#   - The runtime under gicon: Icon's own test suite against iconx's
#     output (vm/tests/conformance.sh) and the recorded runs of the
#     IPL's programs (vm/tests/expected.sh), GCON naming gicon; and
#     where gcon follows the book (design/book.md), gicon follows icont:
#     gcon's programs that record both (vm/tests/programs.sh), and R4.
#
#   src/tests/gicon.sh
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0
problem() {
	echo "FAIL $*"
	fail=$((fail + 1))
}

# The scratch copy: the checkout's files, tracked and new, as they are.
root=$tmp/gcon
mkdir "$root"
(cd "$here" && git ls-files -co --exclude-standard -z | grep -zv '^editors/zed/grammars/' |
	tar --null -T - -cf -) | tar -xf - -C "$root" || exit 2
(cd "$root" && ./build.sh --gicon) >"$tmp/build.log" 2>&1 || {
	tail -20 "$tmp/build.log"
	echo "gicon: ./build.sh --gicon failed"
	exit 1
}
G=$root/bin/gicon
export GCONROOT=$root
unset IPATH LPATH

# The root.
[ -x "$G" ] || problem "no bin/gicon"
[ -e "$root/bin/gcon" ] && problem "bin/gcon beside bin/gicon"
for p in colrbook colrpick fontpick palette wevents xgamma vib; do
	[ -x "$root/bin/$p" ] || problem "no bin/$p"
done
[ -f "$root/gicon/doc/html/index.html" ] || problem "no gicon/doc/html"

# expect STATUS WANT -- ARGS: gicon ARGS, run in $tmp/t, exits with
# STATUS, its output and errors together exactly WANT.
mkdir "$tmp/t"
expect() {
	want=$1 wout=$2
	shift 3
	got=$(cd "$tmp/t" && "$G" "$@" 2>&1)
	st=$?
	[ "$st" = "$want" ] || problem "gicon $*: exit status $st, want $want"
	[ "$got" = "$wout" ] || problem "gicon $*: got
$got
want
$wout"
}
cat >"$tmp/t/a.icn" <<'EOF'
link strings
procedure main()
   local with
   with := uchar(65)
   write(&version ? (tab(upto(' ')), tab(find("(Icon")), tab(0)))
   write(cat("a", "b"), image(with))
end

procedure uchar(i)
   return char(i)
end
EOF
cp "$tmp/t/a.icn" "$tmp/t/a.gcn"
printf 'procedure main()\n   write(&uset)\nend\n' >"$tmp/t/k.icn"
printf 'link gcon\nprocedure main()\nend\n' >"$tmp/t/l.icn"
printf 'procedure main()\n   write(image(proc("uchar", 0)) | "none")\nend\n' >"$tmp/t/f.icn"
expect 0 '(Icon Language Version 9.5)
ab"A"' -- run a.icn
expect 1 "a.gcn: not a source file: gicon reads Icon 9.5's .icn files" -- run a.gcn
expect 1 "a.gcn: not a source file: gicon reads Icon 9.5's .icn files" -- build a.gcn
expect 2 "a.gcn: not a source file: gicon fmt formats Icon's .icn files" -- fmt a.gcn
expect 2 "a.gcn: not a source file: gicon reads Icon 9.5's .icn files" -- vet a.gcn
expect 0 "" -- vet a.icn
expect 2 "gicon cvt: unknown command
Run 'gicon help' for usage." -- cvt a.icn
expect 2 "flag provided but not defined: -icon95
$(awk '/^$/ { exit } { print }' "$here/src/help/gicon/vet.txt")
Run 'gicon help vet' for details." -- vet -icon95 a.icn
expect 1 'File k.icn; Line 2 # "uset": invalid keyword' -- run k.icn
expect 1 "File l.icn; Line 1 # cannot resolve reference to file 'gcon.icn'" -- run l.icn
expect 0 none -- run f.icn
# Where gcon follows the book (design/book.md), gicon follows icont: R4,
# end after an expression on its line, is refused, as icont refuses it.
# (R1 to R3: vm/tests/programs.sh under gicon, below.)
printf 'procedure main(); write(1) end\n' >"$tmp/t/e.icn"
expect 1 'File e.icn; Line 1 # expected ";" or newline, found "end"' -- run e.icn
case $("$G" env) in
*lib/gcon*) problem "gicon env: a search path names lib/gcon" ;;
esac

# Help and documentation.
sh "$here/src/tests/help.sh" -gicon >"$tmp/help.out" 2>&1 || { problem "src/tests/help.sh -gicon"; cat "$tmp/help.out"; }
"$G" doc -check >"$tmp/doc.out" 2>&1 || { problem "gicon doc -check"; tail -5 "$tmp/doc.out"; }
"$G" doc -test >"$tmp/doc.out" 2>&1 || { problem "gicon doc -test"; tail -5 "$tmp/doc.out"; }
n=$("$G" doc -text ipl | grep -c '^procs/')
[ "$n" -gt 100 ] || problem "gicon doc ipl lists $n of lib/ipl's procs"
"$G" doc -text ipl/strings | grep -q '^ *procedure cat(' || problem "gicon doc ipl/strings: no procedure cat"

# The language server.
CC=${CC:-cc}
$CC -std=c11 -O1 -I"$here/vm/src" -o "$tmp/lspsession" "$here/src/tests/lspsession.c" "$here/src/json.c" \
	"$here/src/util.c" "$here/src/token.c" "$here/src/lexer.c" || exit 2
d=$("$tmp/lspsession" basic "$tmp/t/a.icn" 1 | "$G" lsp 2>&1 | "$tmp/lspsession" diags)
[ -z "$d" ] || problem "gicon lsp a.icn: diagnostics $d"
d=$("$tmp/lspsession" basic "$tmp/t/a.gcn" 1 | "$G" lsp 2>&1 | "$tmp/lspsession" diags)
[ "$d" = "1 # not a source file: gicon lsp reads Icon's .icn files" ] || problem "gicon lsp a.gcn: diagnostics $d"
"$tmp/lspsession" features "$tmp/t/a.gcn" 1 | "$G" lsp 2>/dev/null | "$tmp/lspsession" split >"$tmp/lsp.out"
n=$(grep -c '"id":' "$tmp/lsp.out")
k=$(grep '"id":' "$tmp/lsp.out" | grep -vc '"result":null}\|"result":\[\]}')
# nothing answered but initialize (workspace symbols empty)
[ "$n" -gt 10 ] && [ "$k" = 1 ] || problem "gicon lsp a.gcn: $k of $n replies not empty"

# fmt: as gcon fmt, on every Icon file of the tree beside the checkout.
icon=${ICON_SRC:-$here/../icon}
if [ -d "$icon/ipl" ]; then
	$CC -std=c11 -O1 -DGCON_VERSION='"test"' -I"$here/vm/src" -o "$tmp/gconcmd" "$here"/src/*.c "$here/vm/src/gen_tables.c" || exit 2
	nf=0
	for f in $(find "$icon/ipl/procs" "$icon/ipl/progs" "$icon/tests/general" -name '*.icn' | sort); do
		nf=$((nf + 1))
		"$G" fmt "$f" >"$tmp/f1" 2>&1
		s1=$?
		"$tmp/gconcmd" fmt "$f" >"$tmp/f2" 2>&1
		s2=$?
		[ $s1 = $s2 ] && cmp -s "$tmp/f1" "$tmp/f2" || problem "gicon fmt $f: not as gcon fmt"
	done
	echo "gicon: fmt as gcon fmt on $nf files"
else
	echo "gicon: no Icon tree ($icon): fmt not compared"
fi

# The runtime: Icon's test suite and the IPL's programs, under gicon.
GCON=$G sh "$here/vm/tests/conformance.sh" >"$tmp/conf.out" 2>&1 || { problem "conformance.sh under gicon"; tail -5 "$tmp/conf.out"; }
tail -1 "$tmp/conf.out"
GCON=$G sh "$here/vm/tests/expected.sh" >"$tmp/exp.out" 2>&1 || { problem "expected.sh under gicon"; tail -5 "$tmp/exp.out"; }
tail -1 "$tmp/exp.out"
# gcon's programs where gcon follows the book, under gicon as icont
GCON=$G sh "$here/vm/tests/programs.sh" >"$tmp/prog.out" 2>&1 || { problem "programs.sh under gicon"; tail -5 "$tmp/prog.out"; }
tail -1 "$tmp/prog.out"

echo "gicon: $fail problems"
[ "$fail" = 0 ]
