/* SPDX-License-Identifier: MPL-2.0
 * HB-L1-smp4-probe.c: Shared 4-CPU SMP probe for ARM64 and AMD64 (x86_64).
 * Verifies:
 *   1. sysctl hw.ncpu == 4 and hw.activecpu == 4
 *   2. 8 concurrent worker threads across all 4 vCPUs:
 *      - 2 threads: fork + execve(/usr/bin/true) + COW/pipe waitpid
 *      - 2 threads: Mach port IPC ping-pong with sequence & payload integrity
 *      - 2 threads: mmap / mprotect / munmap TLB shootdowns
 *      - 2 threads: HFS+ concurrent file create/write/fsync/read/rename/unlink
 *                   with full SHA-256 verification
 */
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* ---- Minimal standalone FIPS 180-4 SHA-256 ---- */
typedef struct {
	uint32_t state[8];
	uint64_t bitlen;
	uint8_t  data[64];
	size_t   datalen;
} sha256_ctx_t;

static const uint32_t K256[64] = {
	0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
	0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
	0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
	0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
	0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
	0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
	0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
	0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static inline uint32_t ror32(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha256_transform(sha256_ctx_t *c, const uint8_t b[64]) {
	uint32_t w[64];
	for (int i = 0; i < 16; i++)
		w[i] = ((uint32_t)b[i*4] << 24) | ((uint32_t)b[i*4+1] << 16) |
		       ((uint32_t)b[i*4+2] << 8) | (uint32_t)b[i*4+3];
	for (int i = 16; i < 64; i++) {
		uint32_t s0 = ror32(w[i-15], 7) ^ ror32(w[i-15], 18) ^ (w[i-15] >> 3);
		uint32_t s1 = ror32(w[i-2], 17) ^ ror32(w[i-2], 19) ^ (w[i-2] >> 10);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	uint32_t a=c->state[0], b0=c->state[1], c0=c->state[2], d=c->state[3];
	uint32_t e=c->state[4], f=c->state[5], g=c->state[6], h=c->state[7];
	for (int i = 0; i < 64; i++) {
		uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + S1 + ch + K256[i] + w[i];
		uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
		uint32_t maj = (a & b0) ^ (a & c0) ^ (b0 & c0);
		uint32_t t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = c0; c0 = b0; b0 = a; a = t1 + t2;
	}
	c->state[0]+=a; c->state[1]+=b0; c->state[2]+=c0; c->state[3]+=d;
	c->state[4]+=e; c->state[5]+=f; c->state[6]+=g; c->state[7]+=h;
}

static void sha256_buf(const uint8_t *buf, size_t len, uint8_t out[32]) {
	sha256_ctx_t c = {
		.state = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
		          0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19},
		.bitlen = 0, .datalen = 0
	};
	for (size_t i = 0; i < len; i++) {
		c.data[c.datalen++] = buf[i];
		if (c.datalen == 64) {
			sha256_transform(&c, c.data);
			c.bitlen += 512;
			c.datalen = 0;
		}
	}
	size_t i = c.datalen;
	c.data[i++] = 0x80;
	if (i > 56) {
		while (i < 64) c.data[i++] = 0;
		sha256_transform(&c, c.data);
		i = 0;
	}
	while (i < 56) c.data[i++] = 0;
	c.bitlen += (uint64_t)c.datalen * 8ULL;
	for (int j = 7; j >= 0; j--)
		c.data[56 + (7 - j)] = (uint8_t)((c.bitlen >> (j * 8)) & 0xff);
	sha256_transform(&c, c.data);
	for (int j = 0; j < 8; j++) {
		out[j*4]   = (uint8_t)(c.state[j] >> 24);
		out[j*4+1] = (uint8_t)(c.state[j] >> 16);
		out[j*4+2] = (uint8_t)(c.state[j] >> 8);
		out[j*4+3] = (uint8_t)(c.state[j]);
	}
}

/* ---- Shared probe state ---- */
static atomic_int g_go = 0;
static atomic_int g_stop = 0;
static atomic_int g_errors = 0;
static atomic_int g_err_printed = 0;
static atomic_llong g_fork_ops = 0;
static atomic_llong g_ipc_ops = 0;
static atomic_llong g_vm_ops = 0;
static atomic_llong g_fs_ops = 0;

static const char *g_work_dir = "/tmp/hb-smp4-probe";

static void fail_err(const char *tag, int code) {
	atomic_fetch_add(&g_errors, 1);
	if (atomic_fetch_add(&g_err_printed, 1) < 24)
		fprintf(stderr, "SMP4_ERR tag=%s code=%d\n", tag, code);
}

static void wait_go(void) {
	while (!atomic_load_explicit(&g_go, memory_order_acquire))
		sched_yield();
}

/* ---- Workers 0..1: concurrent fork/exec + COW waitpid ---- */
static void *fork_exec_worker(void *arg) {
	int tid = (int)(intptr_t)arg;
	char *const argv_true[] = { "/usr/bin/true", NULL };
	char *const envp[] = { "PATH=/usr/bin:/bin", NULL };
	volatile uint64_t cow_val = 0x5A5A000012340000ULL ^ (uint64_t)tid;
	uint64_t iter = 0;

	wait_go();
	while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
		if ((iter & 1) == 0) {
			/* fork + execve("/usr/bin/true") */
			pid_t pid = fork();
			if (pid < 0) {
				if (errno == EAGAIN) { usleep(2000); continue; }
				fail_err("fork_exec", errno);
				break;
			}
			if (pid == 0) {
				execve("/usr/bin/true", argv_true, envp);
				_exit(127);
			}
			int st = 0;
			while (waitpid(pid, &st, 0) < 0) {
				if (errno != EINTR) { fail_err("waitpid_exec", errno); break; }
			}
			if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
				fail_err("exec_status", st);
			else
				atomic_fetch_add(&g_fork_ops, 1);
		} else {
			/* fork + COW verify + exit code */
			uint64_t expect = cow_val ^ iter;
			pid_t pid = fork();
			if (pid < 0) {
				if (errno == EAGAIN) { usleep(2000); continue; }
				fail_err("fork_cow", errno);
				break;
			}
			if (pid == 0) {
				cow_val ^= iter;
				_exit((cow_val == expect) ? 42 : 99);
			}
			int st = 0;
			while (waitpid(pid, &st, 0) < 0) {
				if (errno != EINTR) { fail_err("waitpid_cow", errno); break; }
			}
			if (!WIFEXITED(st) || WEXITSTATUS(st) != 42)
				fail_err("cow_status", st);
			else
				atomic_fetch_add(&g_fork_ops, 1);
		}
		iter++;
	}
	return NULL;
}

/* ---- Workers 2..3: Mach port IPC ping-pong (sender + receiver) ---- */
typedef struct {
	mach_msg_header_t hdr;
	uint64_t seq;
	uint64_t payload[6];
	uint64_t csum;
} ipc_msg_t;

typedef struct {
	ipc_msg_t          body;
	mach_msg_trailer_t trailer;
} ipc_rcv_t;

typedef struct {
	mach_port_t req_port;
	mach_port_t rep_port;
} ipc_ctx_t;

static uint64_t msg_checksum(uint64_t seq, const uint64_t p[6]) {
	uint64_t h = seq ^ 0x9e3779b97f4a7c15ULL;
	for (int i = 0; i < 6; i++)
		h = (h * 0xbf58476d1ce4e5b9ULL) ^ p[i];
	return h;
}

static void *ipc_client_worker(void *arg) {
	ipc_ctx_t *ctx = (ipc_ctx_t *)arg;
	uint64_t seq = 1;

	wait_go();
	while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
		ipc_rcv_t rcv;
		memset(&rcv, 0, sizeof(rcv));
		ipc_msg_t *msg = &rcv.body;
		msg->hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
		msg->hdr.msgh_size = sizeof(ipc_msg_t);
		msg->hdr.msgh_remote_port = ctx->req_port;
		msg->hdr.msgh_local_port = ctx->rep_port;
		msg->hdr.msgh_id = 0x5350;
		msg->seq = seq;
		for (int i = 0; i < 6; i++)
			msg->payload[i] = (seq << 8) ^ (uint64_t)(i * 0x11111111ULL);
		msg->csum = msg_checksum(seq, msg->payload);

		kern_return_t kr = mach_msg(&msg->hdr,
			MACH_SEND_MSG | MACH_RCV_MSG | MACH_RCV_TIMEOUT,
			sizeof(ipc_msg_t), sizeof(rcv), ctx->rep_port, 5000, MACH_PORT_NULL);
		if (kr != KERN_SUCCESS) {
			if (atomic_load(&g_stop)) break;
			fail_err("ipc_client", (int)kr);
			break;
		}
		if (msg->seq != seq + 1 || msg->csum != msg_checksum(msg->seq, msg->payload)) {
			fail_err("ipc_corrupt", (int)seq);
			break;
		}
		atomic_fetch_add(&g_ipc_ops, 1);
		seq += 2;
	}
	/* Send stop sentinel (seq = 0) so server exits cleanly */
	ipc_msg_t fin;
	memset(&fin, 0, sizeof(fin));
	fin.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	fin.hdr.msgh_size = sizeof(fin);
	fin.hdr.msgh_remote_port = ctx->req_port;
	fin.hdr.msgh_id = 0x5351;
	fin.seq = 0;
	mach_msg(&fin.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
		sizeof(fin), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL);
	return NULL;
}

