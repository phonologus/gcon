#!/bin/sh
# bench.sh: the spike's measurements (design.md, "Decision (Sean,
# 2026-12-05): a native back end through C"): gcon-vm against native
# programs (native.sh, -O2 with link-time optimisation), each checked
# first: vm/tests/bmark.sh and shootout.sh (their outputs checked
# against their sums), fib(35), and Sean's phwbi (../icn, converted by
# gcon cvt, stopped after its statistics, as gcon-jit's bench.sh), its
# output compared with gcon-vm's. Wall-clock seconds, best of three.
#
#   native/bench.sh [-no-suites]
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/bin/gcon}
vm=$here/libexec/gcon-vm
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/vm/tests/besttime.c" || exit 2
native="sh $here/native/native.sh"
if [ "${1:-}" != -no-suites ]; then
	for suite in bmark shootout; do
		sh "$here/vm/tests/$suite.sh" -no iconx -no jcon \
			-system native "$native %s %o" "%o" 2>&1
		echo
	done
fi

# time NAME ARGS...: the best of three of a program built both ways
secs() { awk -v n="$1" 'BEGIN { printf "%.3f", n / 1e9 }'; }
time2() {
	name=$1
	shift
	tv=$("$tmp/besttime" sh -c "exec $vm ./$name.vm $* >/dev/null 2>&1")
	tn=$("$tmp/besttime" sh -c "exec ./$name.native $* >/dev/null 2>&1")
	echo "$name gcon-vm $(secs "$tv") native $(secs "$tn") $(awk -v a="$tv" -v b="$tn" 'BEGIN { printf "%.2f", a / b }')x"
}

cp "$here/native/bench/fib.gcn" "$tmp/"
cd "$tmp" || exit 2
"$gcon" build -o fib.vm fib.gcn && $native fib.gcn fib.native || exit 1
[ "$($vm ./fib.vm 25)" = "$(./fib.native 25)" ] || echo "bench.sh: fib differs" >&2
time2 fib 35

if [ -f "$here/../icn/phwbi.icn" ]; then
	mkdir p && cp "$here"/../icn/*.icn "$here/../icn/test_big.wav" p/
	cd p || exit 2
	sed -i.orig 's/^   p := do_prism()$/&\
   exit()/' phwbi.icn
	"$gcon" cvt . >/dev/null
	"$gcon" build -o phwbi.vm phwbi.gcn && $native phwbi.gcn phwbi.native || exit 1
	$vm ./phwbi.vm test_big.wav 2>&1 | grep -v "ms$" >want
	./phwbi.native test_big.wav 2>&1 | grep -v "ms$" >got
	cmp -s want got || echo "bench.sh: phwbi's output differs from gcon-vm's" >&2
	time2 phwbi test_big.wav
fi
