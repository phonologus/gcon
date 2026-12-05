#!/bin/sh
# native.sh: a Gcon program built as a native executable, the spike of
# design.md's "Decision (Sean, 2026-12-05): a native back end through
# C". The program is built by self/build.gcn, which also writes it as C
# (self/cgen.gcn); the C is compiled with $CC and linked with gcon-vm's
# runtime as a library (vm/src but main.c), each rebuilt when its
# sources change, in native/build (native/build-san with -san).
#
#   native/native.sh [-fast | -san] FILE.gcn OUT
#
# -fast builds at -O1, without link-time optimisation, for tests (in
# native/build-fast); -san builds both under the address and undefined-behaviour
# sanitizers. $GCON is the gcon whose build information and library
# are used (default bin/gcon); KEEPC=FILE keeps the generated C.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
gcon=${GCON:-$here/bin/gcon}
cc=${CC:-cc}
opt="-O2 -flto"
san=
if [ "${1:-}" = -fast ]; then
	san=-fast opt=-O1
	shift
elif [ "${1:-}" = -san ]; then
	san=-san opt="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all"
	shift
fi
[ $# = 2 ] || { echo "usage: native.sh [-fast | -san] FILE.gcn OUT" >&2; exit 2; }
src=$1 out=$2
case $out in /*) ;; *) out=$(pwd)/$out ;; esac
b=$here/native/build$san
mkdir -p "$b"

# The runtime, as a library.
lib=$b/libgcon-vm.a
if [ ! -f "$lib" ] || [ -n "$(find "$here/vm/src" -newer "$lib" -name '*.[ch]')" ]; then
	rm -rf "$b/o"
	mkdir -p "$b/o"
	for f in "$here"/vm/src/*.c; do
		case $f in */main.c) continue ;; esac
		# shellcheck disable=SC2086
		$cc -std=gnu11 $opt -ffp-contract=off -Wall -Wextra -I"$here/deps/stb" \
			-c -o "$b/o/$(basename "$f" .c).o" "$f"
	done
	rm -f "$lib"
	ar rcs "$lib" "$b"/o/*.o
fi

# The builder.
if [ ! -x "$b/builder" ] || [ -n "$(find "$here/self" -newer "$b/builder" -name '*.gcn')" ]; then
	IPATH=$here/self "$gcon" build -o "$b/builder" "$here/self/build.gcn"
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=$(dirname "$src") f=$(basename "$src")
case $f in # Icon 9.5, as the benchmarks give it: presented as Gcon
*.icn)
	mkdir "$tmp/src"
	sh "$here/tools/asgcn.sh" "$src" "$tmp/src/${f%.icn}.gcn"
	d=$tmp/src f=${f%.icn}.gcn
	;;
esac
# gcon build's information (its version, the symbols it predefines)
(cd "$d" && "$gcon" build -o "$tmp/ref" "$f")
info=$("$gcon" dis "$tmp/ref" | sed -n 's/^info \(predefined\): /\1=/p')
ver=$("$gcon" dis "$tmp/ref" | sed -n 's/^info gcon: /gcon=/p')
(cd "$d" && "$b/builder" -root "$here" -info "$ver" -info "$info" -c "$tmp/prog.c" -o "$tmp/prog" "$f")
[ -z "${KEEPC:-}" ] || cp "$tmp/prog.c" "$KEEPC"
# compiled, then linked: one step with -g leaves a .dSYM beside OUT (macOS)
# shellcheck disable=SC2086
$cc -std=gnu11 $opt -ffp-contract=off -Wall -Wextra -Wno-unused-label -I"$here/vm/src" \
	-c -o "$tmp/prog.o" "$tmp/prog.c"
# shellcheck disable=SC2086
$cc $opt -o "$out" "$tmp/prog.o" "$lib" -lm
