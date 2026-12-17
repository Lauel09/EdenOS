/* SPDX-License-Identifier: MPL-2.0
 * HB-L1-smp4-stress.c: 4-CPU ARM64 SMP real-workload stress gate (<400 LoC).
 * Concurrently runs for N seconds (default 60s):
 *   - 16-way posix_spawn/fork + waitpid
 *   - 4-thread mmap/mprotect/munmap + page-fault integrity checks
 *   - 2-pair cross-thread Mach port send/receive + 2-thread kqueue event churn
 *   - 4-thread HFS+ create/write/fsync/read-verify/rename/unlink + final sync
 */
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <sys/mount.h>

extern char **environ;

static atomic_int g_stop = 0, g_errors = 0, g_err_printed = 0;
static atomic_llong g_proc_ops = 0, g_vm_ops = 0, g_ipc_ops = 0, g_kq_ops = 0, g_fs_ops = 0;
static atomic_uint_fast64_t g_shared_counter = 0;
static const char *g_fs_dir = "/tmp/hb-smp4-fs";

static void record_err(const char *tag, int code) {
	atomic_fetch_add(&g_errors, 1);
	if (atomic_fetch_add(&g_err_printed, 1) < 20)
		fprintf(stderr, "HB-SMP4-ERR %s code=%d\n", tag, code);
}

static uint64_t now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

/* 1. 16-way posix_spawn / fork + waitpid */
static void *proc_worker(void *arg) {
	(void)arg;
	char *argv_true[] = { "/usr/bin/true", NULL };
	volatile uint64_t cow_word = 0xCAFEBABE12345678ULL;
	int round = 0;

	while (!atomic_load(&g_stop)) {
		pid_t pids[16];
		int expected[16], launched = 0;
		for (int i = 0; i < 16 && !atomic_load(&g_stop); i++) {
			if (((round + i) & 1) == 0) {
				pid_t pid = -1;
				int rc = posix_spawn(&pid, "/usr/bin/true", NULL, NULL, argv_true, environ);
				if (rc != 0) { record_err("posix_spawn", rc); continue; }
				pids[launched] = pid; expected[launched++] = 0;
			} else {
				pid_t pid = fork();
				if (pid < 0) { record_err("fork", errno); continue; }
				if (pid == 0) {
					cow_word ^= 0x55AAULL;
					_exit(cow_word == (0xCAFEBABE12345678ULL ^ 0x55AAULL) ? 42 : 99);
				}
				pids[launched] = pid; expected[launched++] = 42;
			}
		}
		for (int i = 0; i < launched; i++) {
			int st = 0;
			pid_t r;
			do { r = waitpid(pids[i], &st, 0); } while (r < 0 && errno == EINTR);
			if (r != pids[i]) record_err("waitpid", errno);
			else if (!WIFEXITED(st) || WEXITSTATUS(st) != expected[i]) record_err("child_status", st);
			else atomic_fetch_add(&g_proc_ops, 1);
		}
		round++;
	}
	return NULL;
}

/* 2. Concurrent mmap / mprotect / munmap + page-fault verification */
static void *vm_worker(void *arg) {
	uintptr_t tid = (uintptr_t)arg;
	size_t pgsz = (size_t)getpagesize(), npages = 16, len = pgsz * npages;
	uint64_t iter = 0;

	while (!atomic_load(&g_stop)) {
		uint8_t *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
		if (p == MAP_FAILED) { record_err("mmap", errno); usleep(1000); continue; }
		for (size_t pg = 0; pg < npages; pg++) {
			uint64_t pat = ((uint64_t)tid << 48) ^ (iter << 16) ^ (uint64_t)pg ^ 0xA1B2C3D4E5F60718ULL;
			uint64_t *w = (uint64_t *)(p + pg * pgsz);
			w[0] = pat;
			w[(pgsz / sizeof(uint64_t)) - 1] = ~pat;
		}
		if (mprotect(p, len, PROT_READ) != 0) record_err("mprotect_ro", errno);
		for (size_t pg = 0; pg < npages; pg++) {
			uint64_t pat = ((uint64_t)tid << 48) ^ (iter << 16) ^ (uint64_t)pg ^ 0xA1B2C3D4E5F60718ULL;
			uint64_t *w = (uint64_t *)(p + pg * pgsz);
			if (w[0] != pat || w[(pgsz / sizeof(uint64_t)) - 1] != ~pat) {
				record_err("vm_corrupt_ro", (int)pg); break;
			}
		}
		if (mprotect(p, len, PROT_READ | PROT_WRITE) != 0) record_err("mprotect_rw", errno);
		for (size_t pg = 0; pg < npages; pg++) {
			uint64_t *w = (uint64_t *)(p + pg * pgsz);
			uint64_t flipped = w[0] ^ 0x5A5A5A5A5A5A5A5AULL;
			w[0] = flipped;
			if (w[0] != flipped) { record_err("vm_corrupt_rw", (int)pg); break; }
		}
		if (munmap(p, len) != 0) record_err("munmap", errno);
		atomic_fetch_add(&g_shared_counter, 1);
		atomic_fetch_add(&g_vm_ops, 1);
		iter++;
	}
	return NULL;
}

