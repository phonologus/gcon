#!/bin/sh
# inferbuild.sh: step 2 of infer (design/design.md, "Proposed (Sean,
# 2026-12-10): `infer`"): gcon build -infer over the IPL's programs.
# Each program is built with and without -infer, and must be the same
# byte for byte (Instr.src is not encoded); every instruction of the
# report must have the expression it was compiled from; and a call
# instruction's expression must be a call, or what gcon compiles as one
# (!x, x ! y, to, a generator keyword). Step 3a, on two small programs
# (below): the callee of each call and what resuming it can do.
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
# Step 3a's verdicts on calls (src/inferprog.c, calls_new), on two small
# programs: fx, each kind of callee, known or not, and what resuming
# it can do; hole, variable(s) with s not a constant, which may assign
# any global string invocation can find. Each program must run, and
# its procedures' and calls' verdicts be these.
norm='/^proc / { keep = $3 !~ /^gcon\.gcn$/; if (keep) print; next }
keep && / call :/ { sub(/^ *[0-9]+ call :/, ""); n = split($0, a, " [|] "); split(a[1], b, " "); sub(/ :: .*/, "", a[n]); print b[1], a[n] }'
cat >"$tmp/fx.gcn" <<'END'
global g, h, k, c
record r(a)
procedure main(args)
   local s, x
   g := one
   write(one(1), r(1).a)
   every write(gen(2))
   every write(find("a", "banana"))
   "abc" ? { tab(2); ="b"; move(1) }
   every write(1 to 2, !"ab")
   write(g(1))
   variable("h") := 1
   write(h(5))
   write("one"(1))
   c := create 1
   write(viaco(c), callsco(c))
   x := one
   write(x(1))
end
procedure one(n)
   return n
end
procedure gen(n)
   suspend 1 to n
end
procedure viaco(c)
   return @c
end
procedure callsco(c)
   return viaco(c)
end
END
cat >"$tmp/fx.want" <<'END'
proc callsco fx.gcn | reaches@
30 proc:viaco at_most_one
proc gen fx.gcn | suspends
24 op:to any_number
proc main fx.gcn | reaches@ reachesunknown
6 proc:one at_most_one ccall
6 record:r at_most_one
6 func:write at_most_one
7 proc:gen any_number
7 func:write at_most_one
8 func:find any_number
8 func:write at_most_one
9 func:tab restore
9 op:u= restore
9 func:move restore
10 op:to any_number
10 op:u! any_number
10 func:write at_most_one
11 unknown unknown
11 func:write at_most_one
12 func:variable at_most_one
13 unknown unknown
13 func:write at_most_one
14 proc:one bystring at_most_one ccall
14 func:write at_most_one
16 proc:viaco at_most_one
16 proc:callsco at_most_one
16 func:write at_most_one
18 unknown unknown
18 func:write at_most_one
proc one fx.gcn | ccall
proc viaco fx.gcn | reaches@
END
cat >"$tmp/hole.gcn" <<'END'
global k
procedure main()
   local s
   s := "k"
   variable(s) := 2
   write(k(1), one(1))
end
procedure one(n)
   return n
end
END
cat >"$tmp/hole.want" <<'END'
proc main hole.gcn | reachesunknown
5 hole:variable unknown
6 hole unknown
6 hole:one unknown
6 hole:write unknown
proc one hole.gcn | ccall
END
for p in fx hole; do
	if ! (cd "$tmp" && "$gcon" build -infer "$p.gcn" && "./$p") >"$tmp/err" 2>&1; then
		echo "FAIL $p.gcn: $(tail -1 "$tmp/err")"
		fail=$((fail + 1))
	elif ! awk "$norm" "$tmp/$p.infer" | diff "$tmp/$p.want" - >"$tmp/diff"; then
		echo "FAIL $p.gcn: verdicts differ:"
		cat "$tmp/diff"
		fail=$((fail + 1))
	fi
done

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
