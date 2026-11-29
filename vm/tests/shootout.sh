#!/bin/sh
# The Computer Language Benchmarks Game's problems
# (benchmarksgame-team.pages.debian.net), written for Gcon from their
# descriptions (tests/shootout, plain Icon 9.5, one file each):
# binary-trees, fannkuch-redux, fasta, k-nucleotide, mandelbrot, n-body,
# pidigits, reverse-complement and spectral-norm. Each is checked twice:
# at the Benchmarks Game's own checking size, against the checksum of
# the output it publishes (tests/shootout/sums.ref), so that each port
# is the problem's; and at the timing size, against the checksum of
# iconx's output (tests/shootout/sums). Then timed: wall-clock seconds,
# the best of three, including starting. The systems are iconx, gcon
# and Jcon where found, and any other given with -with
# (tests/benchlib.sh: -with unicon, say; or -system NAME BUILD RUN).
#
#   tests/shootout.sh [-record] [-with COMMAND] [-no NAME] [name ...]
#   tests/shootout.sh -list     # the tests, and what each exercises
#
# The timing sizes are Unicon 12's benchmark suite's (its run-benchmark),
# but reverse-complement's: fasta's output for 2,500,000, not
# 15,000,000 (150 MB). k-nucleotide and reverse-complement read fasta's
# output, made by the first system's build of fasta. Left out:
# chameneos-redux and thread-ring (threads), regex-dna (regular
# expressions).
#
# -record rewrites tests/shootout/sums from iconx's output.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
S=$here/tests/shootout
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# The programs: NAME|CHECKING ARGUMENT|TIMING ARGUMENT|STANDARD INPUT|
# WHAT IT EXERCISES (at the checking size, the input is fasta's output
# for 1,000, for those that read one).
programs() {
	cat <<'EOF2'
binarytrees|10|14|/dev/null|allocating and walking binary trees: records, recursion, collection
fannkuchredux|7|9|/dev/null|flipping every permutation's prefix: lists, integers
fasta|1000|250000|/dev/null|writing random DNA sequences: strings, reals, a pseudo-random generator
knucleotide|||knucleotide.dat|counting DNA subsequences: tables, substrings
mandelbrot|200|750|/dev/null|the Mandelbrot set as a bitmap: real arithmetic
nbody|1000|100000|/dev/null|the Jovian planets' orbits: records, real arithmetic
pidigits|30|7000|/dev/null|the digits of pi: large integers
revcomp|||revcomp.dat|reverse complements of DNA: map, reverse, long strings
spectralnorm|100|300|/dev/null|the spectral norm of an infinite matrix: real arithmetic, calls
EOF2
}

. "$here/tests/benchlib.sh"
bench_more=-list
bench_preludes=$S/prelude	# a dialect's lines before each program (benchlib.sh)
bench_args "$@"
set -- $rest
case " $bench_opts " in
*" -list "*)
	programs | awk -F'|' '{ printf "%-14s %s\n", $1, $5 }'
	exit 0 ;;
esac
for t in "$@"; do
	programs | awk -F'|' -v t="$t" '$1 == t { found = 1 } END { exit !found }' ||
		{ echo "shootout.sh: no test $t (shootout.sh -list lists them)" >&2; exit 2; }
done
[ "$record" ] && [ $# -gt 0 ] && { echo "shootout.sh: -record records all" >&2; exit 2; }
bench_systems
sums=$S/sums
[ "$record" ] && sums=$tmp/sums.new
cp "$S"/*.icn "$tmp/"
cd "$tmp" || exit 2

# The inputs of k-nucleotide and reverse-complement: fasta's output, at
# the checking size (1,000) and the timing sizes.
first=$(echo $systems | awk '{print $1}')
bench_build "$first" fasta fasta.icn || exit 2
fasta=$(bench_run "$first" fasta)
sh -c "$fasta 1000" >ref.dat && sh -c "$fasta 150000" >knucleotide.dat &&
	sh -c "$fasta 2500000" >revcomp.dat || { echo "shootout.sh: fasta failed under $first" >&2; exit 2; }


# check SYSTEM NAME FILE SUMS WHOSE: FILE's checksum is NAME's in SUMS,
# or the difference is reported.
check() {
	sum=$(cksum <"$3" | awk '{print $1, $2}')
	[ "$sum" = "$(awk -v n="$2" '$1 == n {print $2, $3}' "$4")" ] && return 0
	echo "shootout.sh: $2: $1's output differs from $5" >&2
	: >failed
	return 1
}

# run SYSTEM NAME: check NAME's output under SYSTEM at the checking size
# against the Benchmarks Game's, and at the timing size against iconx's,
# then time it; print the time, or "-".
run() {
	sys=$1 name=$2
	cmd=$(bench_run "$sys" "$name")
	cin=/dev/null
	[ "$in" != /dev/null ] && cin=ref.dat
	sh -c "$cmd $carg <$cin" >"ref.$sys" 2>/dev/null
	if ! check "$sys" "$name" "ref.$sys" "$S/sums.ref" "the Benchmarks Game's"; then
		echo -
		return
	fi
	sh -c "$cmd $targ <$in" >"out.$sys" 2>/dev/null
	if [ "$record" ] && [ "$sys" = iconx ]; then
		echo "$name $(cksum <"out.$sys" | awk '{print $1, $2}')" >>"$tmp/sums.new"
	elif ! check "$sys" "$name" "out.$sys" "$sums" "iconx's"; then
		echo -
		return
	fi
	printf '#!/bin/sh\nexec %s %s <%s >/dev/null 2>&1\n' "$cmd" "$targ" "$in" >"run.$sys"
	chmod +x "run.$sys"
	"./besttime" "./run.$sys" || echo -
}

: >"$tmp/sums.new"
bench_header
programs >programs.txt
while IFS='|' read -r name carg targ in desc; do
	if [ $# -gt 0 ]; then
		case " $* " in *" $name "*) ;; *) continue ;; esac
	fi
	times=
	for sys in $systems; do
		t=-
		bench_build "$sys" "$name" "$name.icn" && t=$(run "$sys" "$name")
		times="$times $t"
	done
	bench_row "$name" $times
done <programs.txt
if [ "$record" ]; then
	cp "$tmp/sums.new" "$S/sums"
	echo "shootout.sh: recorded tests/shootout/sums"
fi
[ ! -f failed ]