static void *ipc_server_worker(void *arg) {
	ipc_ctx_t *ctx = (ipc_ctx_t *)arg;

	wait_go();
	for (;;) {
		ipc_rcv_t rcv;
		memset(&rcv, 0, sizeof(rcv));
		ipc_msg_t *msg = &rcv.body;
		kern_return_t kr = mach_msg(&msg->hdr,
			MACH_RCV_MSG | MACH_RCV_TIMEOUT,
			0, sizeof(rcv), ctx->req_port, 5000, MACH_PORT_NULL);
		if (kr == MACH_RCV_TIMED_OUT) {
			if (atomic_load(&g_stop)) break;
			continue;
		}
		if (kr != KERN_SUCCESS) {
			fail_err("ipc_server_rcv", (int)kr);
			break;
		}
		if (msg->hdr.msgh_id == 0x5351 || msg->seq == 0)
			break;
		if (msg->csum != msg_checksum(msg->seq, msg->payload)) {
			fail_err("ipc_srv_corrupt", (int)msg->seq);
			break;
		}
		mach_port_t reply_port = msg->hdr.msgh_remote_port;
		msg->hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
		msg->hdr.msgh_size = sizeof(ipc_msg_t);
		msg->hdr.msgh_remote_port = reply_port;
		msg->hdr.msgh_local_port = MACH_PORT_NULL;
		msg->seq += 1;
		for (int i = 0; i < 6; i++)
			msg->payload[i] ^= 0xA5A5A5A5A5A5A5A5ULL;
		msg->csum = msg_checksum(msg->seq, msg->payload);

		kr = mach_msg(&msg->hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
			sizeof(ipc_msg_t), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
		if (kr != KERN_SUCCESS) {
			fail_err("ipc_server_snd", (int)kr);
			break;
		}
	}
	return NULL;
}

/* ---- Workers 4..5: mmap / mprotect / munmap TLB shootdowns ---- */
static void *vm_tlb_worker(void *arg) {
	int tid = (int)(intptr_t)arg;
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	uint64_t iter = 0;

	wait_go();
	while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
		size_t npages = 4 + (iter & 7);
		size_t sz = npages * pg;
		uint64_t *p = mmap(NULL, sz, PROT_READ | PROT_WRITE,
		                   MAP_PRIVATE | MAP_ANON, -1, 0);
		if (p == MAP_FAILED) {
			fail_err("mmap", errno);
			break;
		}
		uint64_t pat = ((uint64_t)tid << 48) ^ (iter * 0x9e3779b97f4a7c15ULL) ^ 0xCAFEBABEULL;
		for (size_t i = 0; i < npages; i++)
			p[(i * pg) / sizeof(uint64_t)] = pat + i;

		if (mprotect(p, sz, PROT_READ) != 0) {
			fail_err("mprotect_ro", errno);
			munmap(p, sz);
			break;
		}
		for (size_t i = 0; i < npages; i++) {
			if (p[(i * pg) / sizeof(uint64_t)] != pat + i) {
				fail_err("vm_verify_ro", (int)i);
				break;
			}
		}
		if (mprotect(p, sz, PROT_READ | PROT_WRITE) != 0) {
			fail_err("mprotect_rw", errno);
			munmap(p, sz);
			break;
		}
		for (size_t i = 0; i < npages; i++)
			p[(i * pg) / sizeof(uint64_t)] ^= 0xFFFFFFFF00000000ULL;

		if (munmap(p, sz) != 0) {
			fail_err("munmap", errno);
			break;
		}
		atomic_fetch_add(&g_vm_ops, 1);
		iter++;
	}
	return NULL;
}

