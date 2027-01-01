/*
 * wake.h -- for the servers whose events come from another thread (SDL's
 * and Cocoa's): the reader waits for one and for the client's socket at
 * once, by poll, the other thread writing to a pipe as it queues one.
 * MIT licence, see ../LICENSE.md.
 */
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>

static int wakefd[2] = { -1, -1 };

static void wake_init(void)
{
   if (pipe(wakefd) != 0)
      return;
   for (int i = 0; i < 2; i++) {
      fcntl(wakefd[i], F_SETFL, O_NONBLOCK);
      fcntl(wakefd[i], F_SETFD, FD_CLOEXEC);
   }
}

/* an event is queued: full is as good as another byte */
static void wake(void)
{
   static pthread_once_t once = PTHREAD_ONCE_INIT;
   pthread_once(&once, wake_init);
   if (write(wakefd[1], "", 1) < 0)
      return;
}

/* wait for wake, for fd (if not -1), or ms milliseconds (-1: for ever).
 * Call forget, then look at the queue, then this: one queued between is
 * then never slept through. */
static void wake_forget(void)
{
   char b[64];
   wake();				/* made by now, and something to read */
   while (read(wakefd[0], b, sizeof b) == (ssize_t)sizeof b)
      ;
}

static void wake_wait(int ms, int fd)
{
   struct pollfd p[2] = { { wakefd[0], POLLIN, 0 }, { fd, POLLIN, 0 } };
   poll(p, fd < 0 ? 1 : 2, ms);
}
