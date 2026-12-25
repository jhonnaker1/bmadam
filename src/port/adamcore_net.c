/*
 * adamcore_net.c - adamcore's network calls (its src/net.h), for BMAdam.
 *
 * adamcore can serve AdamNet's devices from a FujiNet ("Bus over IP"):
 * it listens on a TCP port, and FujiNet-PC (FujiNet's program for a
 * computer, built for the ADAM) connects in. adamcore's own calls are
 * POSIX sockets, which Circle's C library doesn't have; these do the same
 * on the host's TCP connections (src/host.h: Circle's own sockets on the
 * Pi, the PC's in the simulator), with BMApple2's listening, as BMApple2's
 * and BMCoco's FujiNet do.
 *
 * Time and waits are real time: on the Pi the host's clock, which lets
 * Circle's network tasks run while waiting; in the PC simulator the PC's
 * own clock, as FujiNet-PC runs in real time and the simulator's clock
 * runs ahead of it. (host_tcp_wait() keeps what it found for the next
 * host_tcp_recv(), so a wait loses nothing.)
 *
 * The listening "socket" is a number of its own (one port only); the
 * others are the host's connections.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdint.h>

#include "net.h"

#include "../host.h"

#ifdef BMADAM_HOST_LIBC
#include <time.h>
#include <unistd.h>
#endif

#define LISTENER 1000

uint64_t net_now_ms(void)
{
#ifdef BMADAM_HOST_LIBC
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t) t.tv_sec * 1000u + (uint64_t) (t.tv_nsec / 1000000);
#else
	return (uint64_t) (host_time() * 1000.0);
#endif
}

void net_sleep_ms(int ms)
{
	if (ms <= 0)
		return;
#ifdef BMADAM_HOST_LIBC
	usleep((useconds_t) ms * 1000);
#else
	host_sleep_us((unsigned) ms * 1000);
#endif
}

int net_listen(const char *addr, int port)
{
	(void) addr;   /* every interface on the Pi; loopback in the simulator */
	return host_tcp_listen(port) ? LISTENER : -1;
}

int net_accept(int listen_fd)
{
	int fd = listen_fd == LISTENER ? host_tcp_accept() : -1;
	/* adamcore asks again, or gives up, long before the 1 s Circle takes to
	   send a packet lost on Wi-Fi again. 300 ms is above the 200 to 250 ms
	   other systems hold back their acknowledgements (from BMCoco). */
	if (fd >= 0)
		host_tcp_set_min_resend(fd, 300);
	return fd;
}

int net_read(int fd, void *buf, int n)
{
	if (fd < 0)
		return -1;
	if (n <= 0)
		return 0;
	return host_tcp_recv(fd, buf, (unsigned) n);   /* >0, 0 none yet, -1 closed */
}

int net_wait_readable(int fd, int timeout_ms)
{
	if (fd < 0)
		return -1;
	if (timeout_ms >= 0)
		return host_tcp_wait(fd, (unsigned) timeout_ms);
	for (;;) {
		int r = host_tcp_wait(fd, 1000);
		if (r != 0)
			return r;
	}
}

int net_write(int fd, const void *buf, int n)
{
	const uint8_t *p = buf;
	int all = n;
	uint64_t give_up = net_now_ms() + 2000;
	while (n > 0) {
		int sent = host_tcp_send(fd, p, (unsigned) n);
		if (sent < 0)
			return -1;
		if (sent == 0) {
			if (net_now_ms() > give_up)
				return -1;
			net_sleep_ms(1);
			continue;
		}
		p += sent;
		n -= sent;
	}
	return all;
}

void net_close(int fd)
{
	if (fd != LISTENER && fd >= 0)
		host_tcp_close(fd);
}