/* ---- Workers 6..7: HFS+ concurrent file R/W with SHA-256 verification ---- */
static void *fs_sha256_worker(void *arg) {
	int tid = (int)(intptr_t)arg;
	enum { MAX_BUF = 16384 };
	uint8_t *wbuf = malloc(MAX_BUF);
	uint8_t *rbuf = malloc(MAX_BUF);
	if (!wbuf || !rbuf) {
		fail_err("fs_malloc", ENOMEM);
		free(wbuf); free(rbuf);
		return NULL;
	}
	uint64_t iter = 0;
	char p1[256], p2[256];

	wait_go();
	while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
		size_t len = 4096 + ((iter * 1021ULL) % (MAX_BUF - 4096));
		uint64_t rng = ((uint64_t)tid << 40) ^ (iter * 0x2545F4914F6CDD1DULL) ^ 0x1337C0DEULL;
		for (size_t i = 0; i < len; i++) {
			rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
			wbuf[i] = (uint8_t)((rng * 0x2545F4914F6CDD1DULL) >> 56);
		}
		uint8_t sha_w[32], sha_r[32];
		sha256_buf(wbuf, len, sha_w);

		snprintf(p1, sizeof(p1), "%s/f_%d_%llu.tmp", g_work_dir, tid, (unsigned long long)(iter & 7));
		snprintf(p2, sizeof(p2), "%s/f_%d_%llu.dat", g_work_dir, tid, (unsigned long long)(iter & 7));

		int fd = open(p1, O_CREAT | O_TRUNC | O_RDWR, 0644);
		if (fd < 0) { fail_err("fs_open_w", errno); break; }

		size_t off = 0;
		while (off < len) {
			ssize_t n = write(fd, wbuf + off, len - off);
			if (n <= 0) { fail_err("fs_write", errno); break; }
			off += (size_t)n;
		}
		if (fsync(fd) != 0) fail_err("fs_fsync", errno);
		close(fd);

		if (rename(p1, p2) != 0) { fail_err("fs_rename", errno); break; }

		fd = open(p2, O_RDONLY);
		if (fd < 0) { fail_err("fs_open_r", errno); break; }
		off = 0;
		while (off < len) {
			ssize_t n = read(fd, rbuf + off, len - off);
			if (n <= 0) { fail_err("fs_read", errno); break; }
			off += (size_t)n;
		}
		close(fd);

		if (off != len) {
			fail_err("fs_short_read", (int)off);
		} else {
			sha256_buf(rbuf, len, sha_r);
			if (memcmp(sha_w, sha_r, 32) != 0)
				fail_err("fs_sha256_mismatch", tid);
		}
		if (unlink(p2) != 0) fail_err("fs_unlink", errno);
		atomic_fetch_add(&g_fs_ops, 1);
		iter++;
	}
	free(wbuf);
	free(rbuf);
	return NULL;
}

