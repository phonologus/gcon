/*
 * Files (gcon's file.go and kbd.go): open files, pipes, directories and
 * the standard streams, read and written through buffers of our own on
 * file descriptors. Files are text unless opened with "u".
 */
#include "vm.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "gfx.h"
#include "process.h"
#include "tty.h"

#define FN(f) static bool f(Builtin *b, Value *a, int n, Value *out)

/* The buffers: File.r and File.w are unused as FILE*; we keep our own. */
typedef struct IOBuf {
	int fd;
	char *b;
	size_t pos, len, cap;
	FILE *popen; /* a pipe's stream, for pclose */
	Process *proc;  /* of a process's two: never written or read by itself */
} IOBuf;

#define RB(f) ((IOBuf *)(f)->r)
#define WB(f) ((IOBuf *)(f)->w)

static IOBuf *newbuf(int fd, size_t cap) {
	IOBuf *b = xcalloc(1, sizeof *b);
	b->fd = fd;
	b->cap = cap;
	b->b = xmalloc(cap);
	return b;
}

static void wflush(IOBuf *w) {
	if (w->proc) {
		proc_write(w->proc, w->b, w->len);
		w->len = 0;
		return;
	}
	size_t off = 0;
	while (off < w->len) {
		ssize_t k = write(w->fd, w->b + off, w->len - off);
		if (k <= 0) {
			if (k < 0 && errno == EINTR)
				continue;
			break;
		}
		off += (size_t)k;
	}
	w->len = 0;
}

static void wwrite(IOBuf *w, const char *p, size_t n) {
	if (w->len + n > w->cap) {
		wflush(w);
		if (n > w->cap) {
			w->len = n;
			char *save = w->b;
			w->b = (char *)p;
			wflush(w);
			w->b = save;
			return;
		}
	}
	memcpy(w->b + w->len, p, n);
	w->len += n;
}

/* rread is read(2) into p from r's file, retried on EINTR: the count, 0
 * at the end (or on an error, which reading treats as the end). If it
 * would wait, what is kept for processes is sent meanwhile. */
static size_t rread(IOBuf *r, char *p, size_t n) {
	for (;;) {
		if (r->proc || proc_owed())
			proc_await(r->fd, -1, NULL);
		ssize_t m = read(r->fd, p, n);
		if (m >= 0)
			return (size_t)m;
		if (errno != EINTR && !(r->proc && errno == EAGAIN))
			return 0;
	}
}

/* rfill makes at least k bytes available if it can, reporting how many
 * are. */
static size_t rfill(IOBuf *r, size_t k) {
	if (r->len - r->pos >= k)
		return r->len - r->pos;
	if (r->pos > 0) {
		memmove(r->b, r->b + r->pos, r->len - r->pos);
		r->len -= r->pos;
		r->pos = 0;
	}
	while (r->len < k) {
		size_t m = rread(r, r->b + r->len, r->cap - r->len);
		if (m == 0)
			break;
		r->len += m;
	}
	return r->len - r->pos;
}

/* takein adds what a process has sent, known to be there, to r, grown if
 * need be; false at the end. */
static bool takein(IOBuf *r) {
	if (r->len == r->cap)
		r->b = xrealloc(r->b, r->cap *= 2);
	size_t m = rread(r, r->b + r->len, r->cap - r->len);
	r->len += m;
	return m > 0;
}

static int rgetc(IOBuf *r) {
	if (rfill(r, 1) == 0)
		return -1;
	return (uint8_t)r->b[r->pos++];
}

static File *newfile(const char *name, bool keyword) {
	File *f = gcnew(sizeof *f, T_FILE);
	f->name = textc(name);
	f->keyword = keyword;
	f->fd = -1;
	f->peeked = -1;
	return f;
}

static void addfile(File *f) {
	if (vm.nfiles == vm.capfiles) {
		vm.capfiles = vm.capfiles ? 2 * vm.capfiles : 8;
		vm.files = realloc(vm.files, (size_t)vm.capfiles * sizeof(File *));
	}
	vm.files[vm.nfiles++] = f;
}

/* release frees what a closed file holds: its buffers, its directory's
 * entries, its place in vm.files (the files written, flushed at exit,
 * which keep their values alive). Its descriptor is closed already, and
 * forgotten: seek and where then fail, as iconx's on a closed file. */
