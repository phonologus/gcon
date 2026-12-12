#!/bin/sh
# Runs programs on gcon-vm and compares each with its recorded run:
# standard output, standard error and exit status, kept in
# tests/expected/SUITE/NAME.out and NAME.err (SUITE is the program's
# directory and its parent, as "tests-general"). FILE.dat beside a
# program, if present, is its standard input. Each program is Icon 9.5,
# built as it is (gcon build of a .icn program: design/design.md,
# "Decision (Sean, 2026-12-05): Gcon builds Icon 9.5 through gcon
# cvt"), linking Arizona's Icon Program Library as it is
# (../../icon/ipl/procs, incl, as IPATH and LPATH).
#
#   tests/expected.sh [file.icn | dir] ...          check (default:
# ../../icon/tests/general
#                                                   ../../icon/ipl/progs)
#   tests/expected.sh -accept file.icn ...          record gcon-vm
#
# The recordings were made from gcon's Go VM while it was the reference
# (the tag go-reference), each program run twice: a program whose two
# runs differ (table order, times), that did not finish within 10
# seconds, or that gcon cannot build is marked NAME.skip with the
# reason, and not checked. Where gcon-vm differs from the Go VM by
# decision (features the Go VM lacked), its run is recorded instead
# (-accept), and the reason added to tests/expected/ACCEPTED; new
# programs are recorded the same way, once their runs are checked
# against iconx. TIMEOUT (seconds, default 10) limits each run. The runs
# were recorded on macOS: one that shows the host (its tools' messages,
# "Macintosh" in &features) is marked NAME.macos with the reason, and
# skipped elsewhere.
#
# With CVT set, each directory is copied and converted by gcon cvt
# instead, writing .gcn files, with the IPL's procs and incl it links,
# and the .gcn files built; the names of the sources in what they
# print, .gcn, are read as .icn (src/tests/cvt.sh).
# A program whose run as Gcon differs from its run as Icon (it shows
# Gcon's functions or errors) has that run recorded as NAME.gcn.out
# (and NAME.gcn.err), which CVT compares with instead.
#
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout).
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
exp=$here/tests/expected
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" || exit 2
mode=check
case "${1:-}" in
-accept) mode=accept; shift ;;
esac
if [ -z "${GCON:-}" ]; then
	src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
	export GCONROOT="${GCONROOT:-$src}"
fi
t=${TIMEOUT:-10}
src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
ipl=$here/../../icon/ipl
if [ -d "$ipl" ] && [ "${CVT:-}" ]; then
	mkdir -p "$tmp/ipl"
	cp -R "$ipl/procs" "$ipl/incl" "$tmp/ipl/"
	IPATH=$tmp/ipl/procs LPATH=$tmp/ipl/incl
	export IPATH LPATH
elif [ -d "$ipl" ]; then
	IPATH=$(cd "$ipl/procs" && pwd) LPATH=$(cd "$ipl/incl" && pwd)
	export IPATH LPATH
fi
[ $# -gt 0 ] || set -- "$here/../../icon/tests/general" "$here/../../icon/ipl/progs"
for arg in "$@"; do
	if [ -d "$arg" ]; then find "$arg" -name '*.icn'; else echo "$arg"; fi
done | sort >"$tmp/list"

pass=0 fail=0 skip=0 none=0 recorded=0

# run DIR NAME OUT VM...: build NAME.icn (NAME.gcn, with CVT) in DIR and
# run it in a fresh directory as ./NAME, output in OUT.out and OUT.err
# (with the status). Status 2: not built; 142: timed out.
run() {
	d=$1 name=$2 o=$3
	shift 3
	w=$tmp/w && rm -rf "$w" && mkdir -p "$w"
	in=/dev/null
	[ -f "$d/$name.dat" ] && in=$d/$name.dat
	if ! (cd "$d" && "$GCON" build -o "$w/$name" "$name.$ext") >/dev/null 2>&1; then
		return 2
	fi
	(cd "$w" && "$tmp/timeout" "$t" "$@" "./$name" <"$in" >"$o.out" 2>"$o.err")
	s=$?
	if [ "${CVT:-}" ]; then # the sources' names, the .icn files'
		for x in "$o.out" "$o.err"; do
			LC_ALL=C sed 's/\.gcn\([^A-Za-z0-9_]\)/.icn\1/g; s/\.gcn$/.icn/' "$x" >"$x.icn" && mv "$x.icn" "$x"
		done
	fi
	echo "status $s" >>"$o.err"
	[ $s -eq 142 ] && return 142
	return 0
}

while read -r f; do
	d=$(cd "$(dirname "$f")" && pwd)
	name=$(basename "$f" .icn)
	suite=$(basename "$(dirname "$d")")-$(basename "$d")
	ext=icn
	# CVT: the directory copied and converted by gcon cvt, once
	if [ "${CVT:-}" ]; then
		ext=gcn
		g=$tmp/src/$suite
		if [ ! -d "$g" ]; then
			mkdir -p "$tmp/src"
			cp -R "$d" "$g"
			"$GCON" cvt -f "$tmp/ipl/procs" "$tmp/ipl/incl" "$g" >>"$tmp/cvt.notes" 2>&1
			[ $? -le 1 ] || echo "gcon cvt failed on $d" >&2
		fi
		d=$g
	fi
	e=$exp/$suite/$name
	case $mode in
	accept)
		mkdir -p "$exp/$suite"
		if run "$d" "$name" "$tmp/c" "$vm"; then
			rm -f "$e.skip"
			cp "$tmp/c.out" "$e.out"
			cp "$tmp/c.err" "$e.err"
			recorded=$((recorded + 1))
			echo "accepted $suite/$name"
		else
			echo "could not run $f" >&2
			fail=$((fail + 1))
		fi
		;;
	check)
		if [ -f "$e.skip" ] || { [ -f "$e.macos" ] && [ "$(uname)" != Darwin ]; }; then
			skip=$((skip + 1))
			continue
		fi
		if [ ! -f "$e.out" ]; then
			none=$((none + 1))
			[ "${VERBOSE:-}" ] && echo "unrecorded $f"
			continue
		fi
		rs=0
		run "$d" "$name" "$tmp/c" "$vm" || rs=$?
		if [ $rs -eq 2 ]; then
			fail=$((fail + 1))
			echo "FAIL $f: not built"
			continue
		fi
		eo=$e.out ee=$e.err
		if [ "${CVT:-}" ]; then
			[ -f "$e.gcn.out" ] && eo=$e.gcn.out
			[ -f "$e.gcn.err" ] && ee=$e.gcn.err
		fi
		if cmp -s "$eo" "$tmp/c.out" && cmp -s "$ee" "$tmp/c.err"; then
			pass=$((pass + 1))
		else
			fail=$((fail + 1))
			echo "FAIL $f"
			if [ "${VERBOSE:-}" ]; then
				diff -a "$eo" "$tmp/c.out" | head -"$VERBOSE"
				diff -a "$ee" "$tmp/c.err" | head -"$VERBOSE"
			fi
		fi
		;;
	esac
done <"$tmp/list"

case $mode in
accept) echo "expected: $recorded accepted from gcon-vm" ;;
check)
	echo "expected: $pass pass, $fail fail, $skip skipped, $none unrecorded"
	[ $fail -eq 0 ] || exit 1
	;;
esac
