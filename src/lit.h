/*
 * Literal tokens decoded (the Go reference's internal/lit): strings and
 * csets, exactly as icont decodes them (getstring in src/common/yylex.h,
 * the table in src/h/esctab.h), and usets, ${...};
 * numbers. A string or cset is its bytes, as in Icon 9.5.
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
 * 9.5, is the member "."). */
LitError *lit_string(const char *tok, size_t n, char **out, size_t *outn);

/* A uset literal, ${...}: its members and ranges of strings, as written
 * (the VM makes them a set). A range runs from lo, always included (an
 * open lower end ("m", is the closed ["m\x00",), to hi, included or
 * not, or with no upper end (no hi). A member s is [s, s]. */
enum { LitEndClosed, LitEndOpen, LitEndNone };
typedef struct LitUrange {
	char *lo, *hi;
	size_t nlo, nhi;
	int end;
} LitUrange;
typedef struct LitUset {
	LitUrange *ranges;
	size_t nranges;
} LitUset;

/* lit_uset decodes a uset literal token, ${...}: quoted strings taking
 * \[hex], members and ranges ("a".."z", "z".., ["a", "m"), ("a", "m"],
 * ...), separated by commas. lit_usetfree frees what it made. */
LitError *lit_uset(const char *tok, size_t n, LitUset *out);
void lit_usetfree(LitUset *u);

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
