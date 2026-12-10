# censusjoin.awk REPORT CENSUS: step 3b of infer (design/design.md,
# "Proposed (Sean, 2026-12-10): `infer`"). REPORT is gcon build
# -infer's (src/inferprog.c), CENSUS the census of a run of that
# program (vm/src/census.c, -DGCON_CENSUS), joined by procedure, its
# file and the instruction's index. Writes "measure count" lines, the
# executions behind step 3a's verdicts and step 3c's types, and "bad
# ..." lines where the run contradicts a verdict:
#
# - a census site with no instruction in the report;
# - a call whose callee is known (a procedure or function), where the
#   run called another;
# - a resume of a call that can only fail (or restore &pos and fail)
#   that succeeded;
# - an operand of a kind its static type (3c) does not have.
#
# Types: an oper's arguments, a call's (not its callee), an assign's
# value, as the census records them; a site is monomorphic statically
# if each operand's type is one kind (typed.static.iconc: were string
# invocation as iconc has it, reaching only what is declared invocable;
# typed.static.null: each one kind, or one kind or null), dynamically
# if every signature the run recorded has the same kinds (a record's
# type a kind of its own; integers, small or large, one).
BEGIN { FS = "\t" }
function kind(d) {
	if (d ~ /^record /) return "R:" substr(d, 8)
	if (d ~ /^proc /) return "p"
	if (d ~ /^fn /) return "f"
	if (d == "int" || d == "big") return "i"
	if (d in K) return K[d]
	return "?" d
}
function member(k, st,    n, a, j) {
	n = split(st, a, "|")
	for (j = 1; j <= n; j++)
		if (a[j] == k || (a[j] == "R:*" && k ~ /^R:/))
			return 1
	return 0
}
FNR == 1 && FNR == NR {
	split("null n real r string s cset c uset u kset k list l table t set $ rectype T coexp C file F external x", kk, " ")
	for (j = 1; j < 30; j += 2) K[kk[j]] = kk[j + 1]
}
FNR == NR {
	if ($0 ~ /^proc /) {
		split($0, w, " ")
		key = w[2] SUBSEP w[3]
		next
	}
	if ($0 !~ /^ +[0-9]+ /)
		next
	split($0, w, " ")
	idx = w[1]
	have[key, idx] = 1
	line = $0
	if ((i = index(line, " :: ")) > 0) {
		tl = substr(line, i + 4)
		NULLMONO[key, idx] = tl ~ / null:mono$/
		sub(/ null:(mono|poly)$/, "", tl)
		ICONCMONO[key, idx] = tl ~ / iconc:mono$/
		sub(/ iconc:(mono|poly)$/, "", tl)
		if ((j = index(tl, " => ")) > 0)
			tl = substr(tl, 1, j - 1) # the result's type
		nt = split(tl, tt, " ")
		NTY[key, idx] = nt - 1
		for (j = 1; j < nt; j++) TY[key, idx, j] = tt[j]
		MONO[key, idx] = tt[nt] == "mono"
		line = substr(line, 1, i - 1)
	}
	i = index(line, " | ")
	if (!i)
		next
	note = substr(line, i + 3)
	m = split(note, f, " ")
	cls = f[1]; name = ""
	if ((j = index(cls, ":")) > 0) { name = substr(cls, j + 1); cls = substr(cls, 1, j - 1) }
	r = "unknown"; cc = 0
	for (k = 2; k <= m; k++) {
		if (f[k] ~ /^(unknown|at_most_one|restore|any_number)$/) r = f[k]
		if (f[k] == "ccall") cc = 1
	}
	CLS[key, idx] = cls; NAME[key, idx] = name; RES[key, idx] = r; CC[key, idx] = cc
	next
}
{
	key = $1 SUBSEP $2; idx = $3; op = $6; n = $8; succ = $9; nsig = $12
	S["dispatches"] += n
	if (!((key, idx) in have)) {
		printf "bad no-instruction %s %s %s %s\n", $1, $2, idx, op
		next
	}
	if (op == "call") {
		cls = CLS[key, idx]
		S["calls"] += n
		S["calls." cls] += n
		if (cls == "proc") {
			S["calls.proc.ccall"] += n * CC[key, idx]
		}
		if (cls == "proc" || cls == "func") {
			want = (cls == "proc" ? "proc " : "fn ") NAME[key, idx]
			for (k = 13; k < NF; k += 2) {
				c = $(k + 1)
				if ((j = index(c, ", ")) > 0) c = substr(c, 1, j - 1)
				if (c != want)
					printf "bad callee %s %s %s: %s, not %s\n", $1, $2, idx, c, want
			}
		}
	}
	if (op == "resume") {
		r = RES[key, idx]
		S["resumes"] += n
		S["resumes." r] += n
		if ((r == "at_most_one" || r == "restore") && succ > 0)
			printf "bad resumed %s %s %s: %s, %d successes\n", $1, $2, idx, r, succ
	}
	if ((op == "oper" || op == "call" || op == "assign") && (key, idx) in NTY) {
		nt = NTY[key, idx]
		skip = op == "oper" ? 0 : 1 # a call's callee, an assign's variable
		S["typed"] += n
		if (MONO[key, idx])
			S["typed.static"] += n
		if (ICONCMONO[key, idx])
			S["typed.static.iconc"] += n
		if (NULLMONO[key, idx])
			S["typed.static.null"] += n
		dyn = nsig <= 8
		first = ""
		for (k = 13; k < NF; k += 2) {
			nd = split($(k + 1), d, ", ")
			sig = ""
			if (nd - skip != nt || length($(k + 1)) >= 63) { # truncated, or 8 operands at most
				S["typed.unchecked"] += $k
				dyn = 0
				continue
			}
			for (j = 1; j <= nt; j++) {
				kd = kind(d[j + skip])
				sig = sig " " kd
				if (!member(kd, TY[key, idx, j]))
					printf "bad type %s %s %s %s operand %d: %s, not in %s\n", $1, $2, idx, op, j, kd, TY[key, idx, j]
			}
			if (first == "")
				first = sig
			else if (sig != first)
				dyn = 0
		}
		if (dyn)
			S["typed.dynamic"] += n
		if (dyn && MONO[key, idx])
			S["typed.both"] += n
	}
}
END { for (k in S) printf "%s %d\n", k, S[k] }
