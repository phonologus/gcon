#!/bin/sh
# unicode.sh: write lib/gcon/unicode.icn, Gcon's unicode module, in Gcon,
# and doc/ref/uclass.md, its page of the classes, from the Unicode
# Character Database vendored in deps/unicode, after checking its
# SHA-256s against deps/deps.lock. Both are committed (src/tests/doc.sh
# checks that they are current); deps/update.sh unicode reruns it; never
# uses the network. design/design.md, "utf8 and unicode" (now gcon and unicode).
#
# uclass(name) produces, as a uset, a general category (L, Lu, Nd, ...;
# a one-letter major category is the union of its subcategories) from
# UnicodeData.txt, or a script (Latin, Greek, Han, ...) from Scripts.txt:
# the names of Go's unicode package. Surrogates, which no uset holds,
# are left out (so Cs is empty). uupper and ulower map by
# UnicodeData.txt's simple case mappings. The module holds the tables
# as uset and string literals.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
deps=$root/deps
sha256() { { sha256sum "$1" 2>/dev/null || shasum -a 256 "$1"; } | awk '{print $1; exit}'; }
grep -v '^#' "$deps/deps.lock" | awk 'index($1, "unicode/") == 1' | while read -r name ver sha url; do
	[ "$(sha256 "$deps/$name")" = "$sha" ] ||
		{ echo "unicode.sh: deps/$name does not match deps/deps.lock" >&2; exit 1; }
done
ver=$(awk '$1 == "unicode/UnicodeData.txt" { print $2 }' "$deps/deps.lock")
out=$root/lib/gcon/unicode.icn
page=$root/doc/ref/uclass.md
if [ "${1:-}" = -o ]; then # tools/unicode.sh -o dir: both files into dir
	out=$2/unicode.icn page=$2/uclass.md
