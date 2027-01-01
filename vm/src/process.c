/* Processes read and written (process.h). */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "vm.h"

#include "process.h"

struct Process {
	pid_t pid; /* and its group's */
	int in, out; /* our ends: what it reads (-1 once closed) and writes */
	bool ending; /* to be closed when all is sent */
	bool dead; /* waited for: st is its status */
	int st;
	char *q; /* what is kept: q[at:n] */
	size_t at, n, cap;
	Process *next;
};

static Process *procs; /* those not closed */

enum { PATIENCE = 1000 }; /* ms: proc_exit's, for one that takes nothing */

static int64_t now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ours makes a pipe's end neither wait nor be inherited by what is
 * started later, which would keep an end from being seen */
static void ours(int fd) {
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

Process *proc_start(const char *cmd) {
	int a[2], b[2];
	if (pipe(a) < 0)
		return NULL;
	if (pipe(b) < 0) {
		close(a[0]), close(a[1]);
		return NULL;
	}
	pid_t pid = fork();
	if (pid < 0) {
		close(a[0]), close(a[1]), close(b[0]), close(b[1]);
		return NULL;
	}
	if (pid == 0) {
		setpgid(0, 0); /* so that proc_kill reaches what it starts */
		signal(SIGPIPE, SIG_DFL);
		/* above 2 first, in case any of 0 to 2 was closed */
		int r = fcntl(a[0], F_DUPFD, 3), w = fcntl(b[1], F_DUPFD, 3);
		close(a[0]), close(a[1]), close(b[0]), close(b[1]);
		if (r < 0 || w < 0 || dup2(r, 0) < 0 || dup2(w, 1) < 0)
			_exit(127);
		close(r), close(w);
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
	setpgid(pid, pid); /* here too: whichever is first */
	close(a[0]), close(b[1]);
	ours(a[1]), ours(b[0]);
	Process *p = xcalloc(1, sizeof *p);
	p->pid = pid;
	p->in = a[1];
	p->out = b[0];
	p->next = procs;
	procs = p;
	return p;
}

int proc_fd(Process *p) { return p->out; }

size_t proc_pending(Process *p) { return p->n - p->at; }

/* shut closes p's input, dropping what is kept for it */
static void shut(Process *p) {
	if (p->in >= 0)
		close(p->in);
	p->in = -1;
	free(p->q);
	p->q = NULL;
	p->at = p->n = p->cap = 0;
}

/* push sends what p will take now */
static void push(Process *p) {
	void (*was)(int) = signal(SIGPIPE, SIG_IGN); /* it may have gone */
	while (p->at < p->n) {
		ssize_t k = write(p->in, p->q + p->at, p->n - p->at);
		if (k >= 0)
			p->at += (size_t)k;
		else if (errno == EAGAIN)
			break;
		else if (errno != EINTR) {
			p->at = p->n; /* gone: nobody to send it to */
			break;
		}
	}
	signal(SIGPIPE, was);
	if (p->at == p->n) {
		p->at = p->n = 0;
		if (p->ending)
			shut(p);
	}
}

void proc_write(Process *p, const char *s, size_t n) {
	if (n == 0 || p->in < 0)
		return;
	if (p->n + n > p->cap) {
		if (p->at > 0) {
			memmove(p->q, p->q + p->at, p->n - p->at);
			p->n -= p->at;
			p->at = 0;
		}
		if (p->n + n > p->cap)
			p->q = xrealloc(p->q, p->cap = 2 * (p->n + n));
	}
	memcpy(p->q + p->n, s, n);
	p->n += n;
	push(p);
}

void proc_end(Process *p) {
	p->ending = true;
	if (p->in >= 0)
		push(p);
}

static void await_end(Process *p) {
	if (p->dead)
		return;
	while (waitpid(p->pid, &p->st, 0) < 0 && errno == EINTR)
		;
	p->dead = true;
}

/* A child being made as the signal is sent can be missed by it; so, once
 * its parent is dead and can make no more, the group is signalled until
 * nobody is left in it. */
void proc_kill(Process *p) {
	if (p->dead)
		return;
	kill(-p->pid, SIGKILL);
	await_end(p);
	for (int i = 0; i < 50 && kill(-p->pid, SIGKILL) == 0; i++)
		nanosleep(&(struct timespec){0, 1000000}, NULL);
}

bool proc_owed(void) {
	for (Process *p = procs; p; p = p->next)
		if (p->at < p->n)
			return true;
	return false;
}

static bool allsent(Process **of, size_t m) {
	for (size_t i = 0; i < m; i++)
		if (of[i]->at == of[i]->n)
			return true;
	return false;
}

bool proc_poll(struct pollfd *want, size_t n, int ms, Process **of, size_t m) {
	int64_t until = ms < 0 ? 0 : now() + ms;
	size_t count = n;
	for (Process *p = procs; p; p = p->next)
		count++;
	struct pollfd local[16], *f = local;
	if (count > sizeof local / sizeof *local)
		f = xmalloc(count * sizeof *f);
	bool ready = false;
	for (;;) {
		size_t k = n;
		if (n > 0)
			memcpy(f, want, n * sizeof *f);
		for (Process *p = procs; p; p = p->next)
			if (p->at < p->n)
				f[k++] = (struct pollfd){p->in, POLLOUT, 0};
		int64_t left = ms < 0 ? -1 : until - now();
		int r = poll(f, (nfds_t)k, ms < 0 ? -1 : left > 0 ? (int)left : 0);
		if (r > 0) {
			for (size_t i = 0; i < n; i++) {
				want[i].revents = f[i].revents;
				ready |= f[i].revents != 0;
			}
			size_t i = n;
			for (Process *p = procs; p && i < k; p = p->next)
				if (p->at < p->n && f[i++].revents)
					push(p);
		} else if (r < 0 && errno != EINTR) { /* let the read say what is wrong */
			for (size_t i = 0; i < n; i++)
				want[i].revents = POLLNVAL;
			ready = true;
		}
		if (ready || (ready = allsent(of, m)) || (ms >= 0 && until - now() <= 0))
			break;
	}
	if (f != local)
		free(f);
	return ready;
}

bool proc_await(int fd, int ms, Process *of) {
	struct pollfd f = {fd, POLLIN, 0};
	proc_poll(&f, fd >= 0, ms, &of, of != NULL);
	return f.revents != 0;
}

static void forget(Process *p) {
	for (Process **q = &procs; *q; q = &(*q)->next)
		if (*q == p) {
			*q = p->next;
			break;
		}
	if (p->out >= 0)
		close(p->out);
	free(p);
}

/* drop reads what p has sent and lets it go; false at the end */
static bool drop(Process *p) {
	char b[65536];
	ssize_t k = read(p->out, b, sizeof b);
	return k > 0 || (k < 0 && (errno == EAGAIN || errno == EINTR));
}

int proc_close(Process *p) {
	/* what is written is sent, whatever it says meanwhile unheard */
	for (bool more = true; p->at < p->n;)
		if (proc_await(more ? p->out : -1, -1, p))
			more = drop(p);
	shut(p);
	close(p->out); /* before waiting: it may have more to say */
	p->out = -1;
	await_end(p);
	int st = p->st;
	forget(p);
	return WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 0;
}

void proc_exit(void) {
	while (procs) {
		Process *p = procs;
		size_t was = p->n - p->at;
		int64_t since = now();
		bool heard = true;
		while (p->at < p->n && now() - since < PATIENCE) {
			if (proc_await(heard ? p->out : -1, PATIENCE, p))
				heard = drop(p);
			if (p->n - p->at < was) {
				was = p->n - p->at;
				since = now();
			}
		}
		shut(p);
		forget(p);
	}
}
