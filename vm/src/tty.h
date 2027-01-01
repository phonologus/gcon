/* The terminal held open, open(name, "k", bye) (tty.c). One at a time. */
#ifndef TTY_H
#define TTY_H

#include <stdbool.h>
#include <stddef.h>

/* tty_open opens the terminal name, its keys to come as they are typed and
 * unseen; its descriptor, or -1. bye[0:n] is written when it is put back. */
int tty_open(const char *name, const char *bye, size_t n);
/* tty_restore puts the terminal as it was, if it is not yet; for the end of
 * the program, however it comes. */
void tty_restore(void);
/* tty_close is tty_restore, and the descriptor closed. */
void tty_close(void);
/* tty_resized is whether its size has changed since tty_sized; if one is open,
 * tty_bell is a descriptor with something to read once it has. */
bool tty_resized(void);
int tty_bell(void);
void tty_sized(void);
/* tty_size is the size of the terminal fd; false if it is none or has none. */
bool tty_size(int fd, int *rows, int *cols);

#endif
