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
# Where gcon departs from icont by a ruling (design/book.md), FILE.book.std
# (and .book.err, .book.exit) record gcon's run, and FILE.std iconx's.
# With GCON naming gicon (src/tests/gicon.sh), only those programs run,
# built as FILE.icn, and are compared with iconx's.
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
book=1 # gcon follows the book; gicon, icont
[ "$(basename "$GCON")" = gicon ] && book=
td=$here/tests/programs
if [ $# -gt 0 ]; then
	for n in "$@"; do ls "$td/$n".gcn "$td/traceback/$n".gcn 2>/dev/null; done
else
	ls "$td"/*.gcn "$td"/traceback/*.gcn
fi >"$tmp/list"
if [ -z "$book" ]; then # gicon: the programs where gcon departs
	while read -r f; do [ -f "${f%.*}.book.std" ] && echo "$f"; done <"$tmp/list" >"$tmp/list2"
	mv "$tmp/list2" "$tmp/list"
fi
pass=0 fail=0 skip=0
while read -r f; do
	base=${f%.*} ext=${f##*.}
	name=$(basename "$base")
	d=$tmp/run/$name
	rm -rf "$d" && mkdir -p "$d"
	if [ -z "$book" ]; then
		ext=icn
		cp "$f" "$d/$name.icn" && cp -R "$td/lib/." "$d/"
	else
		cp "$f" "$d/" && cp -R "$td/lib/." "$d/"
	fi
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
	if [ -z "$book" ]; then # gicon built FILE.icn: the recordings name FILE.gcn
		for x in "$tmp/out" "$tmp/err"; do
			LC_ALL=C sed "s/$name\.icn/$name.gcn/g" "$x" >"$x.g" && mv "$x.g" "$x"
		done
	fi
	std=$base.std err=$base.err ex=$base.exit
	if [ "$book" ] && [ -f "$base.book.std" ]; then # gcon's run, by a ruling
		std=$base.book.std
		[ -f "$base.book.err" ] && err=$base.book.err
		[ -f "$base.book.exit" ] && ex=$base.book.exit
	fi
	want=0
	[ -f "$ex" ] && want=$(tr -d ' \n' <"$ex")
	ok=true
	cmp -s "$tmp/out" "$std" || ok=false
	[ "$status" = "$want" ] || ok=false
	if [ -f "$err" ] && ! cmp -s "$tmp/err" "$err"; then ok=false; fi
	if $ok; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		echo "FAIL $name (status $status, want $want)"
		if [ "${VERBOSE:-}" ]; then
			diff -a "$std" "$tmp/out" | head -${VERBOSE}
			[ -f "$err" ] && diff -a "$err" "$tmp/err" | head -${VERBOSE}
			head -5 "$tmp/err"
		fi
	fi
done <"$tmp/list"
echo "programs: $pass pass, $fail fail, $skip not built"
[ "$fail" -eq 0 ]