static void release(File *f) {
	IOBuf *r = RB(f), *w = WB(f);
	if (r) {
		free(r->b);
		free(r);
	}
	if (w && w != r) {
		free(w->b);
		free(w);
	}
	f->r = f->w = NULL;
	f->fd = -1;
	f->proc = NULL;
	if (f->dir) {
		for (int i = 2; i < f->ndir; i++) /* 0 and 1: "." and "..", constants */
			free(f->dir[i]);
		free(f->dir);
		f->dir = NULL;
		f->ndir = f->idir = 0;
	}
	for (int i = 0; i < vm.nfiles; i++)
		if (vm.files[i] == f) {
			memmove(vm.files + i, vm.files + i + 1, (size_t)(vm.nfiles - i - 1) * sizeof(File *));
			vm.nfiles--;
			break;
		}
}

void files_init(void) {
	vm.input = newfile("&input", true);
	vm.input->r = (void *)newbuf(0, 65536);
	vm.output = newfile("&output", true);
	vm.output->w = (void *)newbuf(1, 65536);
	vm.errfile = newfile("&errout", true);
	vm.errfile->w = (void *)newbuf(2, 4096);
	vm.errfile->errout = true;
}

void flush_output(void) { wflush(WB(vm.output)); }

/* files_flush writes out what every open file holds. */
void files_flush(void) {
	wflush(WB(vm.output));
	for (int i = 0; i < vm.nfiles; i++)
		if (vm.files[i]->w && !vm.files[i]->closed)
			wflush(WB(vm.files[i]));
	wflush(WB(vm.errfile));
}

/* files_flush_all flushes every open file at exit, as C's exit does,
 * and closes the pipes written to, so their commands see the end of
 * their input, waiting for them so that their output is complete when
 * gcon-vm ends (iconx does not wait; gcon waits when it relays output).
 * A process both read and written is not waited for, only sent what was
 * written to it: it may never end. */
void files_flush_all(void) {
	wflush(WB(vm.output));
	for (int i = 0; i < vm.nfiles; i++) {
		File *f = vm.files[i];
		if (!f->w || f->closed)
			continue;
		wflush(WB(f));
		if (f->pipe && !f->proc) {
			f->closed = true;
			pclose(WB(f)->popen);
		}
	}
	proc_exit();
	wflush(WB(vm.errfile));
}

File *mustfile(Value v) {
	if (VKIND(v) != KFile)
		runerrv(105, v);
	return v.w.p;
}

static File *filearg(Value *a, int n, int i, File *d) {
	if (ISNULL(ARG(i)))
		return d;
	return mustfile(a[i]);
}

static IOBuf *reader(File *f) {
	if (!f->r || f->closed)
		runerrv(212, ptrval(KFile, f));
	return RB(f);
}

static IOBuf *writer(File *f) {
	if (!f->w || f->closed)
		runerrv(213, ptrval(KFile, f));
	return WB(f);
}

/* nextentry reads a directory's next entry: whole (n < 0), or cut to n
 * bytes. */
static bool nextentry(File *f, int64_t n, String *out) {
	if (f->idir >= f->ndir)
		return false;
	char *e = f->dir[f->idir++];
	int64_t k = (int64_t)strlen(e);
	if (n >= 0 && k > n)
		k = n;
	*out = strcopy(e, k); /* close frees the entries */
	return true;
}

/* readline_ reads a line: it ends at "\n", "\r\n" or a lone "\r", except
 * in an untranslated file, where only "\n" ends it. */
bool readline_(File *f, String *out) {
	if (f->gfx && !f->closed)
		return gfx_read(f, -1, out);
	IOBuf *r = reader(f);
	if (f->isdir)
		return nextentry(f, -1, out);
	SB b = {0};
	bool any = false;
	for (;;) {
		int c = rgetc(r);
		if (c < 0) {
			if (!any)
				return false;
			break;
		}
		any = true;
		if (c == '\n')
			break;
		if (c == '\r' && !f->untrans) {
			if (rfill(r, 1) > 0 && r->b[r->pos] == '\n')
				r->pos++;
			break;
		}
		sbputc(&b, c);
	}
	*out = sbstring(&b);
	return true;
}

/* readgrow finishes readbytes where the size cannot be known (a pipe,
 * a terminal, a file that grew): it takes the n bytes at p, then the
 * buffer's unread bytes, then reads straight into a scratch block
 * (malloc, grown by realloc, doubling up to want) until want bytes or
 * the end, and copies the result once into a string of its exact size.
 * Bytes beyond want stay in the buffer. */