int main(int argc, char **argv) {
	int duration_s = 15;
	if (argc >= 2) duration_s = atoi(argv[1]);
	if (duration_s < 3) duration_s = 3;
	if (argc >= 3) g_work_dir = argv[2];

	/* 1. Verify sysctl hw.ncpu == 4 and hw.activecpu == 4 */
	int ncpu = 0, activecpu = 0;
	size_t sz = sizeof(int);
	if (sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0) != 0) {
		fprintf(stderr, "PROBE_SYSCTL=FAIL errno=%d\n", errno);
		return 1;
	}
	sz = sizeof(int);
	if (sysctlbyname("hw.activecpu", &activecpu, &sz, NULL, 0) != 0) {
		fprintf(stderr, "PROBE_SYSCTL=FAIL activecpu errno=%d\n", errno);
		return 1;
	}
#if defined(__aarch64__) || defined(__arm64__)
	const char *arch = "arm64";
#elif defined(__x86_64__)
	const char *arch = "x86_64";
#else
	const char *arch = "unknown";
#endif
	printf("PROBE_SYSCTL=%s arch=%s hw.ncpu=%d hw.activecpu=%d\n",
	       (ncpu == 4 && activecpu == 4) ? "OK" : "FAIL", arch, ncpu, activecpu);
	fflush(stdout);
	if (ncpu != 4 || activecpu != 4) return 1;

	mkdir(g_work_dir, 0755);

	/* Allocate Mach ports for IPC workers */
	ipc_ctx_t ipc;
	kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &ipc.req_port);
	if (kr != KERN_SUCCESS) { fprintf(stderr, "mach_port_allocate req failed %d\n", kr); return 1; }
	kr = mach_port_insert_right(mach_task_self(), ipc.req_port, ipc.req_port, MACH_MSG_TYPE_MAKE_SEND);
	if (kr != KERN_SUCCESS) { fprintf(stderr, "mach_port_insert_right failed %d\n", kr); return 1; }
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &ipc.rep_port);
	if (kr != KERN_SUCCESS) { fprintf(stderr, "mach_port_allocate rep failed %d\n", kr); return 1; }

	/* Launch 8 concurrent worker threads */
	pthread_t th[8];
	pthread_create(&th[0], NULL, fork_exec_worker, (void *)0);
	pthread_create(&th[1], NULL, fork_exec_worker, (void *)1);
	pthread_create(&th[2], NULL, ipc_server_worker, &ipc);
	pthread_create(&th[3], NULL, ipc_client_worker, &ipc);
	pthread_create(&th[4], NULL, vm_tlb_worker, (void *)4);
	pthread_create(&th[5], NULL, vm_tlb_worker, (void *)5);
	pthread_create(&th[6], NULL, fs_sha256_worker, (void *)6);
	pthread_create(&th[7], NULL, fs_sha256_worker, (void *)7);

	atomic_store_explicit(&g_go, 1, memory_order_release);
	sleep((unsigned)duration_s);
	atomic_store_explicit(&g_stop, 1, memory_order_release);

	for (int i = 0; i < 8; i++)
		pthread_join(th[i], NULL);

	sync();
	mach_port_destroy(mach_task_self(), ipc.req_port);
	mach_port_destroy(mach_task_self(), ipc.rep_port);

	long long fork_ops = atomic_load(&g_fork_ops);
	long long ipc_ops  = atomic_load(&g_ipc_ops);
	long long vm_ops   = atomic_load(&g_vm_ops);
	long long fs_ops   = atomic_load(&g_fs_ops);
	int errs           = atomic_load(&g_errors);

	printf("PROBE_FORK_EXEC=%s ops=%lld\n", (fork_ops > 0) ? "OK" : "FAIL", fork_ops);
	printf("PROBE_MACH_IPC=%s ops=%lld\n",  (ipc_ops  > 0) ? "OK" : "FAIL", ipc_ops);
	printf("PROBE_MMAP_TLB=%s ops=%lld\n",  (vm_ops   > 0) ? "OK" : "FAIL", vm_ops);
	printf("PROBE_HFS_SHA256=%s ops=%lld\n",(fs_ops   > 0) ? "OK" : "FAIL", fs_ops);

	if (errs == 0 && fork_ops > 0 && ipc_ops > 0 && vm_ops > 0 && fs_ops > 0) {
		printf("HB_L1_SMP4_PROBE_PASS arch=%s duration=%ds fork=%lld ipc=%lld vm=%lld fs=%lld\n",
		       arch, duration_s, fork_ops, ipc_ops, vm_ops, fs_ops);
		fflush(stdout);
		return 0;
	}
	printf("HB_L1_SMP4_PROBE_FAIL arch=%s errors=%d fork=%lld ipc=%lld vm=%lld fs=%lld\n",
	       arch, errs, fork_ops, ipc_ops, vm_ops, fs_ops);
	fflush(stdout);
	return 1;
}
