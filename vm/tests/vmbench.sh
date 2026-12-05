#!/bin/sh
# Times this checkout's gcon-vm against a baseline gcon-vm (another
# build, as trunk's before a change), over bmark.sh and shootout.sh
# (outputs checked as they check them), Sean's phwbi (../icn, if there;
# output compared with the baseline's) and stepbench.sh (the steps).
# Three systems: the baseline, this gcon-vm with GCONVMQUICK=off (what
# the mechanism costs unused), and this gcon-vm as built.
#
#   tests/vmbench.sh BASEVM
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
top=$(cd "$here/.." && pwd)
[ $# = 1 ] && [ -x "$1" ] || { echo "usage: tests/vmbench.sh BASEVM" >&2; exit 2; }
base=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
vm=$top/libexec/gcon-vm
gcon=$top/bin/gcon
for suite in bmark shootout; do
	sh "$here/tests/$suite.sh" -no iconx -no jcon -no gcon \
		-system base "$gcon build -o %o %s" "$base %o" \
		-system off "$gcon build -o %o %s" "env GCONVMQUICK=off $vm %o" \
		-system on "$gcon build -o %o %s" "$vm %o" 2>&1
	echo
done
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/tests/besttime.c"
if [ -f "$top/../icn/phwbi.icn" ]; then
	mkdir "$tmp/p"
	cp "$top"/../icn/*.icn "$top/../icn/test_big.wav" "$tmp/p/"
	(
		cd "$tmp/p"
		sed -i.orig 's/^   p := do_prism()$/&\
   exit()/' phwbi.icn
		"$gcon" build -o phwbi.prog phwbi.icn
		"$base" ./phwbi.prog test_big.wav 2>&1 | grep -v "ms$" >want || true
		"$vm" ./phwbi.prog test_big.wav 2>&1 | grep -v "ms$" >got || true
		cmp -s want got || echo "vmbench: phwbi's output differs from the baseline's" >&2
		tb=$("$tmp/besttime" sh -c "exec $base ./phwbi.prog test_big.wav >/dev/null 2>&1")
		to=$("$tmp/besttime" sh -c "GCONVMQUICK=off exec $vm ./phwbi.prog test_big.wav >/dev/null 2>&1")
		tq=$("$tmp/besttime" sh -c "exec $vm ./phwbi.prog test_big.wav >/dev/null 2>&1")
		printf '%-14s %9s %9s %9s %9s %9s\n' program "base s" "off s" "on s" base/on off/on
		echo "phwbi $tb $to $tq" | awk '{ printf "%-14s %9.3f %9.3f %9.3f %9.2f %9.2f\n", $1, $2 / 1e9, $3 / 1e9, $4 / 1e9, $2 / $4, $3 / $4 }'
	)
	echo
fi
for sys in base on; do
	echo "stepbench, $sys:"
	if [ $sys = base ]; then v=$base; else v=$vm; fi
	GCONVM=$v sh "$here/tests/stepbench.sh"
	echo
done
