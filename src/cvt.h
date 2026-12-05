/*
 * gcon cvt: Icon 9.5 source (.icn) to Gcon (.gcn), as a mechanical
 * first pass, as Go's fix rewrites Go (design/design.md, "gcon cvt").
 * It reads the files it is given as one set, with Gcon's library for
 * the files they link, and changes only what Gcon reads differently,
 * keeping everything else, comments and layout included, byte for
 * byte. What it cannot decide it reports, and leaves as it is.
 */
#ifndef GCON_CVT_H
#define GCON_CVT_H

#include "driver.h"

/* cvt_main is gcon cvt (argv[0] is "cvt"); the exit status. */
int cvt_main(int argc, char **argv, const Config *c);

#endif
