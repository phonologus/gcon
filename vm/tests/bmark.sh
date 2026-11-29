#!/bin/sh
# Whole-program benchmarks: Jcon's (tests/bmark; README.jcon, under
# Jcon's notice, COPYRIGHT), the five of Icon 9.3's tests/bench and two
# applications, with their inputs enlarged so that each runs for a
# fraction of a second. Each is built by gcon and run once with OUTPUT
# set (post.icn's switch), its output checked against tests/bmark/sums
# (recorded from iconx), then timed with its output off, as Jcon's
# Makefile does: wall-clock seconds, the best of three, including
# starting. Where iconx is found, and Jcon (JCONT, its jcont, with java
# on the PATH), they are built, checked and timed too.
#
#   tests/bmark.sh [-record] [-unicon] [name ...]    # default: all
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
# -record rewrites the sums (sums, or sums.unicon) from iconx's output.
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout), and
# iconx as tests/bench.sh finds it.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
B=$here/tests/bmark
record= unicon= sumsname=sums
while [ $# -gt 0 ]; do
	case $1 in
	-record) record=1 ;;
	-unicon) unicon=1 sumsname=sums.unicon ;;
	*) break ;;
	esac
	shift
done
sums=$B/$sumsname
[ "$record" ] && sums=sums.new
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [ -z "${GCON:-}" ]; then
	src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
fi
ICONBIN=${ICONBIN:-$(sh "${GCONSRC:-$here/..}/tools/iconx/build.sh" 2>/dev/null)}
[ -x "$ICONBIN/iconx" ] || ICONBIN=
[ "$record" ] && [ -z "$ICONBIN" ] && { echo "bmark.sh: -record needs iconx" >&2; exit 2; }
[ "$record" ] && [ $# -gt 0 ] && { echo "bmark.sh: -record records all" >&2; exit 2; }
JCONT=${JCONT:-}
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/tests/besttime.c" || exit 2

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
if [ "$ICONBIN" ]; then
	for l in options post shuffle; do "$ICONBIN/icont" -s -c $l || exit 2; done
fi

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

# run SYSTEM NAME COMMAND...: check NAME's output under SYSTEM against
# the sums, then time it; print the time, or "-" where it fails.
run() {
	sys=$1 name=$2
	shift 2
	printf '#!/bin/sh\nexec %s %s <%s\n' "$*" "$args" "$in" >"run.$sys"
	chmod +x "run.$sys"
	OUTPUT=1 "./run.$sys" >"out.$sys" 2>/dev/null
	sum=$(output "out.$sys" | cksum | awk '{print $1, $2}')
	if [ "$record" ] && [ "$sys" = iconx ]; then
		echo "$name $sum" >>sums.new
	elif [ "$sum" != "$(awk -v n="$name" '$1 == n {print $2, $3}' "$sums")" ]; then
		echo "bmark.sh: $name: $sys's output differs from the recorded" >&2
		: >failed
		echo -
		return
	fi
	printf '#!/bin/sh\nexec %s %s <%s >/dev/null 2>&1\n' "$*" "$args" "$in" >"run.$sys"
	"./besttime" "./run.$sys" || echo -
}

# The programs: NAME|ARGUMENTS|STANDARD INPUT. -unicon has Icon's five.
programs() {
	echo 'concord||concord.dat'
	echo 'deal|-h 50000|/dev/null'
	echo 'ipxref||ipxref.dat'
	echo 'queens|-n12|/dev/null'
	echo 'rsg||rsg.dat'
	if [ -z "$unicon" ]; then
		echo 'tgrlink|tgrlink.dat|/dev/null'
		echo 'geddump|geddump.dat|/dev/null'
	fi
}

: >sums.new
printf '%-9s %8s %8s %8s %8s %8s\n' program "iconx s" "gcon s" "jcon s" g/iconx j/iconx
programs >programs.txt
while IFS='|' read -r name args in; do
	if [ $# -gt 0 ]; then
		case " $* " in *" $name "*) ;; *) continue ;; esac
	fi
	"$GCON" build -o "$name.gxe" "$name.icn" || exit 2
	i=-
	if [ "$ICONBIN" ]; then
		"$ICONBIN/icont" -s -o "$name.ixe" "$name.icn" || exit 2
		i=$(run iconx "$name" "./$name.ixe")
	fi
	g=$(run gcon "$name" "$vm" "./$name.gxe")
	j=-
	if [ "$JCONT" ]; then
		for l in options post shuffle; do [ -f $l.zip ] || "$JCONT" -s -c $l 2>/dev/null || exit 2; done
		"$JCONT" -s -o "$name.jxe" "$name.icn" options.zip post.zip shuffle.zip 2>/dev/null || exit 2
		j=$(run jcon "$name" "./$name.jxe")
	fi
	awk -v n="$name" -v i="$i" -v g="$g" -v j="$j" 'function s(t) { return t == "-" ? "-" : sprintf("%.3f", t / 1e9) }
	function r(a, b) { return a == "-" || b == "-" ? "-" : sprintf("%.2f", a / b) }
	BEGIN { printf "%-9s %8s %8s %8s %8s %8s\n", n, s(i), s(g), s(j), r(g, i), r(j, i) }'
done <programs.txt
if [ "$record" ]; then
	cp sums.new "$B/$sumsname"
	echo "bmark.sh: recorded tests/bmark/$sumsname"
fi
[ ! -f failed ]
