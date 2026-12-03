/*
 * Literal tokens decoded (the Go reference's internal/lit): strings and
 * csets, exactly as icont decodes them (getstring in src/common/yylex.h,
 * the table in src/h/esctab.h), and usets, with gcon's \u and \U (a
 * code point); numbers. A string or cset is its bytes, as in Icon 9.5.
 */
#ifndef GCON_LIT_H
#define GCON_LIT_H

#include "util.h"

/* An error decoding a literal: its message may quote the token, NUL
 * bytes and all, so it has a length. Functions return NULL for none. */
typedef struct LitError {
	char *msg;
	size_t len;
} LitError;

/* lit_string decodes a string or cset literal token (quotes included;
 * $"..." takes \[hex] escapes too)
 * into *out (malloc'd, n bytes in *outn). A cset literal is 9.5's: its
 * members are the bytes of its text, decoded as a string's ("..", as in
 * 9.5, is the member "."; ranges are a uset literal's alone). */
LitError *lit_string(const char *tok, size_t n, char **out, size_t *outn);

/* A uset literal's members: the ASCII characters and the bytes from
 * 0x80 in bits, and code-point ranges (each from 0x80, unsorted, as
 * written: the compiler normalizes them). */
typedef struct LitUrange {
	int32_t lo, hi;
} LitUrange;
typedef struct LitUset {
	uint64_t bits[4];
	LitUrange *ranges;
	size_t nranges;
} LitUset;

/* lit_uset decodes a uset literal token, $'...' (the $ included): a
 * UTF-8 character or a \[hex] escape is a code point, any other
 * byte from 0x80 a byte; a range's ends are both code points or both
 * bytes (ASCII is either). */
LitError *lit_uset(const char *tok, size_t n, LitUset *out);

/* A numeric literal: an integer (in i, or big if beyond int64) or a
 * real. */
typedef struct LitNumber {
	int64_t i;
	BigNat big;
	bool isbig;
	double real;
	bool isreal;
} LitNumber;

LitError *lit_number(const char *tok, size_t n, LitNumber *out);

#endif
