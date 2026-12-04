#!/bin/sh
# The program tests: gcon's (tests/programs, tests/programs/traceback),
# whose expected output, exit status and, for some, standard error were
# recorded from iconx (as .icn files; the names in them are the .gcn
# files' now). Each is built by gcon as FILE in a directory of
# its own, with tests/programs/lib beside it, and run there as ./FILE by
# gcon-vm, with FILE.args as its arguments and FILE.dat as its standard
# input. Programs gcon cannot build (translation-error tests) are
# skipped.
#
#   tests/programs.sh [name ...]    # default: all
#
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout).
# TIMEOUT (seconds, default 10) limits each.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" || exit 2
src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
	export GCONROOT="${GCONROOT:-$src}"
fi
td=$here/tests/programs
if [ $# -gt 0 ]; then
	for n in "$@"; do ls "$td/$n".gcn "$td/traceback/$n".gcn 2>/dev/null; done
else
	ls "$td"/*.gcn "$td"/traceback/*.gcn
fi >"$tmp/list"
pass=0 fail=0 skip=0
while read -r f; do
	base=${f%.*} ext=${f##*.}
	name=$(basename "$base")
	d=$tmp/run/$name
	rm -rf "$d" && mkdir -p "$d"
	cp "$f" "$d/" && cp -R "$td/lib/." "$d/"
	if ! (cd "$d" && "$GCON" build -o "$name" "$name.$ext") >/dev/null 2>&1; then
		skip=$((skip + 1))
		continue
	fi
	args=
	[ -f "$base.args" ] && args=$(cat "$base.args")
	in=/dev/null
	[ -f "$base.dat" ] && in=$base.dat
	# shellcheck disable=SC2086
	(cd "$d" && "$tmp/timeout" "${TIMEOUT:-10}" "$vm" "./$name" $args <"$in" >"$tmp/out" 2>"$tmp/err")
	status=$?
	want=0
	[ -f "$base.exit" ] && want=$(tr -d ' \n' <"$base.exit")
	ok=true
	cmp -s "$tmp/out" "$base.std" || ok=false
	[ "$status" = "$want" ] || ok=false
	if [ -f "$base.err" ] && ! cmp -s "$tmp/err" "$base.err"; then ok=false; fi
	if $ok; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		echo "FAIL $name (status $status, want $want)"
		if [ "${VERBOSE:-}" ]; then
			diff -a "$base.std" "$tmp/out" | head -${VERBOSE}
			[ -f "$base.err" ] && diff -a "$base.err" "$tmp/err" | head -${VERBOSE}
			head -5 "$tmp/err"
		fi
	fi
done <"$tmp/list"
echo "programs: $pass pass, $fail fail, $skip not built"
[ "$fail" -eq 0 ]