static String readgrow(IOBuf *r, const char *p, size_t n, size_t want) {
	size_t cap = n + (r->len - r->pos) + r->cap;
	if (cap > want)
		cap = want;
	char *m = xmalloc(cap);
	if (n > 0)
		memcpy(m, p, n);
	while (n < want) {
		if (r->len > r->pos) { /* only at first, and cap allows for them */
			size_t take = r->len - r->pos < want - n ? r->len - r->pos : want - n;
			memcpy(m + n, r->b + r->pos, take);
			n += take;
			r->pos += take;
			continue;
		}
		r->pos = r->len = 0;
		if (n == cap) {
			cap = cap > want / 2 ? want : cap * 2;
			m = xrealloc(m, cap);
		}
		size_t k = rread(r, m + n, cap - n);
		if (k == 0)
			break;
		n += k;
	}
	if (r->pos == r->len)
		r->pos = r->len = 0;
	char *s = gcraw(n);
	memcpy(s, m, n);
	free(m);
	return mkstr(s, (int64_t)n);
}

/* readbytes reads up to k bytes, until k or the end of the file, into
 * a bytes string allocated once at its exact size. What the buffer
 * holds is copied whole. For a regular file the rest is read straight
 * into the string, sized by what is left of the file (fstat); reaching
 * that size, it reads once into the empty buffer to see whether the
 * file has grown, and only then goes on as readgrow. A pipe or terminal
 * goes to readgrow. */
static bool readbytes(IOBuf *r, int64_t k, String *out) {
	size_t avail = rfill(r, 1);
	if (avail == 0)
		return false;
	size_t want = (size_t)k;
	if (want <= avail) {
		*out = strcopy(r->b + r->pos, (int64_t)want);
		r->pos += want;
		return true;
	}
	struct stat st;
	off_t cur;
	if (fstat(r->fd, &st) != 0 || !S_ISREG(st.st_mode) || (cur = lseek(r->fd, 0, SEEK_CUR)) < 0) {
		*out = readgrow(r, NULL, 0, want);
		return true;
	}
	size_t cap = avail + (st.st_size > cur ? (size_t)(st.st_size - cur) : 0);
	if (cap > want)
		cap = want;
	char *p = gcraw(cap);
	memcpy(p, r->b + r->pos, avail);
	r->pos = r->len = 0;
	size_t n = avail;
	while (n < cap) {
		size_t m = rread(r, p + n, cap - n);
		if (m == 0)
			break;
		n += m;
	}
	if (n == cap && n < want && (r->len = rread(r, r->b, r->cap)) > 0) {
		*out = readgrow(r, p, n, want); /* the file has grown */
		return true;
	}
	*out = mkstr(p, (int64_t)n);
	return true;
}

/* readchars reads up to k bytes; a window's keystrokes are one byte
 * each, so on a window it reads k keystrokes. */
static bool readchars(File *f, int64_t k, String *out) {
	if (f->gfx && !f->closed)
		return gfx_read(f, k, out);
	IOBuf *r = reader(f);
	if (f->isdir)
		return nextentry(f, k, out);
	return readbytes(r, k, out);
}

void emit(File *f, const char *b, size_t n, bool end) {
	if (f->gfx && !f->closed) { /* a window: drawn, at its text position */
		gfx_write(f, b, n);
		return;
	}
	IOBuf *w = writer(f);
	if (f->pipe)
		wflush(WB(vm.output));
	wwrite(w, b, n);
	if (end) /* after every write, writes and stop, as iconx's fflush */
		wflush(w);
}

/* writerun writes a run of arguments a[0..m) to f, with a newline if
 * nl, flushing f if end: see writeargs. */
static void writerun(File *f, Value *a, int m, bool nl, bool end) {
	String local[16];
	String *s = m <= 16 ? local : xmalloc((size_t)m * sizeof *s);
	size_t total = 0;
	for (int i = 0; i < m; i++) {
		s[i] = (String){"", 0};
		if (VKIND(a[i]) != KNull && !cvstr(a[i], &s[i])) {
			/* the arguments before this one are written first: at
			 * once to &errout or a window, else after the message */
			if (!f->gfx)
				writer(f);
			if (f->errout || f->gfx) {
				for (int j = 0; j < i; j++)
					emit(f, s[j].s, (size_t)s[j].n, false);
				emit(f, "", 0, true);
			} else {
				vm.partial.n = 0;
				for (int j = 0; j < i; j++)
					bufadd(&vm.partial, s[j].s, (size_t)s[j].n);
				vm.partialfile = f;
				vm.haspartial = true;
			}
			Value v = a[i];
			if (s != local)
				free(s);
			runerrv(109, v);
		}
		total += (size_t)s[i].n;
	}
	/* each string straight into f's buffer (a window: drawn one by
	 * one, as iconx's wputstr) */
	for (int i = 0; i < m; i++)
		if (s[i].n > 0)
			emit(f, s[i].s, (size_t)s[i].n, false);
	if (s != local)
		free(s);
	if (nl)
		emit(f, "\n", 1, end);
	else if (end || total > 0)
		emit(f, "", 0, end);
}

