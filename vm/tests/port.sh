#!/bin/sh
# The IPL's port (lib/gcon, lib/gcon/gprocs, lib/gcon/gincl): each
# program of tests/port, a .gcn file linking the port, run on a hidden
# canvas by the headless display server (gcon-graphics-headless, built
# here unless $GCONGRAPHICS names one), and its output compared with
# PROGRAM.std; and, where icon95 is found ($ICON95, else ../icon95 beside
# the checkout, built), with icon95's run of the same program as a .icn
# file, linking Arizona's IPL, on icon95's headless server: the same
# vidgets must draw the same pixels (design.md, "Gcon links no .icn at
# all"). Needs gcon ($GCON, or built from $GCONSRC, default this
# checkout).
#
#   tests/port.sh            check
#   tests/port.sh -update    record each PROGRAM.std from gcon's run
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
update=
[ "${1:-}" = -update ] && update=1
src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
	export GCONROOT="${GCONROOT:-$src}"
fi
if [ -z "${GCONGRAPHICS:-}" ]; then
	sh "$src/graphics/headless/build.sh" >/dev/null || exit 2
	GCONGRAPHICS=$src/graphics/bin/gcon-graphics-headless
fi
export GCONGRAPHICS
icon95=${ICON95:-$src/../icon95/bin/icon95}
if [ -x "$icon95" ]; then
	ICON95GRAPHICS=${ICON95GRAPHICS:-$(dirname "$icon95")/../libexec/icon95-graphics-headless}
	export ICON95GRAPHICS
else
	icon95=
	echo "port: no icon95 ($src/../icon95/bin/icon95, or \$ICON95): compared only with the recorded runs"
fi
fail=0 n=0
for f in "$here"/tests/port/*.gcn; do
	name=$(basename "$f" .gcn)
	n=$((n + 1))
	d=$tmp/$name
	mkdir -p "$d"
	cp "$f" "$d/$name.gcn"
	if ! (cd "$d" && "$GCON" build -o "$name" "$name.gcn") >"$tmp/out" 2>&1; then
		fail=$((fail + 1))
		echo "FAIL $name: not built"
		head -5 "$tmp/out"
		continue
	fi
	(cd "$d" && "$vm" "./$name") >"$tmp/out" 2>&1
	echo "status $?" >>"$tmp/out"
	if [ "$update" ]; then
		cp "$tmp/out" "$here/tests/port/$name.std"
	elif ! cmp -s "$tmp/out" "$here/tests/port/$name.std"; then
		fail=$((fail + 1))
		echo "FAIL $name: differs from $name.std"
		diff "$here/tests/port/$name.std" "$tmp/out" | head -10
	fi
	[ "$icon95" ] || continue
	e=$tmp/$name.icon95
	mkdir -p "$e"
	cp "$f" "$e/$name.icn"
	(cd "$e" && "$icon95" run "$name.icn") >"$tmp/icon95" 2>&1
	echo "status $?" >>"$tmp/icon95"
	if ! cmp -s "$tmp/icon95" "$tmp/out"; then
		fail=$((fail + 1))
		echo "FAIL $name: differs from icon95's run"
		diff "$tmp/icon95" "$tmp/out" | head -10
	fi
done
echo "port: $n programs, $fail failures"
[ "$update" ] && echo "port: recorded"
[ $fail -eq 0 ]