/* 3a. Cross-thread Mach port send/receive */
struct ipc_pair { mach_port_t port; uint32_t pair_id; };
struct ipc_msg { mach_msg_header_t hdr; uint32_t pair_id, seq, magic; };

static void *ipc_sender(void *arg) {
	struct ipc_pair *ip = (struct ipc_pair *)arg;
	uint32_t seq = 1;
	while (!atomic_load(&g_stop)) {
		struct ipc_msg msg = {0};
		msg.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		msg.hdr.msgh_size = sizeof(msg);
		msg.hdr.msgh_remote_port = ip->port;
		msg.hdr.msgh_id = 0x4200 + (mach_msg_id_t)ip->pair_id;
		msg.pair_id = ip->pair_id;
		msg.seq = seq;
		msg.magic = seq ^ 0x5A5A1234U;
		kern_return_t kr = mach_msg(&msg.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
		    sizeof(msg), 0, MACH_PORT_NULL, 250, MACH_PORT_NULL);
		if (kr == MACH_SEND_TIMED_OUT) {
			if (atomic_load(&g_stop)) break;
			continue;
		}
		if (kr != KERN_SUCCESS) {
			if (!atomic_load(&g_stop)) record_err("mach_send", (int)kr);
			break;
		}
		seq++;
		if ((seq & 255) == 0) {
			mach_port_t tmp = MACH_PORT_NULL;
			if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &tmp) == KERN_SUCCESS) {
				mach_port_mod_refs(mach_task_self(), tmp, MACH_PORT_RIGHT_RECEIVE, -1);
			}
		}
	}
	return NULL;
}

static void *ipc_receiver(void *arg) {
	struct ipc_pair *ip = (struct ipc_pair *)arg;
	uint32_t expected_seq = 1;
	while (!atomic_load(&g_stop)) {
		struct { struct ipc_msg m; mach_msg_trailer_t trailer; } buf;
		memset(&buf, 0, sizeof(buf));
		kern_return_t kr = mach_msg(&buf.m.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
		    0, sizeof(buf), ip->port, 250, MACH_PORT_NULL);
		if (kr == MACH_RCV_TIMED_OUT) continue;
		if (kr != KERN_SUCCESS) {
			if (!atomic_load(&g_stop)) record_err("mach_rcv", (int)kr);
			break;
		}
		if (buf.m.pair_id != ip->pair_id || buf.m.seq != expected_seq ||
		    buf.m.magic != (expected_seq ^ 0x5A5A1234U))
			record_err("mach_corrupt", (int)buf.m.seq);
		expected_seq = buf.m.seq + 1;
		atomic_fetch_add(&g_ipc_ops, 1);
	}
	return NULL;
}

