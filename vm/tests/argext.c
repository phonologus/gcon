/*
 * argext: C functions for tests/loadfunc.sh, written to icall.h. Two
 * kinds of external, and a function that checks its argument with
 * ArgExternal, which did not compile in Icon 9.5's header (it read a
 * field named funclist).
 */
#include <string.h>

#include "icall.h"

static int tname(int argc, descriptor argv[]) {
	(void)argc;
	RetConstString("tagged");
}

static int oname(int argc, descriptor argv[]) {
	(void)argc;
	RetConstString("other");
}

static funclist tfuncs = {NULL, NULL, tname, NULL};
static funclist ofuncs = {NULL, NULL, oname, NULL};

int argextnew(int argc, descriptor argv[])	/*: make a tagged external */
{
	(void)argc;
	RetExternal(alcexternal(0, &tfuncs, NULL));
}

int argextother(int argc, descriptor argv[])	/*: make another external */
{
	(void)argc;
	RetExternal(alcexternal(0, &ofuncs, NULL));
}

int argextcheck(int argc, descriptor argv[])	/*: check a tagged external */
{
	ArgExternal(1, &tfuncs);
	RetInteger(1);
}

int argextlen(int argc, descriptor argv[])	/*: the length of a string */
{
	ArgString(1);
	RetInteger(StringLen(argv[1]));
}
