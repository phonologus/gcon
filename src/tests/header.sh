#!/bin/sh
# A built program's header (src/driver.c, header; doc/internals/
# program.md): which runtime it runs on. With stand-ins for each that
# say which ran and with what: $GCONVM; $GCON; the gcon-vm it was built
# with (GCVM); a gcon beside it, only where that is gone (a program
# copied with its gcon); the gcon that built it (GCBIN); gcon on PATH.
# A stale gcon beside the program must not take the place of the
# runtime it was built with.
#
#   src/tests/header.sh
#
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout).
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/gconbin"
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$here/vm/src" -o "$tmp/gconbin/gcon" "$here"/src/*.c "$here/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gconbin/gcon
fi
G=$GCON
unset GCON GCONVM
fail=0

# stand NAME ROLE: a stand-in that prints its role and its arguments
stand() {
	printf '#!/bin/sh\necho "%s $*"\n' "$2" >"$1"
	chmod +x "$1"
}
mkdir -p "$tmp/rec" "$tmp/p" "$tmp/path" "$tmp/env"
stand "$tmp/rec/gcon-vm" "recorded gcon-vm"
stand "$tmp/rec/gcon" "recorded gcon"
stand "$tmp/p/gcon" "gcon beside"
stand "$tmp/path/gcon" "gcon on PATH"
stand "$tmp/env/vm" GCONVM
stand "$tmp/env/gcon" GCON

# the program, its header's recorded paths the stand-ins
printf 'procedure main()\nend\n' >"$tmp/p.gcn"
(cd "$tmp" && "$G" build -o built p.gcn) || exit 2
head -1 "$tmp/built" | grep -q '^#!/bin/sh$' || { echo "header: not a shell header" >&2; exit 1; }
sed -n 2p "$tmp/built" | grep -q '^GCBIN=' && sed -n 3p "$tmp/built" | grep -q '^GCVM=' ||
	{ echo "header: GCBIN and GCVM are not lines 2 and 3" >&2; exit 1; }
{
	echo '#!/bin/sh'
	echo "GCBIN='$tmp/rec/gcon'"
	echo "GCVM='$tmp/rec/gcon-vm'"
	tail -n +4 "$tmp/built"
} >"$tmp/p/prog"
chmod +x "$tmp/p/prog"

# want WHAT ENV...: running ./prog a b, with ENV, runs WHAT
want() {
	what=$1
	shift
	got=$(cd "$tmp/p" && env -i PATH="$tmp/path:/usr/bin:/bin" "$@" ./prog a b 2>&1)
	if [ "$got" != "$what" ]; then
		echo "header: with ${*:-nothing set}: want \"$what\", got \"$got\"" >&2
		fail=1
	fi
}

want "GCONVM ./prog a b" GCONVM="$tmp/env/vm"
want "GCON run ./prog a b" GCON="$tmp/env/gcon"
want "recorded gcon-vm ./prog a b"	# not the gcon beside it
rm "$tmp/rec/gcon-vm"
want "gcon beside run ./prog a b"	# copied, with its gcon
rm "$tmp/p/gcon"
want "recorded gcon run ./prog a b"
rm "$tmp/rec/gcon"
want "gcon on PATH run ./prog a b"
[ $fail = 0 ] && echo "header: 6 cases, 0 problems"
exit $fail