/* writeargs implements write (nl) and writes. A file argument ends a
 * run of arguments: write ends the run before it with a newline and
 * flushes it (unless the file is the first argument). Each run's
 * arguments are converted first, then written straight into the
 * file's buffer: no copy of the call's output is assembled. An
 * argument that cannot be converted leaves nothing of its run written
 * yet, so the arguments before it can be kept for after the error
 * message, as iconx's flushing puts them. */
static Value writeargs(File *f, Value *a, int n, bool nl) {
	int start = 0;
	for (int k = 0; k < n; k++) {
		if (VKIND(a[k]) != KFile)
			continue;
		writerun(f, a + start, k - start, nl && k > 0, nl && k > 0);
		f = a[k].w.p;
		start = k + 1;
	}
	writerun(f, a + start, n - start, nl, true);
	return n > 0 ? a[n - 1] : NULLV;
}

FN(f_write) { (void)b; *out = writeargs(vm.output, a, n, true); return true; }
FN(f_writes) { (void)b; *out = writeargs(vm.output, a, n, false); return true; }

FN(f_stop) {
	(void)b;
	(void)out;
	tty_restore();
	writeargs(vm.errfile, a, n, true);
	vm_exit(1);
}

static int cmpstr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* openfile opens the file name; bye is for mode "k" alone. */
static bool openfile(String name, String mode, Value bye, File **out) {
	File *f = newfile("", false);
	f->name = name;
	char *cname = cstr(name);
	bool has[128] = {0};
	for (int64_t i = 0; i < mode.n; i++) {
		char c = mode.s[i];
		if (!strchr("rwabctupRWABCTUPkK", c) || c == 0 || (iconprogram && (c == 'k' || c == 'K')))
			runerrv(209, strval(mode));
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		has[(int)c] = true;
		if (c == 'u' || c == 't')
			f->untrans = c == 'u'; /* the last of "u" and "t" counts, as in iconx */
	}
	if (has['k']) { /* Gcon's: the terminal, for its keys */
		if (has['p'] || has['a'] || has['c'])
			runerrv(209, strval(mode));
		String s = ISNULL(bye) ? textc("") : muststr(bye);
		int fd = tty_open(cname, s.s, (size_t)s.n);
		if (fd < 0)
			return false;
		f->fd = fd;
		f->tty = f->untrans = true;
		f->r = (void *)newbuf(fd, 65536);
		f->w = (void *)newbuf(fd, 65536);
		addfile(f);
		*out = f;
		return true;
	}
	if (has['p']) {
		bool both = has['b'] || (has['r'] && has['w']);
		if (has['a'] || has['c'] || (both && iconprogram)) /* as iconx */
			runerrv(209, strval(mode));
		wflush(WB(vm.output));
		wflush(WB(vm.errfile));
		if (both) { /* Gcon's: a process spoken to both ways */
			Process *p = proc_start(cname);
			if (!p)
				return false;
			IOBuf *rb = newbuf(proc_fd(p), 65536), *wb = newbuf(-1, 65536);
			rb->proc = wb->proc = p;
			f->r = (void *)rb;
			f->w = (void *)wb;
			f->proc = p;
			f->pipe = true;
			addfile(f);
			*out = f;
			return true;
		}
		FILE *p = popen(cname, has['w'] ? "w" : "r");
		if (!p)
			return false;
		/* a process (process.c) is not to hold it open */
		fcntl(fileno(p), F_SETFD, FD_CLOEXEC);
		IOBuf *b = newbuf(fileno(p), 65536);
		b->popen = p;
		f->pipe = true;
		if (has['w']) {
			f->w = (void *)b;
			addfile(f);
		} else
			f->r = (void *)b;
		*out = f;
		return true;
	}
	bool rd = has['r'] || has['b'];
	bool wr = has['w'] || has['b'] || has['a'] || has['c'];
	if (!rd && !wr)
		rd = true;
	int flag;
	if (has['c'])
		flag = O_CREAT | O_TRUNC;
	else if (has['a'])
		flag = O_CREAT | O_APPEND;
	else if (rd)
		flag = 0;
	else
		flag = O_CREAT | O_TRUNC;
	flag |= rd && wr ? O_RDWR : wr ? O_WRONLY : O_RDONLY;
	struct stat st;
	bool isdir = stat(cname, &st) == 0 && S_ISDIR(st.st_mode);
	if (isdir) {
		if (wr)
			return false;
		DIR *d = opendir(cname);
		if (!d)
			return false;
		int cap = 16, k = 0;
		char **names = xmalloc((size_t)cap * sizeof(char *));
		struct dirent *e;
		while ((e = readdir(d))) {
			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
				continue;
			if (k == cap)
				names = realloc(names, (size_t)(cap *= 2) * sizeof(char *));
			names[k++] = strdup(e->d_name);
		}
		closedir(d);
		if (k > 0)
			qsort(names, (size_t)k, sizeof(char *), cmpstr);
		f->dir = xmalloc((size_t)(k + 2) * sizeof(char *));
		f->dir[0] = ".";
		f->dir[1] = "..";
		memcpy(f->dir + 2, names, (size_t)k * sizeof(char *));
		free(names);
		f->ndir = k + 2;
		f->isdir = true;
		f->r = (void *)newbuf(-1, 16);
		*out = f;
		return true;
	}
	int fd = open(cname, flag, 0666);
	if (fd < 0)
		return false;
	f->fd = fd;
	if (rd)
		f->r = (void *)newbuf(fd, 65536);
	if (wr) {
		f->w = (void *)newbuf(fd, 65536);
		addfile(f);
	}
	*out = f;
	return true;
}


