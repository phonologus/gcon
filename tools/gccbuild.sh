#!/bin/sh
# gccbuild.sh: build the working tree with -Werror, under the newest GCC
# found and under cc, so that a new compiler's warnings are caught here
# before a user's build shows them (design/development.md, "Warnings").
#
#   tools/gccbuild.sh
#
# The tree (tracked files and untracked ones not ignored, as they are in
# the working tree) is copied to a scratch directory and built there by
# ./build.sh, with CFLAGS=-Werror: by GCC with the X11 and Wayland servers
# where found (GCC cannot read Apple's Cocoa headers; on macOS it needs
# XQuartz), and by cc with the platform's own. Then gcon-vm's sources are
# compiled by each under the interpreter's other builds (GCONVM_GOTO,
# GCONVM_SWITCH, GCON_QUICKFAIL; vm/tests/vmbuilds.sh runs them).
#
# The GCC is $GCC, else the highest gcc-N on PATH (Homebrew's), else gcc
# if it is GCC (on macOS it is Apple's clang). The checkout is not
# touched. Exits 1 if any build fails or warns.
set -u
top=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

isgcc() { "$1" --version 2>/dev/null | grep -q 'Free Software Foundation'; }
gcc=${GCC:-}
if [ -z "$gcc" ]; then
	best=0
	IFS=:
	for d in $PATH; do
		for g in "$d"/gcc-[0-9] "$d"/gcc-[0-9][0-9]; do
			[ -x "$g" ] || continue
			n=${g##*/gcc-}
			[ "$n" -gt "$best" ] && best=$n gcc=$g
		done
	done
	unset IFS
	[ -z "$gcc" ] && command -v gcc >/dev/null 2>&1 && gcc=gcc
fi
if [ -z "$gcc" ] || ! isgcc "$gcc"; then
	echo "gccbuild: no GCC found (set GCC, or install one: brew install gcc)" >&2
	exit 1
fi

# copy TO: the working tree's files, as they are, into TO
copy() {
	mkdir -p "$1"
	(cd "$top" && git ls-files --cached --others --exclude-standard |
		while IFS= read -r f; do [ -f "$f" ] && printf '%s\n' "$f"; done |
		tar -cf - -T -) | (cd "$1" && tar -xf -)
}

status=0
# build NAME CC [FLAGS]: ./build.sh in a copy of the tree, by CC
build() {
	copy "$tmp/$1"
	# shellcheck disable=SC2086 # the flags are a list
	if (cd "$tmp/$1" && CC=$2 CFLAGS=-Werror ./build.sh ${3:-}) >"$tmp/$1.log" 2>&1; then
		echo "gccbuild: $1: built ($("$2" --version | head -1))"
	else
		echo "gccbuild: $1: FAILS"
		grep -E 'error|warning' "$tmp/$1.log" | head -20
		status=1
	fi
}
# variants NAME CC: gcon-vm's sources by CC under each other build
variants() {
	for d in GCONVM_GOTO GCONVM_SWITCH GCON_QUICKFAIL; do
		for f in "$top"/vm/src/*.c; do
			"$2" -std=gnu11 -O2 -ffp-contract=off -Wall -Wextra -Werror -D$d \
				-I"$top/deps/stb" -c -o "$tmp/v.o" "$f" 2>&1 ||
				{ echo "gccbuild: $1 -D$d: $(basename "$f") FAILS"; status=1; }
		done
	done
	echo "gccbuild: $1: vm builds compiled (GCONVM_GOTO GCONVM_SWITCH GCON_QUICKFAIL)"
}

servers=
for s in Wayland X11; do
	lower=$(echo "$s" | tr 'A-Z' 'a-z')
	CC=$gcc sh "$top/graphics/$lower/build.sh" -check && servers="$servers --with$s"
done
if [ -z "$servers" ] && sh "$top/graphics/cocoa/build.sh" -check; then
	echo "gccbuild: GCC cannot build the Cocoa server, and no Xlib is found (XQuartz)" >&2
	exit 1
fi
build gcc "$gcc" "$servers"
variants gcc "$gcc"
if isgcc cc; then
	echo "gccbuild: cc is GCC: built once"
else
	build cc cc
	variants cc cc
fi
exit $status
