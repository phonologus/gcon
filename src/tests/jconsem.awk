# jconsem.awk: Jcon's ast_sem decoration, from the syntax tree its
# translator writes as JSON with -pretty (one member per line), in
# inferdump's form (src/tests/inferdump.c): for each expression
#
#   LINE COL Kind used_as boundedness needs results yields reachable escapes
#
# and for each procedure "LINE COL Proc escapes". Only coordinates in
# the file named by -v file=NAME are written.
#
#   awk -v file=NAME -f jconsem.awk NAME.json

function indent(s) { match(s, /^ */); return RLENGTH }
function strval(s) { sub(/^[^:]*:"/, "", s); sub(/",?$/, "", s); return s }

# the start of an object: its kind, at its members' indent
/"type":"[A-Za-z_]+",?$/ && !/Semantics|Coordinate|NodeReference/ {
	k = indent($0)
	kind[k] = strval($0)
	line[k] = ""
	next
}
/^ *"coord":\{"type":"Coordinate"/ {
	k = indent($0)
	c = $0
	f = c; sub(/.*"file":"/, "", f); sub(/".*/, "", f)
	l = c; sub(/.*"line":/, "", l); sub(/,.*/, "", l)
	col = c; sub(/.*"column":/, "", col); sub(/}.*/, "", col)
	if (f == file) { line[k] = l; column[k] = col } else line[k] = ""
	next
}
/^ *"semantics":\{$/ {
	insem = 1
	semk = indent($0)
	split("", fld)
	esc = ""
	next
}
insem && /^ *"escapes":\[\]/ {
	done()
	next
}
insem && /^ *"escapes":\[$/ {
	inesc = 1
	next
}
inesc && /^ *\]/ {
	inesc = 0
	done()
	next
}
inesc {
	e = $0
	gsub(/[ ",]/, "", e)
	esc = esc == "" ? e : esc "," e
	next
}
insem && /^ *"[a-z_]+":"/ && indent($0) == semk + 1 {
	n = $0
	sub(/^ *"/, "", n)
	sub(/".*/, "", n)
	fld[n] = strval($0)
	next
}

function done() {
	insem = 0
	if (line[semk] == "")
		return
	if (kind[semk] == "ProcDecl") {
		# only fail, return and suspend, as gcon's procedure escapes
		e = ""
		n = split(esc, a, ",")
		for (i = 1; i <= n; i++)
			if (a[i] == "fail" || a[i] == "return" || a[i] == "suspend")
				e = e == "" ? a[i] : e "," a[i]
		print line[semk], column[semk], "Proc", (e == "" ? "-" : e)
		return
	}
	if (!("results" in fld))
		return
	print line[semk], column[semk], kind[semk], fld["used_as"], fld["boundedness"], fld["needs"], \
		fld["results"], fld["yields"], fld["reachable"], (esc == "" ? "-" : esc)
}
