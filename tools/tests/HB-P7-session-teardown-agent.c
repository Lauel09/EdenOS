/* SPDX-License-Identifier: MPL-2.0
 *
 * HB-P7-session-teardown-agent.c — Tiny native helper for P7-T6 gate:
 *   --normal <ready_file>   : exits cleanly on SIGTERM
 *   --stubborn <ready_file> : ignores SIGTERM (must be SIGKILL'd by bootout)
 *   --now-ms                : prints CLOCK_MONOTONIC milliseconds
 *   --sha256 <file>         : prints lowercase hex SHA-256 via CommonCrypto
 */

#include <CommonCrypto/CommonDigest.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;

static void
on_sigterm(int sig)
{
	(void)sig;
	g_stop = 1;
	_exit(0);
}

static int
cmd_now_ms(void)
{
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
		return 1;
	}
	unsigned long long ms = (unsigned long long)ts.tv_sec * 1000ULL +
	    (unsigned long long)ts.tv_nsec / 1000000ULL;
	printf("%llu\n", ms);
	return 0;
}

static int
cmd_sha256(const char *path)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		perror("open");
		return 1;
	}
	CC_SHA256_CTX ctx;
	CC_SHA256_Init(&ctx);
	unsigned char buf[4096];
	ssize_t n;
	while ((n = read(fd, buf, sizeof(buf))) > 0) {
		CC_SHA256_Update(&ctx, buf, (CC_LONG)n);
	}
	close(fd);
	if (n < 0) {
		perror("read");
		return 1;
	}
	unsigned char digest[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256_Final(digest, &ctx);
	for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) {
		printf("%02x", digest[i]);
	}
	printf("\n");
	return 0;
}

static int
run_agent(bool stubborn, const char *ready_file)
{
	if (stubborn) {
		signal(SIGTERM, SIG_IGN);
	} else {
		signal(SIGTERM, on_sigterm);
	}

	if (ready_file != NULL) {
		char tmp[512];
		snprintf(tmp, sizeof(tmp), "%s.tmp.%d", ready_file, (int)getpid());
		FILE *f = fopen(tmp, "w");
		if (f != NULL) {
			fprintf(f, "pid=%d uid=%u euid=%u mode=%s\n",
			    (int)getpid(), (unsigned)getuid(), (unsigned)geteuid(),
			    stubborn ? "stubborn" : "normal");
			fclose(f);
			(void)rename(tmp, ready_file);
		}
	}

	while (!g_stop) {
		usleep(50000);
	}
	return 0;
}

int
main(int argc, char *argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--now-ms") == 0) {
		return cmd_now_ms();
	}
	if (argc >= 3 && strcmp(argv[1], "--sha256") == 0) {
		return cmd_sha256(argv[2]);
	}
	if (argc >= 3 && strcmp(argv[1], "--normal") == 0) {
		return run_agent(false, argv[2]);
	}
	if (argc >= 3 && strcmp(argv[1], "--stubborn") == 0) {
		return run_agent(true, argv[2]);
	}
	fprintf(stderr, "usage: %s --normal <ready> | --stubborn <ready> | --now-ms | --sha256 <file>\n", argv[0]);
	return 2;
}
