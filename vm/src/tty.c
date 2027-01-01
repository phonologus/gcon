/*
 * The terminal held open (tty.h): design/design.md, "terminals, and link
 * curses". It is put back as it was when it is closed, as the program ends, and
 * by the signals that end it, after which each has its usual effect.
 */
#include "tty.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

#include "vm.h"

#define COUNT(t) (sizeof t / sizeof t[0])

static volatile sig_atomic_t held; /* it is to be put back */
static int ttyfd = -1;
static struct termios was;
static char *last; /* what is written then */
static size_t nlast;
static int bell[2] = {-1, -1}; /* SIGWINCH writes to it */
static bool resized;

static const int ends[] = {SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGABRT, SIGSEGV, SIGBUS, SIGFPE, SIGILL};
static struct sigaction before[COUNT(ends)], winch;

/* All of it can be called by a signal's handler. */
void tty_restore(void) {
	if (!held)
		return;
	held = 0;
	int e = errno;
	for (size_t i = 0; i < nlast;) {
		ssize_t k = write(ttyfd, last + i, nlast - i);
		if (k > 0)
			i += (size_t)k;
		else if (errno != EINTR)
			break;
	}
	while (tcsetattr(ttyfd, TCSADRAIN, &was) < 0 && errno == EINTR)
		;
	errno = e;
}

static void ending(int sig) {
	tty_restore();
	signal(sig, SIG_DFL);
	raise(sig); /* once this has returned */
}

static void sized(int sig) {
	(void)sig;
	int e = errno;
	ssize_t k = write(bell[1], "", 1); /* full is as good */
	(void)k;
	errno = e;
}

/* device opens the terminal by its own name if it is /dev/tty: on macOS
 * poll refuses that one. */
static int device(const char *name) {
	int fd = open(name, O_RDWR | O_NOCTTY | O_CLOEXEC);
#ifdef __APPLE__
	struct kinfo_proc p;
	size_t n = sizeof p;
	int of[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
	if (fd >= 0 && !strcmp(name, "/dev/tty") && sysctl(of, 4, &p, &n, NULL, 0) == 0 && n > 0) {
		char path[128] = "/dev/";
		const char *d = devname(p.kp_eproc.e_tdev, S_IFCHR);
		if (d && strlen(d) < sizeof path - 5) {
			int own = open(strcat(path, d), O_RDWR | O_NOCTTY | O_CLOEXEC);
			if (own >= 0) {
				close(fd);
				fd = own;
			}
		}
	}
#endif
	return fd;
}

int tty_open(const char *name, const char *bye, size_t n) {
	static bool registered;
	if (ttyfd >= 0)
		return -1;
	int fd = device(name);
	if (fd < 0)
		return -1;
	if (tcgetattr(fd, &was) != 0 || pipe(bell) != 0) {
		close(fd);
		return -1;
	}
	for (int i = 0; i < 2; i++) {
		fcntl(bell[i], F_SETFD, FD_CLOEXEC);
		fcntl(bell[i], F_SETFL, O_NONBLOCK);
	}
	struct termios t = was;
	t.c_iflag &= ~(tcflag_t)(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
	t.c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
	t.c_cflag &= ~(tcflag_t)(CSIZE | PARENB);
	t.c_cflag |= CS8;
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	last = xmalloc(n + 1);
	memcpy(last, bye, n);
	nlast = n;
	ttyfd = fd;
	resized = false;
	if (!registered)
		registered = atexit(tty_restore) == 0;
	struct sigaction a;
	memset(&a, 0, sizeof a);
	sigemptyset(&a.sa_mask);
	a.sa_handler = ending;
	for (size_t i = 0; i < COUNT(ends); i++) {
		sigaction(ends[i], NULL, &before[i]);
		if (before[i].sa_handler == SIG_DFL) /* ignored, by nohup say, it still is */
			sigaction(ends[i], &a, NULL);
	}
	a.sa_handler = sized;
	a.sa_flags = SA_RESTART;
	sigaction(SIGWINCH, &a, &winch);
	held = 1;
	while (tcsetattr(fd, TCSADRAIN, &t) < 0 && errno == EINTR)
		;
	return fd;
}

void tty_close(void) {
	if (ttyfd < 0)
		return;
	tty_restore();
	sigaction(SIGWINCH, &winch, NULL);
	for (size_t i = 0; i < COUNT(ends); i++)
		sigaction(ends[i], &before[i], NULL);
	close(bell[0]), close(bell[1]);
	close(ttyfd);
	bell[0] = bell[1] = ttyfd = -1;
	free(last);
	last = NULL;
	nlast = 0;
}

int tty_bell(void) { return bell[0]; }

bool tty_resized(void) {
	char b[64];
	while (bell[0] >= 0 && read(bell[0], b, sizeof b) > 0)
		resized = true;
	return resized;
}

void tty_sized(void) {
	tty_resized();
	resized = false;
}

bool tty_size(int fd, int *rows, int *cols) {
	struct winsize w;
	if (fd < 0 || ioctl(fd, TIOCGWINSZ, &w) != 0 || w.ws_row == 0 || w.ws_col == 0)
		return false;
	*rows = w.ws_row;
	*cols = w.ws_col;
	return true;
}
