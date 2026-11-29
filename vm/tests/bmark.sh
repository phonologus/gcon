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
#   tests/bmark.sh [-record] [name ...]    # default: all
#
# -record rewrites tests/bmark/sums from iconx's output. Needs gcon
# ($GCON, or built from $GCONSRC, default this checkout), and iconx as
# tests/bench.sh finds it.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
B=$here/tests/bmark
record= sums=$B/sums
[ "${1:-}" = -record ] && { record=1; sums=sums.new; shift; }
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
# poems rather than 2,500.
cp "$B"/*.icn "$B"/*.dat "$tmp/"
i=0; while [ $i -lt 8 ]; do cat "$B/concord.dat"; i=$((i + 1)); done >"$tmp/concord.dat"
i=0; while [ $i -lt 50 ]; do cat "$B/ipxref.dat"; i=$((i + 1)); done >"$tmp/ipxref.dat"
sed 's/^<poem>2500$/<poem>125000/' "$B/rsg.dat" >"$tmp/rsg.dat"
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

: >sums.new
printf '%-9s %8s %8s %8s %8s %8s\n' program "iconx s" "gcon s" "jcon s" g/iconx j/iconx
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
done <<'EOF'
concord||concord.dat
deal|-h 50000|/dev/null
ipxref||ipxref.dat
queens|-n12|/dev/null
rsg||rsg.dat
tgrlink|tgrlink.dat|/dev/null
geddump|geddump.dat|/dev/null
EOF
if [ "$record" ]; then
	cp sums.new "$B/sums"
	echo "bmark.sh: recorded tests/bmark/sums"
fi
[ ! -f failed ]
