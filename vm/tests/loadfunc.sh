#!/bin/sh
# loadfunc: tests/argext.c, built against include/icall.h into a
# library as icall.h's are (callbacks left to the executable), is
# loaded and called by tests/loadfunc.gcn, whose output must be
# tests/loadfunc.std. With iconx ($ICONBIN, else tools/iconx/build.sh)
# the same program and library also run on iconx, and any difference
# is shown.
# Needs a C compiler and gcon ($GCON, or built from $GCONSRC, default
# this checkout).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "${GCONSRC:-$here/..}" && pwd)
vm=${VM:-$here/bin/gcon-vm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c"
	GCON=$tmp/gcon
fi
export GCONROOT=$src GCONVM=$vm
CC=${CC:-cc}
cp "$here/include/icall.h" "$here/tests/argext.c" "$here/tests/loadfunc.gcn" "$tmp"
cd "$tmp"
$CC -O2 -fPIC -Wall -Wextra -Werror -c argext.c
case "$(uname -s)" in
Darwin*) $CC -bundle -undefined dynamic_lookup -o argext.so argext.o ;;
*) $CC -shared -fPIC -o argext.so argext.o ;;
esac
"$GCON" build -o loadfunc loadfunc.gcn
./loadfunc ./argext.so >got.out 2>got.err || true
if diff "$here/tests/loadfunc.std" got.out; then
	echo "loadfunc: pass"
else
	cat got.err
	echo "loadfunc: FAIL"
	exit 1
fi
ICONBIN=${ICONBIN:-$(sh "$src/tools/iconx/build.sh" 2>/dev/null || true)}
if [ -x "${ICONBIN:-}/iconx" ]; then
	cp loadfunc.gcn loadfunc.icn
	"$ICONBIN/icont" -s -o loadfunc-x loadfunc.icn
	"$ICONBIN/iconx" ./loadfunc-x ./argext.so >iconx.out 2>/dev/null || true
	if diff iconx.out got.out >diff.out; then
		echo "loadfunc: identical to iconx"
	else
		echo "loadfunc: differences from iconx:"
		cat diff.out
	fi
fi
