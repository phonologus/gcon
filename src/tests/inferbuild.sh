#!/bin/sh
# inferbuild.sh: step 2 of infer (design/design.md, "Proposed (Sean,
# 2026-12-10): `infer`"): gcon build -infer over the IPL's programs.
# Each program is built with and without -infer, and must be the same
# byte for byte (Instr.src is not encoded); every instruction of the
# report must have the expression it was compiled from; and a call
# instruction's expression must be a call, or what gcon compiles as one
# (!x, x ! y, to, a generator keyword).
#
#   src/tests/inferbuild.sh [FILE.icn ...]
#
# Needs bin/gcon built from this checkout (./build.sh).
here=$(cd "$(dirname "$0")/../.." && pwd)
root=$(cd "$here/../icon" && pwd) || exit 2
gcon=$here/bin/gcon
[ -x "$gcon" ] || { echo "inferbuild.sh: no $gcon (run ./build.sh)" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
IPATH="$root/ipl/procs $root/ipl/gprocs"
LPATH="$root/ipl/incl $root/ipl/gincl"
export IPATH LPATH
[ $# -eq 0 ] && set -- "$root"/ipl/progs/*.icn
fail=0 n=0 skip=0
for f in "$@"; do
	b=$(basename "$f" .icn)
	cp "$f" "$tmp/$b.icn"
	if ! (cd "$tmp" && "$gcon" build -o "a.$b" "$b.icn") >/dev/null 2>&1; then
		skip=$((skip + 1))
		continue
	fi
	n=$((n + 1))
	if ! (cd "$tmp" && "$gcon" build -infer -o "b.$b" "$b.icn") >"$tmp/err" 2>&1; then
		echo "FAIL $f: -infer: $(head -1 "$tmp/err")"
		fail=$((fail + 1))
		continue
	fi
	if ! cmp -s "$tmp/a.$b" "$tmp/b.$b"; then
		echo "FAIL $f: -infer changes the built program"
		fail=$((fail + 1))
	fi
	awk -v f="$f" '
		/^ +[0-9]+ / {
			k = ""
			for (i = 3; i <= NF; i++)
				if ($i ~ /^:/) { k = $(i + 1); break }
			if (k == "-") { printf "FAIL %s: no expression: %s\n", f, $0; bad = 1 }
			else if ($2 == "call" && k !~ /^(Call|Unop|Binop|ToBy|Key)$/) {
				printf "FAIL %s: a call from %s: %s\n", f, k, $0; bad = 1
			}
		}
		END { exit bad }' "$tmp/b.$b.infer" || fail=$((fail + 1))
	rm -f "$tmp/a.$b" "$tmp/b.$b" "$tmp/b.$b.infer" "$tmp/$b.icn"
done
echo "inferbuild.sh: $n programs, $fail failing, $skip not built"
[ "$fail" -eq 0 ]
