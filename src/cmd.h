/* cmd.h: the names that differ between gcon's two builds (design/design.md,
 * "Proposed (Sean, 2026-12-12): ./build.sh --gicon"). By default the
 * command is gcon, reading Gcon (.gcn) and Icon 9.5 (.icn); built with
 * GCON_ICON (./build.sh --gicon), it is gicon, an implementation of Icon
 * 9.5 and nothing else: it reads .icn files only, searches no Gcon
 * library, and has Icon's pages. The runtime, gcon-vm, is the same. */
#ifndef GCON_CMD_H
#define GCON_CMD_H

#ifdef GCON_ICON
#define CMD "gicon"           /* the command, in messages and pages */
#define DOCDIR "gicon/doc"    /* the documentation, under the root */
#define EXLANG "icon"         /* the language of the reference's examples */
#define EXFILE "prog.icn"     /* the file an example runs as */
#define TITLE "gicon"         /* the documentation's name for it */
#define SRCSUF ".icn"        /* the suffix of the source it reads */
#else
#define CMD "gcon"
#define DOCDIR "doc"
#define EXLANG "gcon"
#define EXFILE "prog.gcn"
#define TITLE "Gcon"
#define SRCSUF ".gcn"
#endif

#endif
