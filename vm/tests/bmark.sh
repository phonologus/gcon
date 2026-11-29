#!/bin/sh
# Whole-program benchmarks: Jcon's (tests/bmark; README, and Jcon's
# notice, COPYRIGHT), the five of Icon 9.3's tests/bench and two
# applications, with their inputs enlarged so that each runs for a
# fraction of a second. Each program is given to each system as one
# source file (the program, then options.icn, post.icn and shuffle.icn,
# its links taken out), run once with OUTPUT set (post.icn's switch),
# its output checked against tests/bmark/sums (recorded from iconx),
# then timed with its output off, as Jcon's Makefile does: wall-clock
# seconds, the best of three, including starting. The systems are
# iconx, gcon and Jcon where found, and any other given with -with
# (tests/benchlib.sh: -with unicon, say; or -system NAME BUILD RUN).
#
#   tests/bmark.sh [-record] [-unicon] [-with COMMAND] [-no NAME] [name ...]
#
# -unicon runs Icon's five at the sizes of Unicon 12's benchmark suite
# (its tests/bench, run-benchmark), with the same inputs, so that the
# times can be set beside Unicon's: concord over Project Gutenberg's
# Notes from the Underground (bmark/underground.dat, as Unicon has it),
# deal of 50,000 hands, ipxref over 96 copies of the IPL's sesrit.icn
# (bmark/sesrit.dat, each copy followed by a newline, as Unicon's
# generate.icn writes them), queens of 12, rsg of 50,000 poems. The
# programs are Icon's own (Unicon's differ only in how they are
# called), checked against tests/bmark/sums.unicon. Unicon times them
# inside one program, without starting one: under 1% of these.
#
# deal and rsg are given -s 0, the seed Icon starts &random at, since
# Unicon seeds it from the clock.
#
# -record rewrites the sums (sums, or sums.unicon) from iconx's output.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
B=$here/tests/bmark
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
. "$here/tests/benchlib.sh"
bench_more=-unicon
# Object Icon lacks keywords these programs use: its own ports differ
bench_refuse="oit:Object Icon lacks keywords these programs use (&input, &output, &errout, &pi, &collections, ...);"
bench_args "$@"
set -- $rest
unicon=
case " $bench_opts " in *" -unicon "*) unicon=1 ;; esac
sumsname=sums
[ "$unicon" ] && sumsname=sums.unicon
[ "$record" ] && [ $# -gt 0 ] && { echo "bmark.sh: -record records all" >&2; exit 2; }
bench_systems
sums=$B/$sumsname
[ "$record" ] && sums=$tmp/sums.new

# The inputs, enlarged: concord over 8 copies of its text, ipxref over
# 50 of its source (Jcon's tran/bytecode.icn), rsg writing 125,000
# poems rather than 2,500; or Unicon's (-unicon, above).
cp "$B"/*.icn "$B"/*.dat "$tmp/"
if [ "$unicon" ]; then
	cp "$B/underground.dat" "$tmp/concord.dat"
	i=0; while [ $i -lt 96 ]; do cat "$B/sesrit.dat"; echo; i=$((i + 1)); done >"$tmp/ipxref.dat"
	sed 's/^<poem>2500$/<poem>50000/' "$B/rsg.dat" >"$tmp/rsg.dat"
else
	i=0; while [ $i -lt 8 ]; do cat "$B/concord.dat"; i=$((i + 1)); done >"$tmp/concord.dat"
	i=0; while [ $i -lt 50 ]; do cat "$B/ipxref.dat"; i=$((i + 1)); done >"$tmp/ipxref.dat"
	sed 's/^<poem>2500$/<poem>125000/' "$B/rsg.dat" >"$tmp/rsg.dat"
fi
cd "$tmp" || exit 2

# output FILE: a program's own output, from its standard output: what
# follows post.icn's banner, up to its report of the time taken; all of
# it for a program without post.icn.
output() {
	if grep -q '^\*\*\* Benchmarking with output \*\*\*$' "$1"; then
		sed -n '/^\*\*\* Benchmarking with output \*\*\*$/,/elapsed time = /p' "$1" | sed '$d'
	else
		cat "$1"
	fi
}

# run SYSTEM NAME: check NAME's output under SYSTEM against the sums,
# then time it; print the time, or "-" where it fails.
run() {
	sys=$1 name=$2
	cmd=$(bench_run "$sys" "$name")
	printf '#!/bin/sh\nexec %s %s <%s\n' "$cmd" "$args" "$in" >"run.$sys"
	chmod +x "run.$sys"
	OUTPUT=1 "./run.$sys" >"out.$sys" 2>/dev/null
	sum=$(output "out.$sys" | cksum | awk '{print $1, $2}')
	if [ "$record" ] && [ "$sys" = iconx ]; then
		echo "$name $sum" >>"$tmp/sums.new"
	elif [ "$sum" != "$(awk -v n="$name" '$1 == n {print $2, $3}' "$sums")" ]; then
		echo "bmark.sh: $name: $sys's output differs from the recorded" >&2
		: >failed
		echo -
		return
	fi
	printf '#!/bin/sh\nexec %s %s <%s >/dev/null 2>&1\n' "$cmd" "$args" "$in" >"run.$sys"
	"./besttime" "./run.$sys" || echo -
}

# The programs: NAME|ARGUMENTS|STANDARD INPUT. -unicon has Icon's five.
programs() {
	echo 'concord||concord.dat'
	echo 'deal|-h 50000 -s 0|/dev/null'
	echo 'ipxref||ipxref.dat'
	echo 'queens|-n12|/dev/null'
	echo 'rsg|-s 0|rsg.dat'
	if [ -z "$unicon" ]; then
		echo 'tgrlink|tgrlink.dat|/dev/null'
		echo 'geddump|geddump.dat|/dev/null'
	fi
}

: >"$tmp/sums.new"
bench_header
programs >programs.txt
while IFS='|' read -r name args in; do
	if [ $# -gt 0 ]; then
		case " $* " in *" $name "*) ;; *) continue ;; esac
	fi
	mkdir -p one   # the program as one file, of its own name (Jcon names a class after it)
	cat "$name.icn" options.icn post.icn shuffle.icn | sed '/^link /d' >"one/$name.icn"
	times=
	for sys in $systems; do
		t=-
		bench_build "$sys" "$name" "one/$name.icn" && t=$(run "$sys" "$name")
		times="$times $t"
	done
	bench_row "$name" $times
done <programs.txt
if [ "$record" ]; then
	cp "$tmp/sums.new" "$B/$sumsname"
	echo "bmark.sh: recorded tests/bmark/$sumsname"
fi
[ ! -f failed ]
