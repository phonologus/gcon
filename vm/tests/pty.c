/*
 * pty ROWSxCOLS step... -- command arg...: the command on a terminal of its own,
 * and then what it wrote there, how it ended, and whether the terminal is as it
 * was. The steps are done in order:
 *
 *	on:TEXT     wait until TEXT has been written, after what was waited for last
 *	type:TEXT   type it (\\e, \\r, \\n, \\t and \\xHH as in C)
 *	size:RxC    change the size
 *	kill:N      send the command signal N, or CONT, whose number differs
 *	hangup      close the terminal
 *	rest:MS     wait so long
 *
 * For tty.sh. Ten seconds is the limit for any of it.
 */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static char out[1 << 20];
static size_t nout, seen;
static int master;

static pid_t command; /* the leader's */
static void pass(int sig) { kill(command, sig); }

static long now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static pid_t pid; /* the command */

static void fail(const char *s, const char *of) {
	if (pid > 0)
		kill(pid, SIGKILL);
	fprintf(stderr, "pty: %s%s\n", s, of);
	fwrite(out, 1, nout, stderr);
	exit(2);
}

/* take reads what is written within ms; 0 at the end, -1 if nothing */
static int take(int ms) {
	struct pollfd p = {master, POLLIN, 0};
	if (poll(&p, 1, ms) <= 0)
		return -1;
	ssize_t k = read(master, out + nout, sizeof out - nout);
	if (k <= 0)
		return 0;
	nout += (size_t)k;
	return 1;
}

static size_t unescape(const char *s, char *d) {
	size_t n = 0;
	for (; *s; s++) {
		if (*s != '\\' || !s[1]) {
			d[n++] = *s;
			continue;
		}
		switch (*++s) {
		case 'e': d[n++] = 27; break;
		case 'r': d[n++] = '\r'; break;
		case 'n': d[n++] = '\n'; break;
		case 't': d[n++] = '\t'; break;
		case 'x': {
			char h[3] = {s[1], s[1] ? s[2] : 0, 0};
			d[n++] = (char)strtol(h, NULL, 16);
			s += strlen(h);
			break;
		}
		default: d[n++] = *s;
		}
	}
	return n;
}

static struct winsize size(const char *s) {
	int r = 24, c = 80;
	sscanf(s, "%dx%d", &r, &c);
	return (struct winsize){(unsigned short)r, (unsigned short)c, 0, 0};
}

int main(int argc, char **argv) {
	int cmd = 2;
	while (cmd < argc && strcmp(argv[cmd], "--"))
		cmd++;
	if (cmd + 1 >= argc)
		fail("usage: pty ROWSxCOLS step... -- command arg...", "");
	master = posix_openpt(O_RDWR | O_NOCTTY);
	if (master < 0 || grantpt(master) || unlockpt(master))
		fail("no terminal: ", strerror(errno));
	int slave = open(ptsname(master), O_RDWR | O_NOCTTY);
	struct winsize w = size(argv[1]);
	struct termios was, is;
	if (slave < 0 || tcgetattr(slave, &was))
		fail("no terminal: ", strerror(errno));
	ioctl(slave, TIOCSWINSZ, &w);
	/* A leader, as a shell would be: once it ends, so does the terminal. It says
	 * which process the command is, and then how it ended and what was left. */
	int say[2];
	struct ended { int st, same; } e;
	pid_t leader;
	if (pipe(say))
		fail("no pipe", "");
	if ((leader = fork()) == 0) {
		setsid();
		ioctl(slave, TIOCSCTTY, 0);
		signal(SIGTTOU, SIG_IGN);
		command = fork();
		if (command == 0) {
			setpgid(0, 0);
			tcsetpgrp(slave, getpid());
			signal(SIGTTOU, SIG_DFL);
			dup2(slave, 0), dup2(slave, 1), dup2(slave, 2);
			close(slave), close(master), close(say[0]), close(say[1]);
			execvp(argv[cmd + 1], argv + cmd + 1);
			_exit(127);
		}
		signal(SIGHUP, pass);
		close(master), close(0), close(1);
		ssize_t k = write(say[1], &command, sizeof command);
		while (waitpid(command, &e.st, 0) < 0 && errno == EINTR)
			;
		e.same = tcgetattr(slave, &is) == 0 && is.c_iflag == was.c_iflag &&
			is.c_oflag == was.c_oflag && is.c_cflag == was.c_cflag &&
			(is.c_lflag & ~(tcflag_t)PENDIN) == (was.c_lflag & ~(tcflag_t)PENDIN) &&
			!memcmp(is.c_cc, was.c_cc, sizeof is.c_cc);
		k = write(say[1], &e, sizeof e);
		usleep(200000); /* what it wrote is to be read first */
		_exit(k < 0);
	}
	close(say[1]);
	if (read(say[0], &pid, sizeof pid) != sizeof pid)
		fail("it does not begin", "");
	int hung = 0;
	for (int i = 2; i < cmd; i++) {
		char *s = argv[i], *v = strchr(s, ':');
		v = v ? v + 1 : s + strlen(s);
		if (!strncmp(s, "on:", 3)) {
			char want[4096];
			size_t n = unescape(v, want);
			long until = now() + 10000;
			char *at;
			while (!(at = memmem(out + seen, nout - seen, want, n)))
				if (take(100) == 0 || now() > until)
					fail("never written: ", v);
			seen = (size_t)(at - out) + n;
		} else if (!strncmp(s, "type:", 5)) {
			char b[4096];
			size_t n = unescape(v, b);
			if (write(master, b, n) != (ssize_t)n)
				fail("cannot type ", v);
		} else if (!strncmp(s, "size:", 5)) {
			w = size(v);
			ioctl(master, TIOCSWINSZ, &w);
		} else if (!strncmp(s, "kill:", 5))
			if (strcmp(v, "CONT"))
				kill(pid, atoi(v));
			else
				kill(-pid, SIGCONT); /* as fg, all that it runs too */
		else if (!strncmp(s, "rest:", 5)) {
			for (long until = now() + atoi(v); now() < until;)
				take(20);
		} else if (!strcmp(s, "hangup")) {
			close(slave), close(master);
			hung = 1;
		} else
			fail("what is ", s);
	}
	long until = now() + 10000;
	struct pollfd p = {say[0], POLLIN, 0};
	while (poll(&p, 1, hung ? 20 : 0) == 0) {
		if (now() > until) {
			fail("it does not end", "");
		}
		if (!hung)
			take(20);
	}
	if (read(say[0], &e, sizeof e) != sizeof e)
		fail("nobody saw it end", "");
	int st = e.st;
	if (!hung) {
		while (take(50) > 0)
			;
		fwrite(out, 1, nout, stdout);
		printf("\n%s", e.same ? "as it was" : "NOT AS IT WAS");
	}
	if (WIFSIGNALED(st))
		printf("\nsignal %d\n", WTERMSIG(st));
	else
		printf("\nexit %d\n", WEXITSTATUS(st));
	waitpid(leader, NULL, 0);
	return 0;
}
