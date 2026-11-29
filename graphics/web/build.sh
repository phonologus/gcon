#!/bin/sh
# Build gcon-graphics-web, the display server whose windows are in a
# web browser (../design/design.md, "The web server"): ../src/main.c
# (the protocol reader) and ../src/xcolors.c, with gcon's own rasterizer
# (../raster) and X's misc-fixed fonts, as the headless server has them,
# over webplat.c's HTTP server and page.html (compiled in). Needs a C
# compiler and POSIX threads alone. The binary is left in
# ../bin/gcon-graphics-web. $CC and $CFLAGS are passed on.
set -eu
cd "$(dirname "$0")"
CC=${CC:-cc}
deps=../../deps
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sha256() { { sha256sum "$1" 2>/dev/null || shasum -a 256 "$1"; } | awk '{print $1; exit}'; }
grep -v '^#' "$deps/deps.lock" | awk 'index($1, "fixed/") == 1' | while read -r name ver sha url; do
	[ "$(sha256 "$deps/$name")" = "$sha" ] ||
		{ echo "web/build.sh: deps/$name does not match deps/deps.lock" >&2; exit 1; }
done
sh ../raster/bdf2c.sh "$deps"/fixed/*.bdf >"$tmp/fixedfonts.inc"
# page.html as a C string
awk 'BEGIN { print "static const char page_html[] =" }
{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); print "\"" $0 "\\n\"" }
END { print ";" }' page.html >"$tmp/page.inc"
mkdir -p ../bin
# shellcheck disable=SC2086 # the flags are a list
$CC -std=c11 -O2 -Wall -Wextra ${CFLAGS:-} -I../src -I../raster -I"$tmp" \
	-o ../bin/gcon-graphics-web.new ../src/main.c ../src/xcolors.c ../raster/raster.c \
	../raster/rcanvas.c ../raster/rfont.c webplat.c -lm -lpthread
mv ../bin/gcon-graphics-web.new ../bin/gcon-graphics-web
echo "web/build.sh: built bin/gcon-graphics-web"
