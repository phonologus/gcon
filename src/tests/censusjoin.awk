# censusjoin.awk REPORT CENSUS: step 3b of infer (design/design.md,
# "Proposed (Sean, 2026-12-10): `infer`"). REPORT is gcon build
# -infer's (src/inferprog.c), CENSUS the census of a run of that
# program (vm/src/census.c, -DGCON_CENSUS), joined by procedure, its
# file and the instruction's index. Writes "measure count" lines, the
# executions behind step 3a's verdicts, and "bad ..." lines where the
# run contradicts a verdict:
#
# - a census site with no instruction in the report;
# - a call whose callee is known (a procedure or function), where the
#   run called another;
# - a resume of a call that can only fail (or restore &pos and fail)
#   that succeeded.
BEGIN { FS = "\t" }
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
	i = index($0, " | ")
	if (!i)
		next
	note = substr($0, i + 3)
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
	key = $1 SUBSEP $2; idx = $3; op = $6; n = $8; succ = $9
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
}
END { for (k in S) printf "%s %d\n", k, S[k] }
