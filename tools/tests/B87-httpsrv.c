/* SPDX-License-Identifier: MPL-2.0 */
/*
 * B87-httpsrv - tiny deterministic HTTP/1.1 server for the B87 curl probe.
 *
 *   B87-httpsrv <outdir>
 *
 * Binds 127.0.0.1:0, writes the port to <outdir>/port and creates
 * <outdir>/ready once listening, then serves connections until killed.
 * Every request appends "<n> <method> <path> <content-length>" to
 * <outdir>/requests.log and its body to <outdir>/body.<n>.
 *
 * Responses (Content-Type text/plain, Connection close):
 *   /missing*  404, body "not found\n"
 *   /slow*     200 after a 2 s delay, body "slow done\n"
 *   /echo*     200, body = request body
 *   anything   200, body "hello from B87\n"
 * HEAD gets the headers of the same response without the body.
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#define MAXHDR 16384
#define MAXBODY (1 << 20)

static const char *outdir;

static int read_full(int fd, char *buf, size_t n)
{
	size_t off = 0;
	while (off < n) {
		ssize_t r = read(fd, buf + off, n - off);
		if (r <= 0)
			return -1;
		off += (size_t)r;
	}
	return 0;
}

static void handle(int fd, int n)
{
	char hdr[MAXHDR + 1];
	size_t hlen = 0;
	char *body = NULL;
	size_t clen = 0, blen;
	char method[16] = "?";
	char path[512] = "?";
	const char *st;
	const char *resp;
	FILE *log;

	while (hlen < MAXHDR) {
		ssize_t r = read(fd, hdr + hlen, MAXHDR - hlen);
		if (r <= 0)
			break;
		hlen += (size_t)r;
		hdr[hlen] = 0;
		if (strstr(hdr, "\r\n\r\n"))
			break;
	}
	if (hlen == 0)
		return;
	hdr[hlen] = 0;
	sscanf(hdr, "%15s %511s", method, path);
	{
		char *h = hdr;
		while ((h = strcasestr(h, "content-length:")) != NULL) {
			clen = (size_t)strtoul(h + 15, NULL, 10);
			break;
		}
	}
	if (clen > 0 && clen <= MAXBODY) {
		size_t got = 0;
		char *hend = strstr(hdr, "\r\n\r\n");
		body = malloc(clen + 1);
		if (body == NULL)
			exit(1);
		if (hend) {
			size_t have = hlen - (size_t)(hend + 4 - hdr);
			if (have > clen)
				have = clen;
			memcpy(body, hend + 4, have);
			got = have;
		}
		if (got < clen && read_full(fd, body + got, clen - got) < 0)
			clen = got;
		body[clen] = 0;
	}
	{
		char p[600];
		snprintf(p, sizeof(p), "%s/requests.log", outdir);
		log = fopen(p, "a");
		if (log) {
			fprintf(log, "%d %s %s %zu\n", n, method, path, clen);
			fclose(log);
		}
	}
	if (body && clen > 0) {
		char p[600];
		FILE *bf;
		snprintf(p, sizeof(p), "%s/body.%d", outdir, n);
		bf = fopen(p, "wb");
		if (bf) {
			fwrite(body, 1, clen, bf);
			fclose(bf);
		}
	}
	if (strncmp(path, "/missing", 8) == 0) {
		st = "404 Not Found";
		resp = "not found\n";
		blen = strlen(resp);
	} else if (strncmp(path, "/slow", 5) == 0) {
		sleep(2);
		st = "200 OK";
		resp = "slow done\n";
		blen = strlen(resp);
	} else if (strncmp(path, "/echo", 5) == 0) {
		st = "200 OK";
		resp = body ? body : "";
		blen = clen;
	} else {
		st = "200 OK";
		resp = "hello from B87\n";
		blen = strlen(resp);
	}
	{
		char rh[256];
		int rl = snprintf(rh, sizeof(rh),
		    "HTTP/1.1 %s\r\nContent-Length: %zu\r\n"
		    "Content-Type: text/plain\r\nConnection: close\r\n\r\n",
		    st, blen);
		(void)write(fd, rh, (size_t)rl);
	}
	if (strcmp(method, "HEAD") != 0)
		(void)write(fd, resp, blen);
	free(body);
}

int main(int argc, char **argv)
{
	int s, one = 1, n = 0;
	struct sockaddr_in sa;
	socklen_t sl = sizeof(sa);
	char p[600];
	FILE *f;

	if (argc != 2) {
		fprintf(stderr, "usage: B87-httpsrv <outdir>\n");
		return 2;
	}
	outdir = argv[1];
	signal(SIGPIPE, SIG_IGN);
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0) {
		perror("socket");
		return 1;
	}
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sa.sin_port = 0;
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(s, 8) < 0) {
		perror("bind/listen");
		return 1;
	}
	if (getsockname(s, (struct sockaddr *)&sa, &sl) < 0) {
		perror("getsockname");
		return 1;
	}
	snprintf(p, sizeof(p), "%s/port", outdir);
	f = fopen(p, "w");
	if (f == NULL)
		return 1;
	fprintf(f, "%d\n", ntohs(sa.sin_port));
	fclose(f);
	snprintf(p, sizeof(p), "%s/ready", outdir);
	f = fopen(p, "w");
	if (f == NULL)
		return 1;
	fclose(f);
	for (;;) {
		int c = accept(s, NULL, NULL);
		if (c < 0)
			break;
		n++;
		handle(c, n);
		close(c);
	}
	close(s);
	return 0;
}
