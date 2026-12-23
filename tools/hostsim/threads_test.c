/*
 * threads_test.c - tests src/port/circle/threads.c, the cooperative threads
 * Amiberry runs on, with bmnet's waits (src/port/bmnet.c) as Amiberry's
 * bsdsocket.library uses them: a thread waits in poll() for the Amiga's
 * sockets and a pipe, and the one that started it writes to the pipe and
 * joins it.
 *
 *   make -C tools/hostsim build/threads_test && tools/hostsim/build/threads_test
 *
 * On the PC's real clock; its pthread calls are BMAmiga's (the Makefile
 * renames them, as it does Amiberry's).
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/time.h>

#include "../../src/host.h"
#define BMNET_IMPLEMENTATION
#include "../../src/port/bmnet.h"

int bma_usleep(useconds_t us);
void bma_threads_yield(void);

/* ---- host.h: the PC's clock, and no network ------------------------------ */

double host_time(void)
{
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return tv.tv_sec + tv.tv_usec / 1e6;
}
void host_sleep_us(unsigned us) { usleep(us); }
int host_tcp_connect(const char *host, const char *port) { (void) host; (void) port; return -1; }
int host_tcp_send(int s, const void *d, unsigned n) { (void) s; (void) d; (void) n; return -1; }
int host_tcp_recv(int s, void *d, unsigned n) { (void) s; (void) d; (void) n; return -1; }
void host_tcp_close(int s) { (void) s; }
int host_udp_open(void) { return -1; }
int host_udp_send(int s, uint32_t ip, unsigned port, const void *d, unsigned n)
{ (void) s; (void) ip; (void) port; (void) d; (void) n; return -1; }
int host_udp_recv(int s, void *d, unsigned n, uint32_t *ip, unsigned *port)
{ (void) s; (void) d; (void) n; (void) ip; (void) port; return -1; }
void host_udp_close(int s) { (void) s; }
int host_run_in_background(void (*fn)(void *arg), void *arg) { (void) fn; (void) arg; return 0; }
int host_dns_server(uint32_t *ip) { (void) ip; return 0; }

/* ---- The tests ----------------------------------------------------------- */

static int failures;

#define CHECK(cond, what) do { \
	if (cond) printf("PASS  threads: %s\n", what); \
	else { printf("FAIL  threads: %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

struct waiter {
	int fds[2];
	int ms;
	int result, revents;
	int done;
};

static void *wait_in_poll(void *arg)
{
	struct waiter *w = arg;
	struct pollfd p = {w->fds[0], POLLIN, 0};
	w->result = bmnet_poll(&p, 1, w->ms);
	w->revents = p.revents;
	w->done = 1;
	return w;
}

static void *wait_in_select(void *arg)
{
	struct waiter *w = arg;
	/* Only as many words as the descriptor needs, as host_wait_poll()
	   makes them on macOS; the one after must be left alone. */
	uint32_t bits[(BMNET_FD_BASE + BMNET_MAX) / 32 + 1];
	int words = w->fds[0] / 32 + 1;
	memset(bits, 0, sizeof bits);
	bits[words] = 0xdeadbeef;
	bits[w->fds[0] / 32] |= 1u << (w->fds[0] % 32);
	w->result = bmnet_select(w->fds[0] + 1, (bmnet_fd_set *) bits, NULL, NULL, NULL);
	w->revents = bits[words] == 0xdeadbeef && (bits[w->fds[0] / 32] >> (w->fds[0] % 32) & 1);
	w->done = 1;
	return w;
}

static void *sleeper(void *arg)
{
	bma_usleep(30000);
	*(int *) arg = 1;
	return NULL;
}

/* An Amiga program's WaitSelect(): on a thread of its own, it starts the
   one that waits, stops it and joins it. */
static void *stop_and_join(void *arg)
{
	struct waiter *w = arg;
	pthread_t t;
	void *result = NULL;
	double t0;
	pthread_create(&t, NULL, wait_in_poll, w);
	bma_usleep(25000);              /* it is in its wait */
	CHECK(!w->done, "a thread waits in poll() while another goes on");
	t0 = host_time();
	bmnet_write(w->fds[1], "x", 1);
	CHECK(pthread_join(t, &result) == 0 && result == w && w->done,
	      "joined once its wait is over, not before");
	CHECK(host_time() - t0 < 0.005, "which writing to its pipe ends at once");
	CHECK(w->result == 1 && w->revents == POLLIN, "poll() says that the pipe can be read");
	return NULL;
}

int main(void)
{
	struct waiter w;
	pthread_t t, u;
	int flag = 0, i;
	double t0;

	memset(&w, 0, sizeof w);
	bmnet_pipe(w.fds);
	w.ms = -1;
	pthread_create(&t, NULL, stop_and_join, &w);
	CHECK(pthread_join(t, NULL) == 0, "the thread that joins can be joined");

	/* The same from the emulation's own thread, and with select(). */
	bmnet_read(w.fds[0], &i, 1);
	w.done = 0;
	pthread_create(&t, NULL, wait_in_select, &w);
	bma_threads_yield();
	CHECK(!w.done, "a thread waits in select()");
	bmnet_write(w.fds[1], "x", 1);
	CHECK(pthread_join(t, NULL) == 0 && w.done && w.result == 1 && w.revents,
	      "and is joined, having touched only its set's words");

	bmnet_read(w.fds[0], &i, 1);
	w.done = 0;
	w.ms = 50;
	t0 = host_time();
	pthread_create(&t, NULL, wait_in_poll, &w);
	CHECK(pthread_join(t, NULL) == 0 && w.done && w.result == 0
	      && host_time() - t0 >= 0.045 && host_time() - t0 < 0.5,
	      "poll() waits its timeout when nothing comes");

	pthread_create(&t, NULL, sleeper, &flag);
	pthread_create(&u, NULL, sleeper, &i);
	CHECK(pthread_join(t, NULL) == 0 && flag == 1, "joining a thread that sleeps waits for it");
	pthread_join(u, NULL);

	w.done = 0;
	w.ms = -1;
	pthread_create(&t, NULL, wait_in_poll, &w);
	bma_threads_yield();
	bmnet_close(w.fds[1]);
	CHECK(pthread_join(t, NULL) == 0 && w.revents == POLLIN, "closing the other end ends the wait too");
	bmnet_close(w.fds[0]);
	if (failures)
		printf("%d thread test(s) failed.\n", failures);
	return failures != 0;
}
