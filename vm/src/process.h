/*
 * Processes read and written (open's "pb"). What is written to one never
 * waits: it is kept, and sent as the process takes it, by proc_await,
 * which every wait of gcon-vm's goes through while anything is kept. So a
 * process and a program that both write much cannot stop each other.
 */
#ifndef PROCESS_H
#define PROCESS_H

#include <stdbool.h>
#include <stddef.h>

typedef struct Process Process;

Process *proc_start(const char *cmd);       /* by sh; NULL if it cannot be */
int proc_fd(Process *p);                    /* to read what it sends; never waits (EAGAIN) */
void proc_write(Process *p, const char *s, size_t n);
size_t proc_pending(Process *p);            /* how much is kept for it */
void proc_end(Process *p);                  /* its input ends, once what is kept has gone */
void proc_kill(Process *p);                 /* it and all it began, at once */
int proc_close(Process *p);                 /* waits for it: its exit status, or 128 + a signal */
void proc_exit(void);                    /* as gcon-vm ends: what is kept sent, but to one that has stopped */

/* proc_owed: whether anything is kept for any. proc_await sends what is,
 * until fd (if not -1) can be read, true; or ms milliseconds pass (-1:
 * for ever), or nothing more is kept for p (if not NULL), false. */
bool proc_owed(void);
bool proc_await(int fd, int ms, Process *p);

/* proc_poll is the wait beneath: until any of f's files has what it is
 * polled for (its revents set), or nothing more is kept for one of the
 * m processes of, or ms milliseconds pass: false then. */
struct pollfd;
bool proc_poll(struct pollfd *f, size_t n, int ms, Process **of, size_t m);

#endif