FN(f_open) {
	(void)b;
	String mode = textc("r");
	if (!ISNULL(ARG(1)))
		mode = muststr(a[1]);
	if (memchr(mode.s, 'g', (size_t)mode.n) || memchr(mode.s, 'G', (size_t)mode.n) ||
	    memchr(mode.s, 'x', (size_t)mode.n) || memchr(mode.s, 'X', (size_t)mode.n)) { /* x: as iconx, a window too */
		if (nographics) /* as fsys.r without Graphics */
			return false;
		/* a window: the other arguments are its attributes */
		File *w = gfx_open(muststr(ARG(0)), a + 2, n > 2 ? n - 2 : 0);
		if (!w)
			return false;
		*out = ptrval(KFile, w);
		return true;
	}
	File *f;
	if (!openfile(muststr(ARG(0)), mode, ARG(2), &f))
		return false;
	*out = ptrval(KFile, f);
	return true;
}

FN(f_close) {
	(void)b;
	File *f = mustfile(ARG(0));
	*out = ptrval(KFile, f);
	if (f->closed)
		return true;
	if (!ISNULL(ARG(1))) { /* Gcon's: a process's input alone */
		String s = muststr(a[1]);
		if (s.n != 1 || *s.s != 'w')
			runerrv(205, a[1]);
		if (!f->proc)
			runerrv(159, a[0]);
		if (f->w) {
			wflush(WB(f));
			proc_end(f->proc);
			free(WB(f)->b);
			free(WB(f));
			f->w = NULL;
		}
		return true;
	}
	if (f->gfx) {
		gfx_close(f);
		f->closed = true;
		return true;
	}
	if (f->w)
		wflush(WB(f));
	if (f->keyword)
		return true;
	if (f->pipe)
		wflush(WB(vm.output));
	f->closed = true;
	if (f->proc) {
		*out = intval(proc_close(f->proc));
		release(f);
		return true;
	}
	if (f->pipe) {
		IOBuf *p = f->w ? WB(f) : RB(f);
		int st = pclose(p->popen);
		int code = WIFEXITED(st) ? WEXITSTATUS(st) : 0;
		*out = intval(code & 0xff);
		release(f);
		return true;
	}
	if (f->tty)
		tty_close();
	else if (f->fd >= 0)
		close(f->fd);
	release(f);
	return true;
}

FN(f_flush) {
	(void)b;
	File *f = mustfile(ARG(0));
	if (f->w)
		wflush(WB(f));
	if (f->proc) /* until it has all gone, taking in what comes */
		for (bool more = true; proc_pending(f->proc);)
			if (proc_await(more ? proc_fd(f->proc) : -1, -1, f->proc))
				more = takein(RB(f));
	*out = ptrval(KFile, f);
	return true;
}

/* kill(f): Gcon's. The process f ended at once, and all it began; f is
 * left open, to read what it had sent and to close. */
FN(f_kill) {
	(void)b;
	File *f = mustfile(ARG(0));
	if (!f->pipe || (!f->closed && !f->proc))
		runerrv(159, a[0]);
	if (f->proc)
		proc_kill(f->proc);
	*out = ptrval(KFile, f);
	return true;
}

/* arrived(f, n): Gcon's. What f has now, at most n bytes of it, without
 * waiting: the empty string if nothing yet, failing at the end. */
