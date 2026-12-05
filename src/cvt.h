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

/* A file converted in memory. */
typedef struct CvtText {
	char *s;
	size_t n;
} CvtText;

/* How the front end reads a converted program: source gives the text
 * of an Icon 9.5 file of it, by its path (as PPOptions' source). */
typedef struct CvtSource {
	bool (*source)(void *ctx, const char *path, const char **data, size_t *n);
	void *ctx;
} CvtSource;

/* cvt_program converts the Icon 9.5 program whose main file is path, as
 * gcon build and gcon run build one: in memory, every line kept; the
 * .icn files it links and includes too, found as the build finds them.
 * False, with errs ("File F; Line N # msg"), where cvt cannot decide
 * something. Once a process. */
bool cvt_program(const char *path, const Config *c, CvtSource *src, StrVec *errs);

#endif
