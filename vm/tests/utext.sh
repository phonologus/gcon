#!/bin/sh
# Text in windows: UTF-8 in a Gcon program (tests/utext.gcn), Latin-1 in an
# Icon 9.5 one (tests/utextlatin.icn), and the picture the two draw of the
# same text, compared. Hidden canvases, so no display is needed. Needs gcon
# ($GCON, default ../bin/gcon) and a display server ($GCONGRAPHICS, default
# the one build.sh installed); without one it says so and checks nothing.
# The X11, headless, SDL and Wayland servers draw Latin-1 alone yet ("?"
# for the rest): tests/utext-latin1.std.
#
#   tests/utext.sh
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
GCON=${GCON:-$here/../bin/gcon}
GCONGRAPHICS=${GCONGRAPHICS:-$here/../libexec/gcon-graphics}
vm=${VM:-$here/../libexec/gcon-vm}
export GCONGRAPHICS
if [ ! -x "$GCONGRAPHICS" ]; then
	echo "utext: no display server ($GCONGRAPHICS): not checked"
	exit 0
fi
case $("$GCONGRAPHICS" -version 2>/dev/null) in
*Cocoa* | *macOS*) std=$here/tests/utext.std ;;
*) std=$here/tests/utext-latin1.std ;;
esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp "$here/tests/utext.gcn" "$here/tests/utextlatin.icn" "$tmp"
cd "$tmp"
"$GCON" build -o utext utext.gcn
"$GCON" build -o utextlatin utextlatin.icn
{
	"$vm" ./utext 2>&1 || true
	"$vm" ./utextlatin 2>&1 || true
	if cmp -s utext.gif utextlatin.gif; then echo "pictures: the same"; else echo "pictures: DIFFERENT"; fi
} >out
if diff "$std" out; then
	echo "utext: pass"
else
	echo "utext: FAIL"
	exit 1
fi
