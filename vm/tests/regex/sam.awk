# sam.awk: what sam -d printed (the first file) against regex.gcn's (the
# second), case by case: passed over are sam's list overflow, and an empty
# match at an edge of the text, which sam, searching round the end, misses
function done() {
	if (n == "")
		return
	if (FNR == NR || first) {
		sam[n] = s
		return
	}
	if (sam[n] ~ /overflow/ || sam[n] == s)
		return
	split(sam[n], a, "|")
	split(s, b, "|")
	if ((a[1] != b[1] && b[1] !~ /,/ && b[1] != "none") || (a[2] != b[2] && b[2] !~ /,/ && b[2] != "none"))
		return
	print "regex: sam: " what
	print "\tsam   " sam[n]
	print "\tregex " s
	bad = 1
}
FNR == 1 && NR != 1 { first = 1; done(); first = 0; n = ""; s = "" }
FNR == NR {
	if (FNR == 1)
		sub(/^ -\. */, "")
	sub(/\?search$/, "none")
	if ($0 == "?changed files")
		next
	if (match($0, /@@[0-9]+$/)) {
		s = s substr($0, 1, RSTART - 1)
		done()
		n = substr($0, RSTART + 2)
		s = ""
		next
	}
}
FNR != NR && match($0, /## [0-9]+ /) {
	s = s substr($0, 1, RSTART - 1)
	done()
	what = substr($0, RSTART + 3)
	n = what + 0
	s = ""
	next
}
{ s = s $0 "|" }
END { if (NR == FNR) exit 1; done(); exit bad }