/* 3b. kqueue event churn */
static void *kq_worker(void *arg) {
	uintptr_t tid = (uintptr_t)arg;
	while (!atomic_load(&g_stop)) {
		int kq = kqueue(), pfd[2];
		if (kq < 0 || pipe(pfd) != 0) {
			record_err("kq_init", errno);
			if (kq >= 0) close(kq);
			usleep(1000);
			continue;
		}
		struct kevent chg[2], ev[4];
		EV_SET(&chg[0], (uintptr_t)pfd[0], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
		EV_SET(&chg[1], 100 + tid, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
		if (kevent(kq, chg, 2, NULL, 0, NULL) < 0) {
			record_err("kq_add", errno);
			close(pfd[0]); close(pfd[1]); close(kq);
			continue;
		}
		for (int round = 0; round < 128 && !atomic_load(&g_stop); round++) {
			uint8_t b = (uint8_t)(round & 0xff), rb = 0;
			if (write(pfd[1], &b, 1) != 1) { record_err("kq_write", errno); break; }
			struct kevent trig;
			EV_SET(&trig, 100 + tid, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
			struct timespec to = { 2, 0 };
			int n = kevent(kq, &trig, 1, ev, 4, &to);
			if (n <= 0) { record_err("kq_wait", n < 0 ? errno : ETIMEDOUT); break; }
			if (read(pfd[0], &rb, 1) != 1 || rb != b) { record_err("kq_read", errno); break; }
			atomic_fetch_add(&g_kq_ops, 1);
		}
		close(pfd[0]); close(pfd[1]); close(kq);
	}
	return NULL;
}

/* 4. Parallel HFS+ create / write / fsync / read-verify / rename / unlink */
static void *fs_worker(void *arg) {
	uintptr_t tid = (uintptr_t)arg;
	char path_a[256], path_b[256];
	uint8_t wbuf[4096], rbuf[4096];
	uint64_t iter = 0;
	snprintf(path_a, sizeof(path_a), "%s/t%lu-a.dat", g_fs_dir, (unsigned long)tid);
	snprintf(path_b, sizeof(path_b), "%s/t%lu-b.dat", g_fs_dir, (unsigned long)tid);

	while (!atomic_load(&g_stop)) {
		memset(wbuf, (uint8_t)(((tid + 1) * 37 + iter) & 0xff), sizeof(wbuf));
		wbuf[0] = (uint8_t)tid;
		wbuf[4095] = (uint8_t)(iter & 0xff);
		int fd = open(path_a, O_CREAT | O_RDWR | O_TRUNC, 0644);
		if (fd < 0) { record_err("fs_open", errno); usleep(2000); continue; }
		if (write(fd, wbuf, sizeof(wbuf)) != (ssize_t)sizeof(wbuf)) {
			record_err("fs_write", errno); close(fd); continue;
		}
		if (fsync(fd) != 0) record_err("fs_fsync", errno);
		if (pread(fd, rbuf, sizeof(rbuf), 0) != (ssize_t)sizeof(rbuf) ||
		    memcmp(wbuf, rbuf, sizeof(wbuf)) != 0)
			record_err("fs_verify", errno);
		close(fd);
		if (rename(path_a, path_b) != 0) record_err("fs_rename", errno);
		struct stat st;
		if (stat(path_b, &st) != 0 || st.st_size != (off_t)sizeof(wbuf)) record_err("fs_stat", errno);
		if (unlink(path_b) != 0) record_err("fs_unlink", errno);
		atomic_fetch_add(&g_fs_ops, 1);
		iter++;
	}
	unlink(path_a);
	unlink(path_b);
	return NULL;
}

int main(int argc, char **argv) {
	if (argc == 3 && strcmp(argv[1], "--unmount") == 0) {
		sync();
		if (unmount(argv[2], 0) != 0) { perror("unmount"); return 1; }
		return 0;
	}
	int duration_s = (argc > 1) ? atoi(argv[1]) : 60;
	if (duration_s < 5) duration_s = 5;
	if (argc > 2 && argv[2][0]) g_fs_dir = argv[2];

	int ncpu = 0, activecpu = 0;
	size_t sz = sizeof(int);
	sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);
	sz = sizeof(int);
	sysctlbyname("hw.activecpu", &activecpu, &sz, NULL, 0);
	printf("HB-SMP4-START duration=%ds ncpu=%d activecpu=%d fs_dir=%s\n", duration_s, ncpu, activecpu, g_fs_dir);
	fflush(stdout);
	if (ncpu < 4 || activecpu < 4) {
		fprintf(stderr, "HB-L1-SMP4-STRESS-FAIL expected >=4 CPUs, got ncpu=%d activecpu=%d\n",
		    ncpu, activecpu);
		return 1;
	}

	if (mkdir(g_fs_dir, 0755) != 0 && errno != EEXIST) {
		fprintf(stderr, "HB-L1-SMP4-STRESS-FAIL mkdir %s errno=%d\n", g_fs_dir, errno);
		return 1;
	}
	struct ipc_pair pairs[2];
	for (int i = 0; i < 2; i++) {
		pairs[i].pair_id = (uint32_t)i;
		kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &pairs[i].port);
		if (kr == KERN_SUCCESS)
			kr = mach_port_insert_right(mach_task_self(), pairs[i].port, pairs[i].port, MACH_MSG_TYPE_MAKE_SEND);
		if (kr != KERN_SUCCESS) {
			fprintf(stderr, "HB-L1-SMP4-STRESS-FAIL mach_port setup kr=%d\n", kr);
			return 1;
		}
	}

	pthread_t th_proc, th_vm[4], th_send[2], th_recv[2], th_kq[2], th_fs[4];
	pthread_create(&th_proc, NULL, proc_worker, NULL);
	for (uintptr_t i = 0; i < 4; i++) pthread_create(&th_vm[i], NULL, vm_worker, (void *)i);
	for (int i = 0; i < 2; i++) {
		pthread_create(&th_recv[i], NULL, ipc_receiver, &pairs[i]);
		pthread_create(&th_send[i], NULL, ipc_sender, &pairs[i]);
		pthread_create(&th_kq[i], NULL, kq_worker, (void *)(uintptr_t)i);
	}
	for (uintptr_t i = 0; i < 4; i++) pthread_create(&th_fs[i], NULL, fs_worker, (void *)i);

	uint64_t t0 = now_ms(), end_ms = t0 + (uint64_t)duration_s * 1000ULL;
	int next_tick = 15;
	while (now_ms() < end_ms) {
		sleep(1);
		int elapsed = (int)((now_ms() - t0) / 1000ULL);
		if (elapsed >= next_tick) {
			printf("HB-SMP4-TICK t=%ds proc=%lld vm=%lld ipc=%lld kq=%lld fs=%lld err=%d\n",
			    elapsed, atomic_load(&g_proc_ops), atomic_load(&g_vm_ops),
			    atomic_load(&g_ipc_ops), atomic_load(&g_kq_ops),
			    atomic_load(&g_fs_ops), atomic_load(&g_errors));
			fflush(stdout);
			next_tick += 15;
		}
	}

	atomic_store(&g_stop, 1);
	pthread_join(th_proc, NULL);
	for (int i = 0; i < 4; i++) pthread_join(th_vm[i], NULL);
	for (int i = 0; i < 2; i++) {
		pthread_join(th_send[i], NULL);
		pthread_join(th_recv[i], NULL);
		pthread_join(th_kq[i], NULL);
		mach_port_deallocate(mach_task_self(), pairs[i].port);
		mach_port_mod_refs(mach_task_self(), pairs[i].port, MACH_PORT_RIGHT_RECEIVE, -1);
	}
	for (int i = 0; i < 4; i++) pthread_join(th_fs[i], NULL);

	sync();
	if (strcmp(g_fs_dir, "/tmp/hb-smp4-fs") == 0) rmdir(g_fs_dir);

	int elapsed = (int)((now_ms() - t0) / 1000ULL);
	long long p = atomic_load(&g_proc_ops), v = atomic_load(&g_vm_ops),
	    m = atomic_load(&g_ipc_ops), k = atomic_load(&g_kq_ops), f = atomic_load(&g_fs_ops);
	int errs = atomic_load(&g_errors);
	printf("HB-SMP4-SUMMARY elapsed=%ds ncpu=%d activecpu=%d proc=%lld vm=%lld ipc=%lld kq=%lld fs=%lld errors=%d\n",
	    elapsed, ncpu, activecpu, p, v, m, k, f, errs);
	fflush(stdout);
	if (errs == 0 && p > 0 && v > 0 && m > 0 && k > 0 && f > 0) {
		printf("HB-L1-SMP4-STRESS-PASS\n");
		return 0;
	}
	printf("HB-L1-SMP4-STRESS-FAIL\n");
	return 1;
}
