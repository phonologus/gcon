#!/bin/sh
# Presents Icon 9.5 source as Gcon, for the tests that check gcon against
# Icon's own corpus and oracles (icont, iconx): Gcon reads only .gcn
# files, and Icon 9.5 is nearly a subset of Gcon (design.md, "Decision
# (Sean, 2026-12-04): Gcon links no .icn at all", and "Step 4"). Copies
# SRC, a file or a directory tree, to DST: each FILE.icn as FILE.gcn,
# its $include lines naming .icn files renamed to match, and in a
# directory kept beside it too (as data: a test may read its own
# source); every other file as it is.
#
#   tools/asgcn.sh SRC DST
#
# With -names FILE..., it instead renames, in place, the source file
# names in iconx's and icont's messages in each FILE ("File x.icn;",
# "in x.icn", "x.icn:", trace lines' "x.icn   :"), for output recorded
# from Icon 9.5 to compare with gcon's.
set -eu
LC_ALL=C # sources and recordings need not be UTF-8
export LC_ALL
if [ "${1:-}" = -names ]; then
	shift
	for f; do
		sed -E -e 's/(File [A-Za-z0-9_./-]+)\.icn([;:])/\1.gcn\2/g' \
			-e 's/( in [A-Za-z0-9_./-]+)\.icn$/\1.gcn/' \
			-e 's/^([A-Za-z0-9_./-]+)\.icn( *:)/\1.gcn\2/' "$f" >"$f.asgcn"
		mv "$f.asgcn" "$f"
	done
	exit 0
fi
[ $# -eq 2 ] || { echo "usage: asgcn.sh SRC DST | asgcn.sh -names FILE..." >&2; exit 2; }
src=$1 dst=$2
# conv FROM TO: one .icn file as .gcn
conv() {
	sed -E 's/^([[:space:]]*\$include[[:space:]]*"[^"]*)\.icn"/\1.gcn"/' "$1" >"$2"
}
if [ -d "$src" ]; then
	mkdir -p "$dst"
	(cd "$src" && find . -type d) | while read -r d; do mkdir -p "$dst/$d"; done
	(cd "$src" && find . -type f -not -path '*/.git/*') | while read -r f; do
		case $f in
		*.icn) conv "$src/$f" "$dst/${f%.icn}.gcn" && cp "$src/$f" "$dst/$f" ;;
		*) cp "$src/$f" "$dst/$f" ;;
		esac
	done
else
	case $src in
	*.icn) conv "$src" "$dst" ;;
	*) cp "$src" "$dst" ;;
	esac
fi