fi
mkdir -p "$(dirname "$out")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# "name lo hi" (decimal) for every category and script range
awk -F';' '
function hex(s,   i, c, v) {
	v = 0
	for (i = 1; i <= length(s); i++) {
		c = index("0123456789ABCDEF", toupper(substr(s, i, 1))) - 1
		v = v * 16 + c
	}
	return v
}
function emit(n, lo, hi) {
	if (hi < 55296 || lo > 57343) { print n, lo, hi; return }
	if (lo >= 55296 && hi <= 57343) { print n, -1, -1; return } # only surrogates: the name, empty
	if (lo < 55296) print n, lo, 55295
	if (hi > 57343) print n, 57344, hi
}
FILENAME ~ /UnicodeData/ {
	cp = hex($1)
	if ($2 ~ /, First>$/) { first = cp; next }
	lo = $2 ~ /, Last>$/ ? first : cp
	emit($3, lo, cp)
	emit(substr($3, 1, 1), lo, cp)
	next
}
{
	sub(/#.*/, "")
	if ($0 ~ /^[ \t]*$/) next
	r = $1; s = $2
	gsub(/[ \t]/, "", r); gsub(/[ \t]/, "", s)
	n = split(r, e, /\.\./)
	emit(s, hex(e[1]), hex(e[n]))
}' "$deps/unicode/UnicodeData.txt" "$deps/unicode/Scripts.txt" |
LC_ALL=C sort -k1,1 -k2,2n >"$tmp/ranges"

# lib/gcon/unicode.icn: the module, in Gcon. Each name's ranges merged
# and written as a uset literal (continued from line to line with "_");
# and the simple case mappings of UnicodeData.txt (fields 13 and 14) as
# two pairs of strings, the characters and what they map to.
awk -F';' '
$13 != "" { up[++nu] = $1; upto_[nu] = $13 }
$14 != "" { lo[++nl] = $1; loto[nl] = $14 }
END {
	for (i = 1; i <= nu; i++) print "U", up[i], upto_[i]
	for (i = 1; i <= nl; i++) print "L", lo[i], loto[i]
}' "$deps/unicode/UnicodeData.txt" >"$tmp/case"
awk -v ver="$ver" -v CASE="$tmp/case" '
function esc(v) { return sprintf("\\[%x]", v) }
function hexv(s,   i, c, v) {
	v = 0
	for (i = 1; i <= length(s); i++) {
		c = index("0123456789ABCDEF", toupper(substr(s, i, 1))) - 1
		v = v * 16 + c
	}
	return v
}
# literal writes a $q...q literal of the pieces p[1..np], continued
# across lines of at most 72 columns
function literal(prefix, q, np,   i, line, out) {
	line = prefix "$" q
	out = ""
	for (i = 1; i <= np; i++) {
		if (length(line) + length(p[i]) > 71) {
			out = out line "_\n"
			line = "      "
		}
		line = line p[i]
	}
	return out line q
}
# A class holds the strings that begin with one of its code points:
# each range of code points a..b is the strings from a up to, but not
# including, the code point after b (U+E000 after U+D7FF, the surrogates
# between; the bytes F4 90 after U+10FFFF). So a letter with its marks,
# one grapheme, is a letter, at the top of a range as at the bottom.
function after(b) { return b == 55295 ? esc(57344) : b == 1114111 ? "\\xf4\\x90" : esc(b + 1) }
function range(a, b) { return "[\"" esc(a) "\", \"" after(b) "\")" }
# setlit writes a ${...} literal of the ranges p[1..np], across lines of
# at most 72 columns
function setlit(prefix, np,   i, line, out) {
	line = prefix "${"
	out = ""
	for (i = 1; i <= np; i++) {
		if (i > 1 && length(line) + length(p[i]) + 3 > 72) {
			out = out line ",\n"
			line = "      " p[i]
		} else
			line = line (i > 1 ? ", " : "") p[i]
	}
	return out line "}"
}
function flush(   s) {
	if (name == "") return
	if (rlo >= 0) p[++np] = range(rlo, rhi)
	cls[++nc] = setlit("   t[\"" name "\"] := ", np)
}
$1 != name { flush(); name = $1; rlo = $2; rhi = $3; np = 0; next }
$2 < 0 { next }
rlo < 0 { rlo = $2; rhi = $3; next }
$2 <= rhi + 1 { if ($3 > rhi) rhi = $3; next }
{ p[++np] = range(rlo, rhi); rlo = $2; rhi = $3 }
END {
	flush()
	while ((getline l < CASE) > 0) {
		split(l, f, " ")
		if (f[1] == "U") { uf[++nu] = esc(hexv(f[2])); ut[nu] = esc(hexv(f[3])) }
		else { lf[++nl] = esc(hexv(f[2])); lt[nl] = esc(hexv(f[3])) }
	}
	q = "\""
	print "############################################################################"
	print "#"
	print "#\tFile:     unicode.icn"
	print "#"
	print "#\tSubject:  Gcon'"'"'s Unicode support: gcon, and the character database"
	print "#"
	print "############################################################################"
	print "#"
	print "#   link unicode gives a file Gcon'"'"'s Unicode support, which Icon 9.5"
	print "#   lacks, and only that file: everything link gcon gives (usets,"
	print "#   ${...}, $\"...\", &U, uset, uchar, uord, uvalid, the step and the"
	print "#   string functions by character), and what needs the Unicode"
	print "#   Character Database:"
	print "#"
	print "#     uclass(name), the uset of a Unicode general category (\"L\", \"Lu\","
	print "#     \"Nd\", ...) or script (\"Latin\", \"Greek\", \"Han\", ...), as Go'"'"'s"
	print "#     unicode package names them;"
	print "#     uupper(s) and ulower(s), s in upper and lower case, by the"
	print "#     database'"'"'s simple mappings."
	print "#"
	print "#   It is written in Gcon, on gcon: the database'"'"'s tables are its"
	print "#   uset and string constants, in a program only if it links unicode."
	print "#   Generated by tools/unicode.sh from the Unicode Character Database"
	print "#   " ver " (UnicodeData.txt, Scripts.txt), which is from Unicode, Inc.,"
	print "#   under the Unicode License v3 (deps/unicode/LICENSE in gcon); do"
	print "#   not edit."
	print "#"
	print "#   Without the link a file is exactly Icon 9.5'"'"'s: those names are"
	print "#   ordinary identifiers, and ${...}, $\"...\" and &U are errors."
	print "#   Each file that uses them links unicode (or, for gcon'"'"'s alone, gcon)"
	print "#   itself, as a Go file imports what it uses; linking it twice links"
	print "#   it once (gcon doc unicode)."
	print "#"
	print "############################################################################"
	print ""
	print "link gcon"
	print ""
	print "# uclass(s) : u                           produce Unicode character class"
	print "#"
	print "# uclass(s) produces the uset of the general category or script s, but"
	print "# fails for any other name: a category of two letters (\"Lu\"), a major"
	print "# category of one, the union of its subcategories (\"L\"), or a script"
	print "# (\"Greek\"): the strings that begin with one of its code points, so"
	print "# that a letter with its marks is a letter. Surrogates, which UTF-8"
	print "# cannot hold, are left out, so \"Cs\" is empty."
	print "#"
	print "# Error:    103 s not string"
	print "# See also: uset(), many() and upto()"
	print "procedure uclass(s) #: Unicode character class"
	print "   static classes"
	print "   initial classes := _classes()"
	print "   s := string(s) | runerr(103, s)"
	print "   return \\classes[s]"
	print "end"
	print ""
	print "# uupper(s1) : s2                         convert to uppercase"
	print "#"
	print "# uupper(s1) produces s1 with each character that has an uppercase"
	print "# form replaced by it, by the Unicode Character Database'"'"'s simple"
	print "# mappings: one character to one, so that \"ß\" stays \"ß\". A byte that"
	print "# is not part of valid UTF-8 is kept."
	print "#"
	print "# Error:    103 s1 not string"
	print "# See also: ulower() and map()"
	print "procedure uupper(s)"
	print "   static t"
	print "   initial t := _casemap(_upperfrom(), _upperto())"
	print "   s := string(s) | runerr(103, s)"
	print "   if *s = 0 | many(&ascii, s) = *s + 1 then"
	print "      return map(s, &lcase, &ucase)"
	print "   return _mapchars(s, t)"
	print "end"
	print ""
	print "# ulower(s1) : s2                         convert to lowercase"
	print "#"
	print "# ulower(s1) produces s1 with each character that has a lowercase form"
	print "# replaced by it, by the Unicode Character Database'"'"'s simple mappings:"
	print "# one character to one. A byte that is not part of valid UTF-8 is"
	print "# kept."
	print "#"
	print "# Error:    103 s1 not string"
	print "# See also: uupper() and map()"
	print "procedure ulower(s)"
	print "   static t"
	print "   initial t := _casemap(_lowerfrom(), _lowerto())"
	print "   s := string(s) | runerr(103, s)"
	print "   if *s = 0 | many(&ascii, s) = *s + 1 then"
	print "      return map(s, &ucase, &lcase)"
	print "   return _mapchars(s, t)"
	print "end"
	print ""
	print "# _mapchars maps the characters of s by the table t."
	print "procedure _mapchars(s, t)"
	print "   local r, c"
	print "   r := \"\""
	print "   s ? while c := tab(unext()) do r ||:= (\\t[c] | c)"
	print "   return r"
	print "end"
	print ""
	print "# _casemap is a table of the characters of from to those of into."
	print "procedure _casemap(from, into)"
	print "   local t, i, j, k, l"
	print "   t := table()"
	print "   i := j := 1"
	print "   while k := unext(from, i) & l := unext(into, j) do {"
	print "      t[from[i:k]] := into[j:l]"
	print "      i := k"
	print "      j := l"
	print "   }"
	print "   return t"
	print "end"
	print ""
	print "# _classes is the table of the classes, by name."
	print "procedure _classes()"
	print "   local t"
	print "   t := table()"
	for (i = 1; i <= nc; i++) print cls[i]
	print "   return t"
	print "end"
	np = 0; for (i = 1; i <= nu; i++) p[++np] = uf[i]; casefn("_upperfrom", np)
	np = 0; for (i = 1; i <= nu; i++) p[++np] = ut[i]; casefn("_upperto", np)
	np = 0; for (i = 1; i <= nl; i++) p[++np] = lf[i]; casefn("_lowerfrom", np)
	np = 0; for (i = 1; i <= nl; i++) p[++np] = lt[i]; casefn("_lowerto", np)
}
function casefn(fn, np) {
	print ""
	print "procedure " fn "()"
	print literal("   return ", "\"", np)
	print "end"
}' "$tmp/ranges" >"$tmp/unicode.icn"
mv "$tmp/unicode.icn" "$out"

