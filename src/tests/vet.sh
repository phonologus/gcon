#!/bin/sh
# gcon vet's test (gcon built here with the address and
# undefined-behaviour sanitizers):
#
#   - Golden: for each probe in src/tests/vet (icon95.* with
#     -icon95), the findings and exit status recorded in PROBE.golden;
#     and the findings over the programs of the Icon tree beside the
#     checkout and ../icn (as .icn files, read as Icon), each read
#     when vet was tuned on them, in
#     src/tests/vet/corpus.golden.
#   - The language server reports each probe's findings too.
#   - Every source file of the corpus (Icon's as .icn files): no crash
#     (exit status 0, 1 or 2, nothing from the sanitizers).
#
#   src/tests/vet.sh            check
#   src/tests/vet.sh -update    rewrite the golden files
#
# JOBS workers share the corpus (default: one per CPU).
set -u
# gcon exits without freeing what it built, as icont does: no leak checks
# (ASan makes them on Linux, by default)
export ASAN_OPTIONS=detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}
here=$(cd "$(dirname "$0")/../.." && pwd)
probes=$here/src/tests/vet
update=
[ "${1:-}" = -update ] && update=1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
$CC -std=c11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
	-DGCON_VERSION='"test"' -I"$here/vm/src" -o "$tmp/gcon" "$here"/src/*.c "$here/vm/src/gen_tables.c" || exit 2
$CC -std=c11 -O1 -I"$here/vm/src" -o "$tmp/lspsession" "$here/src/tests/lspsession.c" "$here/src/json.c" \
	"$here/src/util.c" "$here/src/token.c" "$here/src/lexer.c" || exit 2
GCONROOT=$here
LC_ALL=C
export GCONROOT LC_ALL
unset IPATH LPATH
fail=0

# golden NAME FILE: compare FILE with NAME.golden (or record it).
golden() {
	if [ "$update" ]; then
		cp "$2" "$probes/$1.golden"
	elif ! cmp -s "$probes/$1.golden" "$2"; then
		fail=$((fail + 1))
		echo "GOLDEN $1"
		diff "$probes/$1.golden" "$2" | head -10
	fi
}

# The probes, and the language server on them.
n=0
for f in "$probes"/*.gcn "$probes"/*.icn; do
	file=$(basename "$f") name=${file%.*}
	n=$((n + 1))
	flag=
	case $name in icon95*) flag=-icon95 ;; esac
	(cd "$probes" && "$tmp/gcon" vet $flag "$file") >"$tmp/out" 2>&1
	echo "status $?" >>"$tmp/out"
	golden "$name" "$tmp/out"
	# each finding in the probe itself (one in a file it links is the
	# server's on that file), as the server reports it ("LINE # MESSAGE")
	grep -v '^status ' "$tmp/out" | awk -v f="$file" '/^File / { if (index($0, "File " f ";") == 1) print; next } index($0, f ":") == 1' |
		sed -e 's/^File [^;]*; Line \([0-9]*\) # /\1 # /' -e 's/^[^:]*:\([0-9]*\): /\1 # /' >"$tmp/cli"
	if [ "$flag" ]; then
		LSPICON95=1 "$tmp/lspsession" basic "$f" 1
	else
		"$tmp/lspsession" basic "$f" 1
	fi | "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" diags >"$tmp/lsp"
	while IFS= read -r l; do
		if ! grep -qxF "$l" "$tmp/lsp"; then
			fail=$((fail + 1))
			echo "LSP $name: not reported: $l"
		fi
	done <"$tmp/cli"
done
echo "vet: $n probes"

# Files named together share what they link: a finding in a shared file,
# found by each program, is printed once.
mkdir "$tmp/shared"
printf 'link c\nprocedure main()\n   x(1)\nend\n' >"$tmp/shared/a.gcn"
printf 'link c\nprocedure main()\n   x(2)\nend\n' >"$tmp/shared/b.gcn"
printf 'procedure x(n)\n   if n < "one" then write(n)\nend\n' >"$tmp/shared/c.gcn"
got=$(cd "$tmp/shared" && "$tmp/gcon" vet a.gcn b.gcn c.gcn 2>&1)
if [ "$got" != "c.gcn:2: numeric comparison with \"one\", which is not a number: run-time error 102" ]; then
	fail=$((fail + 1))
	echo "SHARED: not once: $got"
fi
# A module named beside its program is vetted in it, not as a program: m
# calls max, which p declares (m does not link p); alone, m is a program
# in which max is an undeclared local (the library's, unlinked).
mkdir "$tmp/roots"
printf 'link m\nprocedure main()\n   g()\nend\nprocedure max(a, b)\n   return if a > b then a else b\nend\n' >"$tmp/roots/p.gcn"
printf 'procedure g()\n   write(max(1, 2))\nend\n' >"$tmp/roots/m.gcn"
for args in "p.gcn m.gcn" "m.gcn p.gcn"; do
	got=$(cd "$tmp/roots" && "$tmp/gcon" vet $args 2>&1; echo "status $?")
	if [ "$got" != "status 0" ]; then
		fail=$((fail + 1))
		echo "ROOTS $args: $got"
	fi
done
got=$(cd "$tmp/roots" && "$tmp/gcon" vet m.gcn 2>&1)
case $got in
"m.gcn:2: call of \"max\", here an undeclared local"*) ;;
*) fail=$((fail + 1)); echo "ROOTS m.gcn alone: $got" ;;
esac

# The language server checks every field name, in a file with no main and in
# a procedure nothing calls, by the records of the file's directory and what
# it links; not where a link is missing.
mkdir "$tmp/fields"
printf 'record foo(a)\n' >"$tmp/fields/rec.gcn"
printf 'procedure g(x)\n   return x.a + x.bar\nend\n' >"$tmp/fields/lib.gcn"
printf 'procedure main()\n   write(1)\nend\nprocedure new(x)\n   return x.a + x.bar\nend\n' >"$tmp/fields/prog.gcn"
printf 'link nowhere\nprocedure h(x)\n   return x.bar\nend\n' >"$tmp/fields/missing.gcn"
for f in "lib 2" "prog 5" "missing"; do
	set -- $f
	want=${2:+"$2 # no record in this directory, or linked, has a field \"bar\": run-time error 207"}
	got=$("$tmp/lspsession" basic "$tmp/fields/$1.gcn" 1 | "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" diags | grep 'field')
	if [ "$got" != "$want" ]; then
		fail=$((fail + 1))
		echo "FIELDS $1: $got"
	fi
done

# The programs vet was tuned on.
# Icon's, as .icn files, read as Icon (the corpus, a link to each tree)
mkdir -p "$tmp/corpus/src/tests"
[ -d "$here/../icon" ] && ln -s "$here/../icon" "$tmp/corpus/icon"
[ -d "$here/../icn" ] && ln -s "$here/../icn" "$tmp/corpus/icn"
for d in pp sema compile; do ln -s "$here/src/tests/$d" "$tmp/corpus/src/tests/$d"; done
if [ -d "$here/../icon" ]; then
	{
		for d in icon/ipl/progs icon/ipl/gprogs icon/ipl/mprogs icon/ipl/packs icon/ipl/gpacks \
			icon/tests/general icon/tests/samples icon/tests/special icn; do
			[ -d "$tmp/corpus/$d" ] && (cd "$tmp/corpus" && find -L "$d" -name '*.icn')
		done
	} | sort >"$tmp/progs"
	while read -r rel; do
		(cd "$tmp/corpus/$(dirname "$rel")" && "$tmp/gcon" vet "$(basename "$rel")" 2>/dev/null) |
			sed "s|^|$(dirname "$rel")/|"
	done <"$tmp/progs" >"$tmp/corpus.out"
	golden corpus "$tmp/corpus.out"
	echo "vet: $(wc -l <"$tmp/progs" | tr -d ' ') programs, $(wc -l <"$tmp/corpus.out" | tr -d ' ') findings"
fi

# Every file of the corpus: no crash.
{
	find -L "$tmp/corpus" -name '*.icn' -not -path '*/.git/*'
	find "$here/lib" "$here/progs" "$here/experiments" "$here/vm/tests" "$here/src/tests" -name '*.gcn'
} | sort >"$tmp/list"
work() {
	while read -r f; do
		(cd "$(dirname "$f")" && "$tmp/gcon" vet -icon95 "$(basename "$f")") >/dev/null 2>"$2.err"
		s=$?
		if grep -Eq "Sanitizer|runtime error" "$2.err" || [ $s -gt 2 ]; then
			echo "CRASH $f (status $s)"
		else
			echo ok
		fi
	done <"$1" >"$2"
}
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
awk -v n="$jobs" -v d="$tmp" '{ print > (d "/part" (NR % n)) }' "$tmp/list"
for part in "$tmp"/part*; do
	work "$part" "$part.res" &
done
wait
cat "$tmp"/part*.res >"$tmp/results"
grep '^CRASH' "$tmp/results"
crashes=$(grep -c '^CRASH' "$tmp/results")
echo "vet: $(wc -l <"$tmp/list" | tr -d ' ') corpus files, $crashes crashes"
fail=$((fail + crashes))
[ "$update" ] && echo "vet: golden files rewritten"
[ $fail -eq 0 ]
