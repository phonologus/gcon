#!/bin/sh
# Gcon's changes to the Icon Program Library in lib/ipl, applied by
# tools/ipl/update.sh after it copies a fresh IPL (and safe to run again:
# a change already made is left alone). Each change replaces a line of
# upstream's that must occur exactly once; if upstream has changed so
# that it does not, the script stops and says so, for the change to be
# looked at again. Each change is marked "gcon:" in the file, and the
# changed files are listed in lib/ipl/UPSTREAM.
#
#   tools/ipl/patch.sh
#
# The keys: icon-sdl's changes (github.com/phonologus/icon-sdl, branch
# sdl-graphics), as icon95 made them, with Gcon's names: Gcon predefines
# _GCON_GRAPHICS, not _X_WINDOW_SYSTEM, and its keys are X keysyms, so
# the key names are defined under _X_KEYSYMS, which either symbol
# defines:
#
#   gincl/keysyms.icn  defines _X_KEYSYMS and names the keys under it
#   gprocs/vtext.icn   tests _X_KEYSYMS for the keypad keys
#
# vib builds its prototypes with gicon build, not icont, which a gicon
# installation lacks:
#
#   gpacks/vib/vibdefn.icn  BUILDPROTO runs gicon build
#
# And the C functions on Haiku, whose stdio.h no longer shows FILE's
# fields: fpoll asks Haiku's C library for the input it has buffered by
# __freadahead, as it asks musl's (2026-12-12, reported by Jason Martin;
# icon95 v1.0.8's change):
#
#   cfuncs/fpoll.c     __freadahead on Haiku
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ipl=$(cd "$here/../../lib/ipl" && pwd)
changed=""

# change FILE OLD NEW REASON: replace the line OLD of FILE (exactly once)
# with the lines of file NEW, unless NEW's first line is already there.
change() {
	f=$ipl/$1
	first=$(sed -n 1p "$3")
	if grep -qxF -- "$first" "$f"; then
		echo "patch.sh: $1: already changed ($4)"
		return
	fi
	n=$(grep -cxF -- "$2" "$f" || true)
	if [ "$n" != 1 ]; then
		echo "patch.sh: $1: expected the line '$2' once, found it $n times:" >&2
		echo "patch.sh: upstream has changed; look at this change again" >&2
		exit 1
	fi
	awk -v old="$2" -v new="$3" '
		$0 == old { while ((getline l < new) > 0) print l; close(new); next }
		{ print }' "$f" >"$f.new"
	mv "$f.new" "$f"
	case " $changed " in *" $1 "*) ;; *) changed="$changed $1" ;; esac
	echo "patch.sh: $1: $4"
}

tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT

cat >"$tmp" <<'EOF'
# gcon: _X_KEYSYMS: keys are reported as X keysyms. That is so under X,
# and also under Gcon, whose display servers all
# report keys exactly as X does. (tools/ipl/patch.sh)
$ifdef _X_WINDOW_SYSTEM
$define _X_KEYSYMS
$endif
$ifdef _GCON_GRAPHICS
$define _X_KEYSYMS
$endif

$ifdef _X_KEYSYMS
EOF
change gincl/keysyms.icn '$ifdef _X_WINDOW_SYSTEM' "$tmp" \
	"key names under _X_KEYSYMS (X or Gcon)"

cat >"$tmp" <<'EOF'
# gcon: the keypad keys are X keysyms under _X_KEYSYMS (tools/ipl/patch.sh)
$ifndef _X_KEYSYMS
EOF
change gprocs/vtext.icn '$ifndef _X_WINDOW_SYSTEM' "$tmp" \
	"keypad keys under _X_KEYSYMS"

cat >"$tmp" <<'EOF'
# gcon: prototypes are built by gicon build (tools/ipl/patch.sh)
      $define BUILDPROTO ("gicon build -o " || PROTOEXE || " " || PROTOFILE)
EOF
change gpacks/vib/vibdefn.icn '      $define BUILDPROTO ("icont -s -o" || PROTOEXE || " " || PROTOFILE)' "$tmp" \
	"vib's prototypes built by gicon build"

printf '%s\n' '#if defined(_MUSL) || defined(__HAIKU__)	/* gcon: Haiku hides FILE (tools/ipl/patch.sh) */' >"$tmp"
change cfuncs/fpoll.c '#if defined(_MUSL)' "$tmp" "stdio_ext.h on Haiku"
printf '%s\n' '#if defined(__GLIBC__)					/* new GCC library (gcon: not Haiku) */' >"$tmp"
change cfuncs/fpoll.c '#if defined(__GLIBC__) || defined(__HAIKU__)		/* new GCC library */' "$tmp" "glibc's FILE only for glibc"
printf '%s\n' '#elif defined(_MUSL) || defined(__HAIKU__)		/* MUSL library (gcon: and Haiku) */' >"$tmp"
change cfuncs/fpoll.c '#elif defined(_MUSL)					/* MUSL library */' "$tmp" "__freadahead on Haiku"

# Record the changed files in UPSTREAM (below the upstream hashes).
up=$ipl/UPSTREAM
for f in $changed; do
	grep -qx "patched $f" "$up" || echo "patched $f" >>"$up"
done
