#!/bin/sh
# Text in windows: UTF-8 in a Gcon program (tests/utext.gcn), Latin-1 in an
# Icon 9.5 one (tests/utextlatin.icn), and the picture the two draw of the
# same text, compared; and the vidgets' text field (tests/textfield.gcn).
# Hidden canvases, so no display is needed. Needs gcon
# ($GCON, default ../bin/gcon) and a display server ($GCONGRAPHICS, default
# the one build.sh installed); without one it says so and checks nothing.
# The X11 and headless servers draw Latin-1 alone yet ("?" for the rest): tests/utext-latin1.std.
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
*X11* | *headless*) std=$here/tests/utext-latin1.std ;;
*) std=$here/tests/utext.std ;;
esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp "$here/tests/utext.gcn" "$here/tests/utextlatin.icn" "$here/tests/textfield.gcn" "$tmp"
cd "$tmp"
"$GCON" build -o utext utext.gcn
"$GCON" build -o utextlatin utextlatin.icn
"$GCON" build -o textfield textfield.gcn
{
	"$vm" ./utext 2>&1 || true
	"$vm" ./utextlatin 2>&1 || true
	if cmp -s utext.gif utextlatin.gif; then echo "pictures: the same"; else echo "pictures: DIFFERENT"; fi
} >out
"$vm" ./textfield >textfield.out 2>&1 || true
if diff "$std" out && diff "$here/tests/textfield.std" textfield.out; then
	echo "utext: pass"
else
	echo "utext: FAIL"
	exit 1
fi
