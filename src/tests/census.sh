#!/bin/sh
# census.sh [-k DIR]: step 3b of infer (design/design.md, "Proposed
# (Sean, 2026-12-10): `infer`"): step 3a's verdicts weighted by
# executions. Builds a gcon-vm with -DGCON_CENSUS (vm/src/census.c),
# then builds each of the census's programs (gcon-jit's stage 0: Jcon's
# bmark and the shootout, at their sizes there; Sean's phwbi, ../icn,
# if there, stopped before its window) with gcon build -infer, runs it
# under that gcon-vm, and joins the report and the census
# (src/tests/censusjoin.awk). Prints each program's measures and their
# sum; fails if a run contradicts a verdict, or a program's output is
# not the ordinary gcon-vm's. -k DIR keeps the reports and censuses in DIR.
#
# Needs bin/gcon built from this checkout (./build.sh).
here=$(cd "$(dirname "$0")/../.." && pwd)
keep=
[ "${1:-}" = -k ] && { mkdir -p "$2" && keep=$(cd "$2" && pwd) || exit 2; shift 2; }
gcon=$here/bin/gcon
[ -x "$gcon" ] || { echo "census.sh: no $gcon (run ./build.sh)" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
vm=$tmp/gcon-vm-census
${CC:-cc} -std=gnu11 -O2 -ffp-contract=off -Wall -Wextra -Werror -DGCON_CENSUS \
	-I"$here/deps/stb" -o "$vm" "$here"/vm/src/*.c -lm || exit 2
B=$here/vm/tests/bmark S=$here/vm/tests/shootout
cp "$B"/*.icn "$B"/*.dat "$S"/*.icn "$tmp/"
cd "$tmp" || exit 2
fail=0

# output FILE: a program's own output, as bmark.sh takes it: what
# follows post.icn's banner, up to its report of the time taken; all of
# it for a program without post.icn.
output() {
	if grep -q '^\*\*\* Benchmarking with output \*\*\*$' "$1"; then
		sed -n '/^\*\*\* Benchmarking with output \*\*\*$/,/elapsed time = /p' "$1" | sed '$d'
	else
		cat "$1"
	fi
}

# one NAME SRC ARGS INPUT: the census of NAME, joined; its output (with
# OUTPUT set, post.icn's switch) must be the ordinary gcon-vm's
one() {
	"$gcon" build -infer -o "$1.prog" "$2" || { echo "FAIL $1: does not build"; fail=$((fail + 1)); return; }
	rm -f "$1.tsv"
	# shellcheck disable=SC2086
	if ! OUTPUT=1 GCONCENSUS=$PWD/$1.tsv "$vm" "./$1.prog" $3 <"$4" >"$1.out" 2>"$1.err"; then
		echo "FAIL $1: exit status $?: $(tail -1 "$1.err")"
		fail=$((fail + 1))
	fi
	# shellcheck disable=SC2086
	OUTPUT=1 "$here/libexec/gcon-vm" "./$1.prog" $3 <"$4" >"$1.ref" 2>/dev/null
	output "$1.out" >"$1.out1"
	output "$1.ref" >"$1.ref1"
	if ! cmp -s "$1.out1" "$1.ref1"; then
		echo "FAIL $1: output not the ordinary gcon-vm's"
		fail=$((fail + 1))
	fi
	awk -f "$here/src/tests/censusjoin.awk" "$1.prog.infer" "$1.tsv" >"$1.join"
	if grep '^bad ' "$1.join"; then
		fail=$((fail + 1))
	fi
	grep -v '^bad ' "$1.join" | sort | awk -v p="$1" '{ printf "%s %s %s\n", p, $1, $2 }' >>"$tmp/all.txt"
	[ -n "$keep" ] && cp "$1.prog.infer" "$1.tsv" "$keep/"
}

: >"$tmp/all.txt"
for p in 'concord||concord.dat' 'deal|-h 5000 -s 0|/dev/null' 'ipxref||ipxref.dat' \
	'queens|-n10|/dev/null' 'rsg|-s 0|rsg.dat' 'tgrlink|tgrlink.dat|/dev/null' \
	'geddump|geddump.dat|/dev/null'; do
	name=${p%%|*} rest=${p#*|} args=${rest%%|*} in=${rest#*|}
	cat "$name.icn" options.icn post.icn shuffle.icn | sed '/^link /d' >"b_$name.icn"
	one "$name" "b_$name.icn" "$args" "$in"
done
"$gcon" build -o fasta.prog fasta.icn && "$here/libexec/gcon-vm" ./fasta.prog 50000 >dna.dat
for p in 'binarytrees|12|/dev/null' 'fannkuchredux|8|/dev/null' 'fasta|20000|/dev/null' \
	'knucleotide||dna.dat' 'mandelbrot|200|/dev/null' 'nbody|20000|/dev/null' \
	'pidigits|500|/dev/null' 'revcomp||dna.dat' 'spectralnorm|100|/dev/null'; do
	name=${p%%|*} rest=${p#*|} args=${rest%%|*} in=${rest#*|}
	one "$name" "$name.icn" "$args" "$in"
done
if [ -f "$here/../icn/phwbi.icn" ]; then
	mkdir phwbi && cp "$here"/../icn/*.icn "$here/../icn/test_big.wav" phwbi/ && cd phwbi
	sed -i.orig 's/^   p := do_prism()$/&\
   exit()/' phwbi.icn
	one phwbi phwbi.icn test_big.wav /dev/null
	cd ..
fi
awk '{ v[$1, $2] = $3; S[$2] += $3; P[$1] = 1 }
END {
	n = split("calls calls.proc calls.proc.ccall calls.func calls.op calls.record calls.hole calls.unknown resumes resumes.at_most_one resumes.restore resumes.any_number resumes.unknown typed typed.static typed.static.iconc typed.static.null typed.dynamic typed.both typed.unchecked dispatches", m, " ")
	printf "%-14s", "program"
	for (i = 1; i <= n; i++) printf " %s", m[i]
	printf "\n"
	for (p in P) {
		printf "%-14s", p
		for (i = 1; i <= n; i++) printf " %d", v[p, m[i]]
		printf "\n"
	}
	printf "%-14s", "all"
	for (i = 1; i <= n; i++) printf " %d", S[m[i]]
	printf "\n"
}' "$tmp/all.txt"
echo "census.sh: $fail failing"
[ "$fail" -eq 0 ]
