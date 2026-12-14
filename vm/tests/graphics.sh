#!/bin/sh
# Runs tests/graphics.gcn (graphics on a hidden canvas, so no display is
# needed) and compares its output with tests/graphics.std. Needs gcon
# ($GCON, or built from $GCONSRC, default this checkout) and a display
# server: $GCONGRAPHICS, by default the one build.sh installed
# (../libexec/gcon-graphics); without one it says so and checks nothing.
# The X11 server's fonts are X's, so its output is tests/graphics-x11.std,
# the headless server's misc-fixed, tests/graphics-headless.std, and
# fontconfig's (DejaVu Sans for sans: Debian's fonts-dejavu-core) for the
# SDL server off macOS and the Wayland server, tests/graphics-fontconfig.std;
# GRAPHICSSTD names other expected output. Then tests/leak.gcn: closed
# windows, clones and all, freed in gcon-vm and the server; and
# tests/scale.gcn, ScaleArea and ToneArea, against tests/scale.std; and
# tests/orient.gcn, images turned upright by EXIF, against orient.std.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [ -z "${GCON:-}" ]; then
	src=$(cd "${GCONSRC:-$here/..}" && pwd)
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c"
	GCON=$tmp/gcon
fi
# the default server, or (as gcon-vm falls back) the headless one where
# that is the X11 server and there is no X display
if [ -z "${GCONGRAPHICS:-}" ]; then
	GCONGRAPHICS=$here/../libexec/gcon-graphics
	case $("$GCONGRAPHICS" -version 2>/dev/null) in
	*X11*) [ -n "${DISPLAY:-}" ] || GCONGRAPHICS=$here/../libexec/gcon-graphics-headless ;;
	esac
fi
export GCONGRAPHICS
unset GCONANTIALIAS # the default (on), whatever the user's
if [ ! -x "$GCONGRAPHICS" ]; then
	echo "graphics: no display server ($GCONGRAPHICS): not checked"
	exit 0
fi
# the X11 server's fonts are X's
case $("$GCONGRAPHICS" -version 2>/dev/null) in
*X11*) GRAPHICSSTD=${GRAPHICSSTD:-$here/tests/graphics-x11.std} ;;
*headless*) GRAPHICSSTD=${GRAPHICSSTD:-$here/tests/graphics-headless.std} ;;
*SDL*) [ "$(uname)" = Darwin ] || GRAPHICSSTD=${GRAPHICSSTD:-$here/tests/graphics-fontconfig.std} ;;
*Wayland*) GRAPHICSSTD=${GRAPHICSSTD:-$here/tests/graphics-fontconfig.std} ;;
esac
cp "$here/tests/graphics.gcn" "$tmp"
(cd "$tmp" && "$GCON" build -o graphics graphics.gcn)
(cd "$tmp" && "$vm" ./graphics >out 2>&1) || true
# leak.gcn: windows closed while clones hold them, freed (2026-12-07)
cp "$here/tests/leak.gcn" "$tmp"
(cd "$tmp" && "$GCON" build -o leak leak.gcn)
(cd "$tmp" && "$vm" ./leak >leak.out 2>&1) || true
fail=0
if [ "$(cat "$tmp/leak.out")" != "leak: done" ]; then
	echo "graphics: leak: FAIL"
	cat "$tmp/leak.out"
	fail=1
fi
# scale.gcn: Gcon's ScaleArea and ToneArea (2026-12-14), the same pixels
# from every server
cp "$here/tests/scale.gcn" "$tmp"
(cd "$tmp" && "$GCON" build -o scale scale.gcn)
(cd "$tmp" && "$vm" ./scale >scale.out 2>&1) || true
if ! diff "$here/tests/scale.std" "$tmp/scale.out"; then
	echo "graphics: scale: FAIL"
	fail=1
fi
# orient.gcn: images read upright by their EXIF orientation (2026-12-14)
cp "$here/tests/orient.gcn" "$tmp"
(cd "$tmp" && "$GCON" build -o orient orient.gcn)
(cd "$tmp" && "$vm" ./orient >orient.out 2>&1) || true
if ! diff "$here/tests/orient.std" "$tmp/orient.out"; then
	echo "graphics: orient: FAIL"
	fail=1
fi
if diff "${GRAPHICSSTD:-$here/tests/graphics.std}" "$tmp/out"; then
	[ $fail = 0 ] && echo "graphics: pass"
else
	echo "graphics: FAIL"
	exit 1
fi
exit $fail