FN(f_arrived) {
	(void)b;
	File *f = filearg(a, n, 0, vm.input);
	int64_t k = INT64_MAX;
	if (!ISNULL(ARG(1)))
		k = mustint(a[1]);
	if (k <= 0)
		runerrv(205, intval(k));
	IOBuf *r = reader(f);
	String s;
	if (f->isdir) {
		if (!nextentry(f, k, &s))
			return false;
		*out = strval(s);
		return true;
	}
	if (r->len == r->pos) {
		if (!proc_await(r->fd, 0, NULL)) {
			if (f->tty)
				tty_sized(); /* this is the sign of it */
			*out = strval(mkstr("", 0));
			return true;
		}
		r->pos = r->len = 0;
		if ((r->len = rread(r, r->b, r->cap)) == 0)
			return false;
	}
	size_t m = r->len - r->pos;
	if ((uint64_t)k < m)
		m = (size_t)k;
	*out = strval(strcopy(r->b + r->pos, (int64_t)m));
	r->pos += m;
	return true;
}

/* wait(L, ms, W): Gcon's. Generates those of L's files, processes and
 * windows that have something to be read, and then those processes of W's
 * that have taken all that was written to them, once at least one has;
 * fails if ms milliseconds pass first. */
static int64_t millisec(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

typedef struct {
	Gen g;
	List *l;
	int64_t i;
} WaitGen;

static bool waitnext(Gen *gg, Value *out) {
	WaitGen *g = (WaitGen *)gg;
	if (g->i >= g->l->n)
		return false;
	*out = *list_at(g->l, g->i++);
	return true;
}

static void waitmark(Gen *g) { markptr(((WaitGen *)g)->l); }

/* ttysize(f): Gcon's. The list of the rows and the columns of the terminal
 * f; fails if it is none. */
FN(f_ttysize) {
	(void)b;
	File *f = filearg(a, n, 0, vm.output);
	if (f->closed)
		runerrv(212, ptrval(KFile, f));
	int rows, cols, fd = f->fd >= 0 ? f->fd : f->gfx ? -1 : f->r ? RB(f)->fd : f->w ? WB(f)->fd : -1;
	if (f->tty)
		tty_sized();
	if (!tty_size(fd, &rows, &cols))
		return false;
	List *l = newlist(0);
	list_append(l, intval(rows));
	list_append(l, intval(cols));
	*out = ptrval(KList, l);
	return true;
}

static bool buffered(File *f) { return f->isdir || RB(f)->len > RB(f)->pos; }

static Gen *f_wait(Builtin *b, Value *a, int n) {
	(void)b;
	List none = {0}, *l = &none, *w = &none;
	if (!ISNULL(ARG(0))) {
		if (VKIND(a[0]) != KList)
			runerrv(108, a[0]);
		l = a[0].w.p;
	}
	if (!ISNULL(ARG(2))) {
		if (VKIND(a[2]) != KList)
			runerrv(108, a[2]);
		w = a[2].w.p;
	}
	int64_t ms = -1;
	if (!ISNULL(ARG(1))) {
		ms = mustint(a[1]);
		if (ms < 0 || ms > INT_MAX)
			runerrv(205, a[1]);
	}
	/* what can come: nothing to a hidden canvas but what is in its queue */
	bool windows = false, terminal = false, any = w->n > 0;
	for (int64_t i = 0; i < l->n; i++) {
		File *f = mustfile(*list_at(l, i));
		if (f->gfx) {
			if (f->closed)
				runerrv(142, *list_at(l, i));
			if (gfx_shown(f))
				windows = true;
			any |= gfx_shown(f) || gfx_ready(f);
		} else {
			reader(f);
			any = true;
			terminal |= f->tty;
		}
	}
	for (int64_t i = 0; i < w->n; i++) {
		File *f = mustfile(*list_at(w, i));
		if (!f->proc)
			runerrv(f->closed && f->pipe ? 213 : 159, *list_at(w, i));
	}
	if (!any && ms < 0)
		runerrv(205, ARG(0));
	flush_output();
	gp_flush();
	int64_t until = millisec() + ms;
	List *out = newlist(0);
	struct pollfd *f = xmalloc((size_t)(l->n + 2) * sizeof *f);
	Process **of = xmalloc((size_t)(w->n + 1) * sizeof *of);
	size_t m = 0;
	for (int64_t i = 0; i < w->n; i++)
		of[m++] = ((File *)list_at(w, i)->w.p)->proc;
	for (;;) {
		bool now = false;
		for (int64_t i = 0; i < l->n; i++) {
			File *x = list_at(l, i)->w.p;
			bool has = x->gfx ? gfx_ready(x) : buffered(x) || (x->tty && tty_resized());
			f[i] = (struct pollfd){x->gfx || has ? -1 : RB(x)->fd, POLLIN, 0};
			now |= has;
		}
		for (size_t i = 0; i < m; i++)
			now |= proc_pending(of[i]) == 0;
		int64_t left = now ? 0 : ms < 0 ? -1 : until - millisec();
		if (ms >= 0 && left < 0)
			left = 0;
		size_t k = (size_t)l->n;
		if (terminal)
			f[k++] = (struct pollfd){tty_bell(), POLLIN, 0};
		if (windows) { /* the server keeps the time */
			gfx_listen((int)left);
			f[k++] = (struct pollfd){gp_fd(), POLLIN, 0};
		}
		proc_poll(f, k, (int)left, of, m);
		if (windows && gfx_heard(f[k - 1].revents != 0) < 0) {
			bool kept = false; /* ready, and its Event the error */
			for (int64_t i = 0; i < l->n && !kept; i++) {
				File *x = list_at(l, i)->w.p;
				kept = x->gfx && gfx_keepclose(x);
			}
			if (!kept) {
				free(f);
				free(of);
				runerr(141);
			}
		}
		for (int64_t i = 0; i < l->n; i++) {
			File *x = list_at(l, i)->w.p;
			if (x->gfx ? gfx_ready(x) : buffered(x) || f[i].revents || (x->tty && tty_resized()))
				list_append(out, *list_at(l, i));
		}
		for (int64_t i = 0; i < w->n; i++)
			if (proc_pending(of[i]) == 0)
				list_append(out, *list_at(w, i));
		if (out->n > 0 || (ms >= 0 && until - millisec() <= 0))
			break;
	}
	free(f);
	free(of);
	WaitGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = waitnext;
	g->g.mark = waitmark;
	g->l = out;
	return &g->g;
}

FN(f_read) {
	(void)b;
	String s;
	if (!readline_(filearg(a, n, 0, vm.input), &s))
		return false;
	*out = strval(s);
	return true;
}

/* reads reads k bytes, as Icon 9.5's low-level reader. */
FN(f_reads) {
	(void)b;
	File *f = filearg(a, n, 0, vm.input);
	int64_t k = 1;
	if (!ISNULL(ARG(1)))
		k = mustint(a[1]);
	if (k <= 0)
		runerrv(205, intval(k));
	String s;
	if (!readchars(f, k, &s))
		return false;
	*out = strval(s);
	return true;
}

FN(f_seek) {
	(void)b;
	File *f = mustfile(ARG(0));
	int64_t i = mustint(ARG(1));
	if (f->fd < 0)
		return false;
	if (f->w)
		wflush(WB(f));
	off_t r = i > 0 ? lseek(f->fd, i - 1, SEEK_SET) : lseek(f->fd, i, SEEK_END);
	if (r < 0)
		return false;
	if (f->r)
		RB(f)->pos = RB(f)->len = 0;
	*out = ptrval(KFile, f);
	return true;
}

FN(f_where) {
	(void)b;
	File *f = mustfile(ARG(0));
	if (f->fd < 0)
		return false;
	if (f->w)
		wflush(WB(f));
	off_t off = lseek(f->fd, 0, SEEK_CUR);
	if (off < 0)
		return false;
	if (f->r)
		off -= (off_t)(RB(f)->len - RB(f)->pos);
	*out = intval(off + 1);
	return true;
}

FN(f_remove) {
	(void)b;
	*out = NULLV;
	return remove(cstr(muststr(ARG(0)))) == 0;
}

FN(f_rename) {
	(void)b;
	*out = NULLV;
	return rename(cstr(muststr(ARG(0))), cstr(muststr(ARG(1)))) == 0;
}

FN(f_getenv) {
	(void)b;
	char *v = getenv(cstr(muststr(ARG(0))));
	if (!v)
		return false;
	*out = strval(textc(v));
	return true;
}

FN(f_system) {
	(void)b;
	wflush(WB(vm.output));
	wflush(WB(vm.errfile));
	int st = system(cstr(muststr(ARG(0))));
	int code;
	if (st == -1)
		code = 127 << 8;
	else if (WIFEXITED(st))
		code = WEXITSTATUS(st) << 8;
	else
		code = -256;
	*out = intval(code);
	return true;
}

FN(k_input) { (void)b; (void)a; (void)n; *out = ptrval(KFile, vm.input); return true; }
FN(k_output) { (void)b; (void)a; (void)n; *out = ptrval(KFile, vm.output); return true; }
FN(k_errout) { (void)b; (void)a; (void)n; *out = ptrval(KFile, vm.errfile); return true; }

/* ---- The keyboard functions, as iconx's on Unix ---- */

static bool rawmode(struct termios *old, bool echo, bool block) {
	if (tcgetattr(0, old) != 0)
		return false;
	struct termios t = *old;
	t.c_lflag &= ~(tcflag_t)ICANON;
	if (echo)
		t.c_lflag |= ECHO;
	else
		t.c_lflag &= ~(tcflag_t)ECHO;
	t.c_cc[VMIN] = block ? 1 : 0;
	t.c_cc[VTIME] = 0;
	tcsetattr(0, TCSANOW, &t);
	return true;
}

static bool getkey(bool echo, Value *out) {
	IOBuf *r = reader(vm.input);
	struct termios old;
	bool tty = rawmode(&old, echo, true);
	int c = rgetc(r);
	if (tty)
		tcsetattr(0, TCSANOW, &old);
	if (c < 0)
		return false;
	char ch = (char)c;
	*out = strval(strcopy(&ch, 1));
	return true;
}

FN(f_getch) { (void)b; (void)a; (void)n; return getkey(false, out); }
FN(f_getche) { (void)b; (void)a; (void)n; return getkey(true, out); }

FN(f_kbhit) {
	(void)b;
	(void)a;
	(void)n;
	IOBuf *r = reader(vm.input);
	*out = NULLV;
	if (r->len > r->pos)
		return true;
	struct termios old;
	bool tty = rawmode(&old, true, false);
	size_t k = rfill(r, 1);
	if (tty)
		tcsetattr(0, TCSANOW, &old);
	return k > 0 || !tty;
}

static Builtin ops[] = {
	{.name = "&input", .key = "&input", .fn = k_input},
	{.name = "&output", .key = "&output", .fn = k_output},
	{.name = "&errout", .key = "&errout", .fn = k_errout},
};

static Builtin fns[] = {
	{.name = "write", .fn = f_write}, {.name = "writes", .fn = f_writes},
	{.name = "stop", .fn = f_stop}, {.name = "open", .fn = f_open},
	{.name = "close", .fn = f_close}, {.name = "flush", .fn = f_flush},
	{.name = "read", .fn = f_read}, {.name = "reads", .fn = f_reads},
	{.name = "seek", .fn = f_seek}, {.name = "where", .fn = f_where},
	{.name = "remove", .fn = f_remove}, {.name = "rename", .fn = f_rename},
	{.name = "getenv", .fn = f_getenv}, {.name = "system", .fn = f_system},
	{.name = "getch", .fn = f_getch}, {.name = "getche", .fn = f_getche},
	{.name = "kbhit", .fn = f_kbhit}, {.name = "kill", .fn = f_kill},
	{.name = "arrived", .fn = f_arrived}, {.name = "ttysize", .fn = f_ttysize}, {.name = "wait", .gen = f_wait},
};

void file_fns_init(void) {
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
	for (size_t i = 0; i < sizeof fns / sizeof fns[0]; i++)
		reg(&fns[i], BuiltinFunction);
}

/* ---- Files for C functions (cfunc.c) ---- */

/* file_lend returns the descriptor beneath f for a C function, with how
 * it is open in iconx's terms (1 read, 2 write, 020 pipe), after
 * writing out what f has buffered; -1 if f is closed or a directory.
 * What f has read ahead stays in f's buffer, unseen by C. */
int file_lend(File *f, int *stat) {
	*stat = 0;
	if (f->closed || f->isdir)
		return -1;
	if (f->r)
		*stat |= 1;
	if (f->w) {
		*stat |= 2;
		wflush(WB(f));
	}
	if (f->pipe)
		*stat |= 020;
	IOBuf *b = f->r ? RB(f) : WB(f);
	return b ? b->fd : -1;
}

/* file_adopt makes a file of a stream a C function opened (icall.h's
 * RetFile): a pipe keeps its stream, for pclose; any other file keeps a
 * duplicate of its descriptor, and the stream is closed. */
File *file_adopt(FILE *fp, int stat, String name) {
	File *f = newfile("", false);
	f->name = name;
	int fd;
	fflush(fp);
	if (stat & 020) {
		fd = fileno(fp);
		f->pipe = true;
	} else {
		fd = dup(fileno(fp));
		fclose(fp);
		f->fd = fd;
	}
	if ((stat & 3) == 0)
		stat |= 1;
	if (stat & 1)
		f->r = (void *)newbuf(fd, 65536);
	if (stat & 2) {
		f->w = (void *)newbuf(fd, 65536);
		addfile(f);
	}
	if (f->pipe)
		((IOBuf *)(f->w ? f->w : f->r))->popen = fp;
	return f;
}

/* file_window makes the file value of a window (graphics.c): neither
 * read nor written through file.c's buffers. */
File *file_window(String name, void *binding) {
	File *f = newfile("", false);
	f->name = name;
	f->gfx = binding;
	return f;
}
