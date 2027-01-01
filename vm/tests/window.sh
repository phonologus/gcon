#!/bin/sh
# Window tests: these open real windows (briefly), so they need a
# display, and a display server ($GCONGRAPHICS, by default the one
# build.sh installed, ../libexec/gcon-graphics; without one it says so
# and checks nothing). Each window/NAME.gcn runs with ICONSDL_TEST_EVENTS
# set from NAME.script (the server pushes those keystrokes and clicks
# into the window as it opens); its standard output and error must
# match NAME.std. NAME.env, if present, holds VAR=value lines added to
# its environment. Most come from icon-sdl's sdl/tests/win, whose
# expected output is iconx's.
#
#   tests/window.sh [name ...]
#
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout).
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -O1 -o "$tmp/timeout" "$here/tests/timeout.c" || exit 2
src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
fi
GCONROOT=${GCONROOT:-$src}
export GCONROOT
export GCONGRAPHICS=${GCONGRAPHICS:-$src/libexec/gcon-graphics}
if [ ! -x "$GCONGRAPHICS" ]; then
	echo "window: no display server ($GCONGRAPHICS): not checked"
	exit 0
fi
case $("$GCONGRAPHICS" -version 2>/dev/null) in
*X11*) [ -n "${DISPLAY:-}" ] || { echo "window: no X display (DISPLAY): not checked"; exit 0; } ;;
*Wayland*) [ -n "${WAYLAND_DISPLAY:-}" ] || { echo "window: no Wayland compositor (WAYLAND_DISPLAY): not checked"; exit 0; } ;;
*headless*) echo "window: the headless server has no windows: not checked"; exit 0 ;;
esac
export GCONVM=${GCONVM:-$here/bin/gcon-vm}
all=
if [ $# -eq 0 ]; then
	set -- $(cd "$here/tests/window" && ls *.gcn | sed 's/\.gcn$//')
	all=1
fi
pass=0 fail=0
cd "$tmp" || exit 2
for n; do
	[ "$n" = vib ] && continue
	# the X11 and Wayland servers have no clipboard yet
	[ "$n" = clipboard ] && case $("$GCONGRAPHICS" -version) in *X11* | *Wayland*) continue ;; esac
	d=$here/tests/window
	cp "$d/$n.gcn" .
	script=""
	[ -f "$d/$n.script" ] && script=$(cat "$d/$n.script")
	envs=""
	[ -f "$d/$n.env" ] && envs=$(cat "$d/$n.env")
	env $envs ICONSDL_TEST_EVENTS="$script" "$tmp/timeout" 30 "$GCON" run "$n.gcn" >"$n.out" 2>&1 ||
		echo "exit status $?" >>"$n.out"
	if cmp -s "$d/$n.std" "$n.out"; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		echo "FAIL $n"
		diff "$d/$n.std" "$n.out" | head -10
	fi
done
# vib, ported to Gcon (../progs/vib), when no names are given or "vib"
# is one: it opens window/vib/busy.gcn, which lacks ui_atts, saves it
# (meta-s) and quits (meta-q); the file vib wrote must be
# window/vib/busy.std, its geometry left out (each server's fonts size
# the labels).
case " $* " in
*" vib "*) dovib=1 ;;
*) dovib=$all ;;
esac
if [ "$dovib" ]; then
	d=$here/tests/window/vib
	mkdir -p vib && cp "$d/busy.gcn" vib/
	if ! (cd "$src/progs/vib" && "$GCON" build -o "$tmp/vibprog" vib.gcn) >vib.out 2>&1; then
		fail=$((fail + 1))
		echo "FAIL vib: not built"
		head -5 vib.out
	else
		(cd vib && ICONSDL_TEST_EVENTS="key:alt+s key:alt+q" "$tmp/timeout" 30 "$GCONVM" "$tmp/vibprog" busy.gcn) >vib.out 2>&1
		echo "exit status $?" >>vib.out
		sed "s/:[0-9]*,[0-9]*,[0-9]*,[0-9]*:/:x,y,w,h:/" vib/busy.gcn >>vib.out
		if cmp -s "$d/busy.std" vib.out; then
			pass=$((pass + 1))
		else
			fail=$((fail + 1))
			echo "FAIL vib"
			diff "$d/busy.std" vib.out | head -10
		fi
	fi
fi
echo "window: $pass pass, $fail fail"
[ $fail -eq 0 ]
