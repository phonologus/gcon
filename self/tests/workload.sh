#!/bin/sh
# self/ as a workload: Gcon's front end, compiler and encoder in Gcon,
# frozen (Sean, 2026-12-05) at the tag self-hosted, where they were
# byte-identical with the C's (and icont's lexer, parser and resolver),
# now a large real program run on gcon-vm, as the benchmarks are. They
# no longer follow the language: what they print is checked against
# what they printed when frozen (self/tests/sums), not against the C.
#
# Checks: lex, parse, pp, sema and dis over every file of the Icon tree
# (../icon, or ICON_SRC; a read-only clone, so frozen too), self/'s
# own and the lexer's probes (self/tests/lex), each file alone, from
# its directory, pp with the predefined symbols of Icon's features.h
# and $include along the IPL's incl and gincl: their output and exit
# status, summed per tool and directory. Then build builds every main of
# self/ against the frozen root self/tests/root (Gcon's support file,
# lib/gcon/gcon.gcn, as it was), with a fixed header and build
# information, summed; and the fixed point: build.gcn built by its own
# build, the same bytes. Times: lex and parse over the IPL's procs
# concatenated, and build building build.gcn, best of three, seconds.
#
#   self/tests/workload.sh [-record]
#
# -record rewrites self/tests/sums: only when a change to gcon-vm is
# meant to change what a frozen program prints, which is almost never;
# read the difference first. Needs a built gcon ($GCON, else this
# checkout's bin/gcon); GCONVM, if set, names the gcon-vm to run.
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
gcon=${GCON:-$here/bin/gcon}
icon=${ICON_SRC:-$here/../icon}
record=
[ "${1:-}" = -record ] && record=1
[ -d "$icon/ipl" ] || { echo "workload: no Icon tree at $icon (ICON_SRC)"; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
LC_ALL=C
export LC_ALL
unset IPATH GCONROOT
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/vm/tests/besttime.c" || exit 2
mkdir "$tmp/bin"
for m in lex parse pp sema dis build; do
	(cd "$here" && IPATH=self "$gcon" build -o "$tmp/bin/$m" "self/$m.gcn") || exit 2
done
vm=${GCONVM:-}
run() { # PROGRAM ARG...
	p=$1
	shift
	$vm "$tmp/bin/$p" "$@"
}

LPATH="$icon/ipl/incl $icon/ipl/gincl"
export LPATH
predef=$(sed -n 's/.*Feature([^"]*"\([^"]*\)".*/\1/p' "$icon/src/h/features.h")
{
	find "$icon" -name '*.icn' -not -path '*/.git/*' | sort | sed "s|^$icon/|icon/|"
	(cd "$here" && ls self/*.gcn self/tests/lex/*.gcn)
} >"$tmp/list"
path() { case $1 in icon/*) echo "$icon/${1#icon/}" ;; *) echo "$here/$1" ;; esac; }

# each tool over each file: output, then exit status, the trees' paths
# made relative; appended to the stream of the tool and directory
mkdir "$tmp/out"
while read -r f; do
	p=$(path "$f")
	d=$(dirname "$p")
	b=$(basename "$p")
	key=$(dirname "$f" | tr / .)
	for t in lex parse pp sema dis; do
		{
			echo "== $f"
			if [ $t = pp ]; then (cd "$d" && run pp "$b" $predef) 2>&1; else (cd "$d" && run $t "$b") 2>&1; fi
			echo "status $?"
		} | sed "s|$icon/|ICON/|g; s|$here/|GCON/|g" >>"$tmp/out/$t.$key"
	done
done <"$tmp/list"

# build: every main of self/, against the frozen root, and the fixed point
froot=$here/self/tests/root
build() { # BUILDER OUT FILE
	(cd "$here" && IPATH=self $vm "$1" -root "$froot" -gcon /gcon -vm /gcon-vm -info gcon=frozen \
		-info "predefined=$predef" -o "$2" "$3")
}
for f in "$here"/self/*.gcn; do
	grep -q '^procedure main' "$f" || continue
	m=$(basename "$f" .gcn)
	build "$tmp/bin/build" "$tmp/s-$m" "self/$m.gcn" || echo "build of $m failed" >"$tmp/s-$m"
	echo "$m $(cksum <"$tmp/s-$m" | awk '{ print $1, $2 }')"
done >"$tmp/out/build"

(cd "$tmp/out" && for s in *; do echo "$s $(cksum <"$s" | awk '{ print $1, $2 }')"; done) >"$tmp/sums"
status=0
if [ "$record" ]; then
	cp "$tmp/sums" "$here/self/tests/sums"
	echo "workload: sums recorded"
elif ! cmp -s "$tmp/sums" "$here/self/tests/sums"; then
	echo "workload: output differs from self/tests/sums:"
	diff "$here/self/tests/sums" "$tmp/sums" | sed -n 's/^> //p'
	status=1
fi
# the fixed point: build.gcn, built by the build it was built by (a
# built program, run as a program: its header names /gcon-vm, so run
# with this gcon-vm)
gvm=$(sed -n "3s/^GCVM='\(.*\)'$/\1/p" "$tmp/bin/build")
fixed() { (cd "$here" && IPATH=self "${GCONVM:-$gvm}" "$tmp/s-build" -root "$froot" -gcon /gcon \
	-vm /gcon-vm -info gcon=frozen -info "predefined=$predef" -o "$tmp/s2-build" self/build.gcn); }
if ! fixed || ! cmp -s "$tmp/s-build" "$tmp/s2-build"; then
	echo "workload: build.gcn built by itself differs"
	status=1
fi

cat "$icon"/ipl/procs/*.icn >"$tmp/procs.icn"
tl=$("$tmp/besttime" sh -c "exec $vm $tmp/bin/lex $tmp/procs.icn >/dev/null")
tp=$("$tmp/besttime" sh -c "exec $vm $tmp/bin/parse $tmp/procs.icn >/dev/null 2>&1; exit 0")
tb=$("$tmp/besttime" sh -c "cd $here && IPATH=self exec $vm $tmp/bin/build -root $froot -gcon /gcon -vm /gcon-vm -o $tmp/t self/build.gcn")
echo "$(wc -l <"$tmp/list") $(wc -l <"$tmp/procs.icn") $tl $tp $tb" |
	awk '{ printf "workload: %d files; lex %.3f s, parse %.3f s (%d lines), build of build.gcn %.3f s\n", $1, $3 / 1e9, $4 / 1e9, $2, $5 / 1e9 }'
[ $status = 0 ] && echo "workload: ok"
exit $status
