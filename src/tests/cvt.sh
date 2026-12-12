#!/bin/sh
# gcon cvt's test (built here with the address and undefined-behaviour
# sanitizers):
#
#   - Golden: each directory of src/tests/cvt, its .icn files converted
#     as one set: the report, the exit status and every file written,
#     recorded in src/tests/cvt/NAME.golden; and the command's flags and
#     errors, in src/tests/cvt/cli.golden.
#   - The Icon Program Library beside the checkout (../icon/ipl),
#     converted whole: no sanitizer finding, exit status 1 (it has
#     links to what Gcon dropped), and the 42 files Gcon's library
#     ported by hand (lib/gcon) come out as the port has them, but for
#     the port's own lines (its provenance blocks, and keysyms'
#     _X_KEYSYMS, which cvt reports).
#   - gcon run of whole Icon 9.5 programs, each directory of
#     src/tests/cvtbuild: output, errors and status, in NAME.golden.
#   - The programs vm/tests/expected.sh runs (Icon's tests and the
#     IPL's programs) converted by cvt (CVT=1), against their
#     recordings.
#
#   src/tests/cvt.sh            check
#   src/tests/cvt.sh -update    rewrite the golden files
set -u
export ASAN_OPTIONS=detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}
here=$(cd "$(dirname "$0")/../.." && pwd)
gold=$here/src/tests/cvt
update=
[ "${1:-}" = -update ] && update=1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
	-DGCON_VERSION='"test"' -I"$here/vm/src" -o "$tmp/gcon" "$here"/src/*.c "$here/vm/src/gen_tables.c" || exit 2
GCONROOT=$here
export GCONROOT
unset IPATH LPATH
LC_ALL=C
export LC_ALL
fail=0

# golden NAME: compares (or records) NAME.golden with the output in g.out
golden() {
	want=$gold/$1.golden
	if [ "$update" ]; then
		cp "$tmp/g.out" "$want"
	elif ! cmp -s "$want" "$tmp/g.out"; then
		fail=$((fail + 1))
		echo "GOLDEN $1"
		diff "$want" "$tmp/g.out" | head -10
	fi
}

for d in "$gold"/*/; do
	name=$(basename "$d")
	rm -rf "$tmp/c" && cp -R "$d" "$tmp/c"
	(cd "$tmp/c" && "$tmp/gcon" cvt .) >"$tmp/g.out" 2>&1
	echo "status $?" >>"$tmp/g.out"
	(cd "$tmp/c" && find . -name '*.gcn' | sort) | while read -r f; do
		printf '\n==> %s <==\n' "${f#./}"
		cat "$tmp/c/$f"
	done >>"$tmp/g.out"
	golden "$name"
done

# the command line
{
	cd "$gold/with"
	for args in "" "-x" "-o" "../directives.golden" "nosuch.icn" "-n with.icn" "-o $tmp/o with.icn" "-o $tmp/o with.icn" "-f -o $tmp/o with.icn"; do
		echo "\$ gcon cvt $args" | sed "s|$tmp|TMP|g"
		# shellcheck disable=SC2086
		"$tmp/gcon" cvt $args >"$tmp/cli.out" 2>&1
		s=$?
		sed "s|$tmp|TMP|g" "$tmp/cli.out"
		echo "status $s"
	done
} >"$tmp/g.out" 2>&1
golden cli


# gcon run of a whole Icon 9.5 program (cvt_program): each directory of
# src/tests/cvtbuild, its main.icn run there with IPATH its lib: the
# output, errors and status, in src/tests/cvtbuild/NAME.golden; nothing
# written beside the sources.
if [ -x "$here/libexec/gcon-vm" ]; then
	for d in "$here"/src/tests/cvtbuild/*/; do
		name=$(basename "$d")
		rm -rf "$tmp/c" && cp -R "$d" "$tmp/c"
		(cd "$tmp/c" && IPATH=$tmp/c/lib "$tmp/gcon" run main.icn) >"$tmp/g.out" 2>&1
		echo "status $?" >>"$tmp/g.out"
		(cd "$d" && find . | sort) >"$tmp/before"
		(cd "$tmp/c" && find . | sort) >"$tmp/after"
		cmp -s "$tmp/before" "$tmp/after" || { fail=$((fail + 1)); echo "FAIL cvtbuild/$name: files written beside the sources"; }
		golden "../cvtbuild/$name"
	done
	# gcon build of a .icn main file names the program without ".icn",
	# as gcon help build says, and it prints what gcon run printed
	d=$(ls -d "$here"/src/tests/cvtbuild/*/ | head -1)
	rm -rf "$tmp/c" && cp -R "$d" "$tmp/c"
	(cd "$tmp/c" && IPATH=$tmp/c/lib "$tmp/gcon" run main.icn) >"$tmp/r.out" 2>&1
	if ! (cd "$tmp/c" && IPATH=$tmp/c/lib "$tmp/gcon" build main.icn) || [ ! -x "$tmp/c/main" ]; then
		fail=$((fail + 1)); echo "FAIL gcon build main.icn: no program main"
	elif (cd "$tmp/c" && ./main) >"$tmp/b.out" 2>&1; ! cmp -s "$tmp/r.out" "$tmp/b.out"; then
		fail=$((fail + 1)); echo "FAIL gcon build main.icn: main does not print as gcon run main.icn"
	fi
fi

ipl=$here/../icon/ipl
if [ -d "$ipl" ]; then
	"$tmp/gcon" cvt -o "$tmp/ipl" "$ipl" >"$tmp/ipl.notes" 2>"$tmp/ipl.err"
	s=$?
	if [ $s -ne 1 ] || [ -s "$tmp/ipl.err" ]; then
		fail=$((fail + 1))
		echo "FAIL the IPL: status $s"
		head -5 "$tmp/ipl.err"
	fi
	# the hand port: the port's provenance block, keysyms' and vtext's
	# _X_KEYSYMS, and bevel's change (2026-12-07: no cache of clones),
	# are its own
	(cd "$here/lib/gcon" && find . -name '*.gcn' ! -name gcon.gcn ! -name unicode.gcn | sort) >"$tmp/port"
	nport=0
	while read -r f; do
		f=${f#./}
		src=$(find "$tmp/ipl/procs" "$tmp/ipl/gprocs" "$tmp/ipl/gincl" -name "${f##*/}" | head -1)
		case $f in gincl/keysyms.gcn | gprocs/vtext.gcn | gprocs/bevel.gcn) continue ;; esac
		nport=$((nport + 1))
		if [ -z "$src" ] || diff "$src" "$here/lib/gcon/$f" | grep '^[<>]' |
			grep -v -e "^> #   Gcon's port" -e '^> #   [a-z/]*\.icn, from Icon 9\.5' -e '^> #$' -e '^> ####' | grep -q .; then
			fail=$((fail + 1))
			echo "FAIL the port: $f differs from cvt's"
		fi
	done <"$tmp/port"
	echo "cvt: the IPL converted ($(grep -c . "$tmp/ipl.notes") notes), the port checked ($nport files)"
	if [ -x "$here/vm/bin/gcon-vm" ]; then
		CVT=1 GCON=$tmp/gcon sh "$here/vm/tests/expected.sh" >"$tmp/exp.out" 2>&1 || fail=$((fail + 1))
		tail -20 "$tmp/exp.out"
	fi
fi
[ $fail -eq 0 ] || { echo "cvt: $fail failed"; exit 1; }
echo "cvt: ok"
