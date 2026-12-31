#!/bin/sh
# bdf2c.sh: C tables (bdf.h's BdfFont) of BDF fonts whose glyphs all fill
# the cell, on standard output: bdffonts[], nbdffonts. Each file's name,
# without .bdf, names its font (7x13B: B bold, O oblique).
#
#   sh bdf2c.sh file.bdf ...
set -eu
[ $# -gt 0 ] || { echo "usage: bdf2c.sh file.bdf ..." >&2; exit 2; }
echo "/* Written by graphics/raster/bdf2c.sh from $(for f; do basename "$f"; done | tr '\n' ' ')*/"
echo '#include "bdf.h"'
n=0
names=
for f; do
	name=$(basename "$f" .bdf)
	id=$(echo "$name" | tr -c 'A-Za-z0-9\n' '_')
	awk -v name="$name" -v id="$id" '
		function die(s) { print "bdf2c.sh: " name ": " s >"/dev/stderr"; bad = 1; exit 1 }
		BEGIN { last = -1; printf "static const unsigned char bits_%s[] = {", id }
		$1 == "PIXEL_SIZE" { pixel = $2 }
		$1 == "FONT_ASCENT" { ascent = $2 }
		$1 == "FONT_DESCENT" { descent = $2 }
		$1 == "ENCODING" {
			enc = $2 + 0
			if (enc <= last || enc > 65535) die("character " enc " out of order")
			last = enc
		}
		$1 == "DWIDTH" { dw = $2 }
		$1 == "BBX" {
			if (!n) { w = $2; h = $3; yo = $5 }
			if ($2 != w || $3 != h || $4 != 0 || $5 != yo || dw != w) die("character " enc " does not fill the cell")
		}
		$1 == "BITMAP" { inbits = 1; rows = 0; next }
		$1 == "ENDCHAR" {
			if (rows != h) die("character " enc " has " rows " rows")
			inbits = 0
			codes = codes (n++ % 16 ? " " : "\n\t") enc ","
			if (length(codes) > 2000) { code[++nc] = codes; codes = "" }
			next
		}
		inbits {
			line = "\n\t"
			for (i = 1; i < length($1); i += 2)
				line = line "0x" substr($1, i, 2) ","
			printf "%s", rows++ ? substr(line, 3) : line
		}
		END {
			if (bad) exit 1
			printf "\n};\nstatic const unsigned short code_%s[] = {", id
			for (i = 1; i <= nc; i++)
				printf "%s", code[i]
			printf "%s\n};\n", codes
			b = name ~ /B$/; o = name ~ /O$/
			printf "#define FONT_%s {\"%s\", %d, %d, %d, %d, %d, %d, %d, %d, %d, code_%s, bits_%s}\n", \
				id, name, pixel, ascent, descent, b, o, w, h, yo, n, id, id
		}
	' "$f"
	names="$names FONT_$id,"
	n=$((n + 1))
done
echo "static const BdfFont bdffonts[] = {$names };"
echo "enum { nbdffonts = $n };"