# doc/ref/uclass.md, the reference's page of the classes (committed;
# src/tests/doc.sh checks that it is current): each class with the
# number of characters in it, and examples whose output comes from the
# same data, so that gcon doc -test checks the page against the module.
awk -v ver="$ver" '
# cat describes a category (a table: mawk cannot parse a long ?: chain)
function cat(c,   n, i, t) {
	n = split("L=letters;Lu=uppercase letters;Ll=lowercase letters;Lt=titlecase letters;" \
		"Lm=modifier letters;Lo=other letters;M=marks;Mn=nonspacing marks;Mc=spacing marks;" \
		"Me=enclosing marks;N=numbers;Nd=decimal digits;Nl=letter numbers;No=other numbers;" \
		"P=punctuation;Pc=connector punctuation;Pd=dashes;Ps=opening punctuation;" \
		"Pe=closing punctuation;Pi=initial quotes;Pf=final quotes;Po=other punctuation;" \
		"S=symbols;Sm=mathematical symbols;Sc=currency symbols;Sk=modifier symbols;" \
		"So=other symbols;Z=separators;Zs=spaces;Zl=the line separator;" \
		"Zp=the paragraph separator;C=other: control, format, private use;" \
		"Cc=control characters;Cf=format characters;Cs=surrogates (none in a uset);" \
		"Co=private use", t, ";")
	for (i = 1; i <= n; i++)
		if (index(t[i], c "=") == 1)
			return substr(t[i], length(c) + 2)
	return "?"
}
$2 >= 0 { n[$1] += $3 - $2 + 1 }
{ if (!($1 in seen)) { seen[$1] = 1; names[++nn] = $1 }; if (!($1 in n)) n[$1] = 0 }
END {
	print "# Unicode character classes"
	print ""
	print "The general categories and scripts of the Unicode Character Database"
	print "(Unicode " ver "), as usets: `link unicode`, then `uclass(name)`. The"
	print "module is Gcon'"'"'s own (`lib/gcon/unicode.icn`), in Gcon, generated from"
	print "the database; this page is generated with it. The names are those"
	print "of Go'"'"'s `unicode` package."
	print ""
	print "## uclass"
	print ""
	print "```"
	print "uclass(s) : u                           produce Unicode character class"
	print "```"
	print ""
	print "uclass(s) produces the uset of the general category or script s, but"
	print "fails for any other name: a category of two letters (\"Lu\"), a major"
	print "category of one, the union of its subcategories (\"L\"), or a script"
	print "(\"Greek\"): the strings that begin with one of its code points, so that"
	print "a letter with its marks is a letter. Surrogates, which UTF-8 cannot"
	print "hold, are left out, so \"Cs\" is empty. Under `with &graphemes` the"
	print "scanning functions test whole graphemes, under `with &codepoints`"
	print "code points; outside a `with` they read bytes, as everywhere."
	print ""
	print "| Error | |"
	print "|---|---|"
	print "| 103 | s not string |"
	print ""
	print "```icon"
	print "link unicode"
	print ""
	print "procedure main()"
	print "   with &graphemes do"
	print "      \"Ωμέγα, 42 €\" ? while tab(upto(uclass(\"L\"))) do"
	print "         write(tab(many(uclass(\"L\"))))"
	print "   write(member(uclass(\"Nd\"), \"٤\"), \" \", member(uclass(\"Greek\"), \"Ω\"))"
	print "   write(uclass(\"Klingon\") | \"no such class\")"
	print "end"
	print "```"
	print ""
	print "Output:"
	print ""
	print "```"
	print "Ωμέγα"
	print "٤ Ω"
	print "no such class"
	print "```"
	print ""
	print "**See also:** [uset()](unicode.md#uset), [many()](scanning.md#many) and"
	print "[upto()](scanning.md#upto)"
	print ""
	print "## General categories"
	print ""
	print "| Name | Characters | Count |"
	print "|---|---|---:|"
	split("L Lu Ll Lt Lm Lo M Mn Mc Me N Nd Nl No P Pc Pd Ps Pe Pi Pf Po S Sm Sc Sk So Z Zs Zl Zp C Cc Cf Cs Co", order, " ")
	for (i = 1; i in order; i++) {
		iscat[order[i]] = 1
		if (order[i] in seen)
			printf "| `%s` | %s | %d |\n", order[i], cat(order[i]), n[order[i]]
	}
	print ""
	print "## Unicode scripts"
	print ""
	print "| Name | Count |"
	print "|---|---:|"
	for (i = 1; i <= nn; i++)
		if (!(names[i] in iscat))
			printf "| `%s` | %d |\n", names[i], n[names[i]]
}' "$tmp/ranges" >"$tmp/uclass.md"
mv "$tmp/uclass.md" "$page"
echo "wrote lib/gcon/unicode.icn and doc/ref/uclass.md (Unicode $ver)"
