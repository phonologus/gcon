#!/bin/sh
# The Computer Language Benchmarks Game's problems
# (benchmarksgame-team.pages.debian.net), written for Gcon from their
# descriptions (tests/shootout, plain Icon 9.5): binary-trees,
# fannkuch-redux, fasta, k-nucleotide, mandelbrot, n-body, pidigits,
# reverse-complement and spectral-norm. Each is checked twice: at the
# Benchmarks Game's own checking size, against the checksum of the
# output it publishes (tests/shootout/sums.ref), so that each port is
# the problem's; and at the timing size, against the checksum of
# iconx's output (tests/shootout/sums). Then timed: wall-clock seconds,
# the best of three, including starting; beside iconx, and Jcon (JCONT,
# with java on the PATH), where found.
#
#   tests/shootout.sh [-record] [name ...]    # default: all
#
# The timing sizes are Unicon 12's benchmark suite's (its run-benchmark),
# but reverse-complement's: fasta's output for 2,500,000, not
# 15,000,000 (150 MB). k-nucleotide and reverse-complement read fasta's
# output, made by gcon's build of fasta. Left out: chameneos-redux and
# thread-ring (threads), regex-dna (regular expressions).
#
# -record rewrites tests/shootout/sums from iconx's output. Needs gcon
# ($GCON, or built from $GCONSRC, default this checkout), and iconx as
# tests/bench.sh finds it.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
S=$here/tests/shootout
record=
[ "${1:-}" = -record ] && { record=1; shift; }
sums=$S/sums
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
[ "$record" ] && [ -z "$ICONBIN" ] && { echo "shootout.sh: -record needs iconx" >&2; exit 2; }
[ "$record" ] && [ $# -gt 0 ] && { echo "shootout.sh: -record records all" >&2; exit 2; }
JCONT=${JCONT:-}
${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/tests/besttime.c" || exit 2
cp "$S"/*.icn "$tmp/"
cd "$tmp" || exit 2

# The inputs of k-nucleotide and reverse-complement: fasta's output, at
# the checking size (1,000) and the timing sizes.
"$GCON" build -o fasta.gxe fasta.icn || exit 2
"$vm" ./fasta.gxe 1000 >ref.dat
"$vm" ./fasta.gxe 150000 >knucleotide.dat
"$vm" ./fasta.gxe 2500000 >revcomp.dat

# The programs: NAME|CHECKING ARGUMENT|TIMING ARGUMENT|STANDARD INPUT
# (at the checking size, ref.dat for those that read one).
programs() {
	cat <<'EOF'
binarytrees|10|14|/dev/null
fannkuchredux|7|9|/dev/null
fasta|1000|250000|/dev/null
knucleotide|||knucleotide.dat
mandelbrot|200|750|/dev/null
nbody|1000|100000|/dev/null
pidigits|30|7000|/dev/null
revcomp|||revcomp.dat
spectralnorm|100|300|/dev/null
EOF
}

# check SYSTEM NAME FILE SUMS: FILE's checksum is NAME's in SUMS, or the
# difference is reported.
check() {
	sum=$(cksum <"$3" | awk '{print $1, $2}')
	[ "$sum" = "$(awk -v n="$2" '$1 == n {print $2, $3}' "$4")" ] && return 0
	echo "shootout.sh: $2: $1's output differs from $5" >&2
	: >failed
	return 1
}

# run SYSTEM NAME COMMAND...: check NAME's output under SYSTEM at the
# checking size against the Benchmarks Game's, and at the timing size
# against iconx's, then time it; print the time, or "-".
run() {
	sys=$1 name=$2
	shift 2
	cin=/dev/null
	[ "$in" != /dev/null ] && cin=ref.dat
	sh -c "$* $carg <$cin" >"ref.$sys" 2>/dev/null
	if ! check "$sys" "$name" "ref.$sys" "$S/sums.ref" "the Benchmarks Game's"; then
		echo -
		return
	fi
	sh -c "$* $targ <$in" >"out.$sys" 2>/dev/null
	if [ "$record" ] && [ "$sys" = iconx ]; then
		echo "$name $(cksum <"out.$sys" | awk '{print $1, $2}')" >>sums.new
	elif ! check "$sys" "$name" "out.$sys" "$sums" "iconx's"; then
		echo -
		return
	fi
	printf '#!/bin/sh\nexec %s %s <%s >/dev/null 2>&1\n' "$*" "$targ" "$in" >"run.$sys"
	chmod +x "run.$sys"
	"./besttime" "./run.$sys" || echo -
}

: >sums.new
printf '%-14s %8s %8s %8s %8s %8s\n' program "iconx s" "gcon s" "jcon s" g/iconx j/iconx
programs >programs.txt
while IFS='|' read -r name carg targ in; do
	if [ $# -gt 0 ]; then
		case " $* " in *" $name "*) ;; *) continue ;; esac
	fi
	"$GCON" build -o "$name.gxe" "$name.icn" || exit 2
	i=-
	if [ "$ICONBIN" ]; then
		"$ICONBIN/icont" -s -o "$name.ixe" "$name.icn" >/dev/null || exit 2
		i=$(run iconx "$name" "$ICONBIN/iconx ./$name.ixe")
	fi
	g=$(run gcon "$name" "$vm ./$name.gxe")
	j=-
	if [ "$JCONT" ]; then
		"$JCONT" -s -o "$name.jxe" "$name.icn" 2>/dev/null || exit 2
		j=$(run jcon "$name" "./$name.jxe")
	fi
	awk -v n="$name" -v i="$i" -v g="$g" -v j="$j" 'function s(t) { return t == "-" ? "-" : sprintf("%.3f", t / 1e9) }
	function r(a, b) { return a == "-" || b == "-" ? "-" : sprintf("%.2f", a / b) }
	BEGIN { printf "%-14s %8s %8s %8s %8s %8s\n", n, s(i), s(g), s(j), r(g, i), r(j, i) }'
done <programs.txt
if [ "$record" ]; then
	cp sums.new "$S/sums"
	echo "shootout.sh: recorded tests/shootout/sums"
fi
[ ! -f failed ]
