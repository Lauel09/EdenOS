/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Lauel09
 * Contributor email: 19989996+Lauel09@users.noreply.github.com
 * Year: 2026
 */
/*
 * Stuck-command test for the NVMe controller (issue #159).
 *
 * A simulated drive accepts commands and never completes them until the
 * controller is reset. Time is simulated in milliseconds, so the test
 * runs in well under a second on the host.
 *
 *   -DNVME_TEST_PRESENT  Model of the present IONVMEController wait
 *                        behaviour (no deadline, no abort, no reset).
 *   (default)            Driver built on the ported recovery logic in
 *                        Kernel/Extensions/IONVMEFamily/NVMeRecovery.c.
 *
 * Output: "CHECK <key>: <0|1>" lines and "FAILS=<n>". Exit status 0 only
 * when every check passes.
 *
 * Scope: the simulated drive is an in-memory disposable image. It does not
 * touch a disk. Unmap, 4K blocks, unaligned buffers and F_FULLFSYNC are not
 * covered here.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef NVME_TEST_PRESENT
#include "NVMeRecovery.h"
#endif

#define DEADLINE_MS    30000 /* a read, write or flush must finish in this */
#define IO_TIMEOUT_MS  10000 /* per-command deadline */
#define CAP_MS         60000 /* past this a waiter has hung */
#define STEP_MS          500
#define RESET_MS        2000 /* controller reset duration in the model */
#define LATE_DMA_MS    25000 /* when a stuck command would still touch its buffer */
#define NBLK               64
#define BS                512

static int fails;

/* Command pool; pool_n is reset by sim_init(). */
static int pool_n;

static void
check(const char *key, int ok)
{
	printf("CHECK %s: %d\n", key, ok ? 1 : 0);
	if (!ok)
		fails++;
}

/* Simulated drive, controller and disposable in-memory disk image. */
struct sim {
	int64_t now;
	bool stuck;             /* drive never posts completions until reset */
	bool bounce_dma_live;   /* stale device DMA can still touch the bounce */
	int64_t bounce_dma_at;
	unsigned bounce_gen;    /* current owner generation of the bounce */
	unsigned bounce_dma_gen;
	int violations;         /* bounce handed out while device still live */
	int corrupt;            /* stale DMA landed in another owner's buffer */
	int resets;
	bool reset_pending;
	int64_t reset_at;
	uint8_t disk[NBLK][BS];
};
static struct sim S;

static void
fill_block(uint64_t lba, uint8_t *b)
{
	for (int i = 0; i < BS; i++)
		b[i] = (uint8_t)(lba * 131 + i);
}

static uint32_t
crc_block(const uint8_t *b)
{
	uint32_t h = 2166136261u;
	for (int i = 0; i < BS; i++) {
		h ^= b[i];
		h *= 16777619u;
	}
	return h;
}

static void
sim_init(void)
{
	memset(&S, 0, sizeof(S));
	pool_n = 0;
	S.stuck = true;
	for (uint64_t l = 0; l < NBLK; l++)
		fill_block(l, S.disk[l]);
}

/* Command bookkeeping shared by both builds. */
struct gcmd {
#ifndef NVME_TEST_PRESENT
	struct nvme_tracker tr;	/* first member: tracker pointer is a gcmd pointer */
#endif
	int write;
	int flush;
	int bounce;
	int is_abort;
	int done;
	int status;		/* 0 success, -1 error */
	uint64_t lba;
	uint8_t buf[BS];
	int64_t submitted;
	struct gcmd *target;	/* abort: the command it asks to abort */
};


static struct gcmd pool[32];

static struct gcmd *
alloc_cmd(void)
{
	struct gcmd *c = &pool[pool_n++];
	memset(c, 0, sizeof(*c));
	c->submitted = S.now;
	return c;
}

static uint32_t
crc_expected(uint64_t lba)
{
	uint8_t b[BS];
	fill_block(lba, b);
	return crc_block(b);
}

#ifdef NVME_TEST_PRESENT
/* ------------------------------------------------------------------------
 * Present behaviour. Mirrors IONVMEController.cpp:
 *  - asyncReadWrite() fast path returns success and sets no deadline,
 *    so a command the drive never completes never calls its completion.
 *  - flush() waits for fInFlightCount == 0 with no deadline.
 *  - readWriteBounce() gives up after 10 s and releases fBounceLock while
 *    the command is still in flight. Nothing aborts or resets the drive.
 * ---------------------------------------------------------------------- */

/* Device-side hazards only; the present driver never resets. */
static void
present_step(void)
{
	S.now += STEP_MS;
	if (S.bounce_dma_live && S.now >= S.bounce_dma_at) {
		if (S.bounce_gen != S.bounce_dma_gen)
			S.corrupt++;
		S.bounce_dma_live = false;
	}
}

static struct gcmd *
present_async(int write, uint64_t lba)
{
	struct gcmd *c = alloc_cmd();
	c->write = write;
	c->lba = lba;
	/* Submitted to the stuck drive: nothing completes it. */
	return c;
}

static void
run_present(void)
{
	struct gcmd *r, *w, *f, *b1, *b2, *rr, *post;
	int inflight;

	/* S1: async read, no deadline. */
	sim_init();
	r = present_async(0, 3);
	while (!r->done && S.now < CAP_MS)
		present_step();
	check("ASYNC_READ_COMPLETES_WITHIN_30S", r->done && S.now <= DEADLINE_MS);

	/* S2: async write, no deadline. */
	sim_init();
	w = present_async(1, 4);
	while (!w->done && S.now < CAP_MS)
		present_step();
	check("ASYNC_WRITE_COMPLETES_WITHIN_30S", w->done && S.now <= DEADLINE_MS);

	/* S3: flush waits for in-flight writes with no deadline. */
	sim_init();
	(void)present_async(1, 7);
	inflight = 1;
	f = NULL;
	while (inflight > 0 && S.now < CAP_MS)
		present_step();
	if (inflight == 0)
		f = alloc_cmd();
	check("FLUSH_RETURNS_WITHIN_30S", f != NULL && S.now <= DEADLINE_MS);

	/* S4: bounce read times out at 10 s and releases the bounce lock. */
	sim_init();
	b1 = alloc_cmd();
	b1->bounce = 1;
	b1->lba = 9;
	S.bounce_gen = 1;
	S.bounce_dma_live = true;
	S.bounce_dma_gen = 1;
	S.bounce_dma_at = LATE_DMA_MS;
	while (S.now < IO_TIMEOUT_MS)
		present_step();
	b1->done = 1;
	b1->status = -1;		/* kIOReturnTimeout */
	/* Lock released; the next transfer takes the bounce buffer now. */
	if (S.bounce_dma_live)
		S.violations++;
	S.bounce_gen = 2;
	b2 = alloc_cmd();
	b2->bounce = 1;
	b2->write = 1;
	while (S.now < DEADLINE_MS)
		present_step();
	check("NO_BOUNCE_REUSE_WHILE_DEVICE_LIVE", S.violations == 0);
	check("NO_STALE_DMA_INTO_BOUNCE", S.corrupt == 0);

	/* S5: a read after the stuck command. No reset, so the drive stays stuck. */
	sim_init();
	rr = present_async(0, 2);
	while (!rr->done && S.now < CAP_MS)
		present_step();
	post = present_async(0, 5);
	while (!post->done && S.now < CAP_MS)
		present_step();
	check("POST_RESET_READ_OK", post->done && post->status == 0);
	check("POST_RESET_DATA_MATCH",
	    post->done && crc_block(post->buf) == crc_expected(5));
}

#else /* !NVME_TEST_PRESENT: ported recovery logic */

static struct nvme_recovery R;
static struct gcmd *bounce_owner;

static void
complete_cmd(struct gcmd *c, int status)
{
	nvme_recovery_complete(&R, &c->tr);
	c->done = 1;
	c->status = status;
	if (c->bounce && bounce_owner == c)
		bounce_owner = NULL;
}

static bool
op_fatal(void *ctx)
{
	(void)ctx;
	return false;
}

static void
op_poll(void *ctx)
{
	(void)ctx;	/* A stuck drive has no completions to reap. */
}

static void
dev_submit(struct gcmd *c)
{
	if (S.stuck) {
		if (c->bounce) {
			S.bounce_dma_live = true;
			S.bounce_dma_at = S.now + LATE_DMA_MS;
			S.bounce_dma_gen = S.bounce_gen;
		}
		return;
	}
	if (c->is_abort) {
		/* Healthy drive: the abort ran; the target was not aborted. */
		complete_cmd(c, 0);
		nvme_recovery_abort_done(&R, &c->target->tr, true);
		return;
	}
	if (c->flush)
		;	/* the in-memory image is always durable */
	else if (c->write)
		memcpy(S.disk[c->lba], c->buf, BS);
	else
		memcpy(c->buf, S.disk[c->lba], BS);
	complete_cmd(c, 0);
}

static int
op_send_abort(void *ctx, struct nvme_tracker *target_tr)
{
	struct gcmd *a;

	(void)ctx;
	if (pool_n >= (int)(sizeof(pool) / sizeof(pool[0])))
		return -1;
	a = alloc_cmd();
	a->is_abort = 1;
	a->target = (struct gcmd *)target_tr;
	a->tr.is_abort_cmd = true;
	nvme_recovery_submit(&R, &a->tr, S.now, IO_TIMEOUT_MS);
	dev_submit(a);
	return 0;
}

static void
op_begin_reset(void *ctx)
{
	(void)ctx;
	/* Controller disable (CC.EN = 0) stops all device DMA. */
	S.bounce_dma_live = false;
	S.resets++;
	S.reset_pending = true;
	S.reset_at = S.now + RESET_MS;
}

static void
op_fail_tr(void *ctx, struct nvme_tracker *tr)
{
	struct gcmd *c = (struct gcmd *)tr;

	(void)ctx;
	c->done = 1;
	c->status = -1;
	if (c->bounce && bounce_owner == c)
		bounce_owner = NULL;
}

static const struct nvme_recovery_ops OPS = {
	.ctx = NULL,
	.fatal = op_fatal,
	.poll = op_poll,
	.send_abort = op_send_abort,
	.begin_reset = op_begin_reset,
	.fail_tr = op_fail_tr,
};

static void
recovery_init(void)
{
	memset(&R, 0, sizeof(R));
	R.enable_aborts = true;
	R.acl = 3;
	R.ops = &OPS;
	bounce_owner = NULL;
}

static struct gcmd *
drv_io(int write, uint64_t lba, int bounce)
{
	struct gcmd *c = alloc_cmd();
	c->write = write;
	c->lba = lba;
	c->bounce = bounce;
	nvme_recovery_submit(&R, &c->tr, S.now, IO_TIMEOUT_MS);
	dev_submit(c);
	return c;
}

static void
step(void)
{
	S.now += STEP_MS;
	if (S.bounce_dma_live && S.now >= S.bounce_dma_at) {
		if (S.bounce_gen != S.bounce_dma_gen)
			S.corrupt++;
		S.bounce_dma_live = false;
	}
	if (S.reset_pending && S.now >= S.reset_at) {
		S.reset_pending = false;
		S.stuck = false;	/* controller comes back with a fresh drive */
		nvme_recovery_reset_done(&R);
	}
	nvme_recovery_timeout(&R, S.now);
}

static void
run_until_done(struct gcmd *c)
{
	while (!c->done && S.now < CAP_MS)
		step();
}

static int
io_outstanding(void)
{
	for (struct nvme_tracker *t = R.head; t; t = t->next)
		if (!t->is_abort_cmd)
			return 1;
	return 0;
}

static void
run_ported(void)
{
	struct gcmd *r, *w, *c1, *c2, *f, *s1, *s2;
	int64_t t0;

	/* S1: async read stuck: completes within the deadline. */
	sim_init();
	recovery_init();
	r = drv_io(0, 3, 0);
	run_until_done(r);
	check("ASYNC_READ_COMPLETES_WITHIN_30S", r->done && S.now <= DEADLINE_MS);

	/* S2: async write stuck: completes within the deadline. */
	sim_init();
	recovery_init();
	w = drv_io(1, 4, 0);
	run_until_done(w);
	check("ASYNC_WRITE_COMPLETES_WITHIN_30S", w->done && S.now <= DEADLINE_MS);

	/* S3: flush drains in-flight I/O (bounded by recovery), then runs. */
	sim_init();
	recovery_init();
	c1 = drv_io(1, 7, 0);
	(void)c1;
	while (io_outstanding() && S.now < CAP_MS)
		step();
	f = drv_io(0, 0, 0);
	f->flush = 1;
	nvme_recovery_submit(&R, &f->tr, S.now, IO_TIMEOUT_MS);
	dev_submit(f);
	run_until_done(f);
	check("FLUSH_RETURNS_WITHIN_30S", f->done && S.now <= DEADLINE_MS);

	/* S4: bounce buffer is not handed out until the drive can't DMA into it. */
	sim_init();
	recovery_init();
	S.bounce_gen = 1;
	c1 = drv_io(0, 9, 1);
	bounce_owner = c1;
	while (bounce_owner && S.now < CAP_MS)
		step();
	if (S.bounce_dma_live)
		S.violations++;
	S.bounce_gen = 2;
	c2 = alloc_cmd();
	c2->bounce = 1;
	c2->write = 1;
	bounce_owner = c2;
	nvme_recovery_submit(&R, &c2->tr, S.now, IO_TIMEOUT_MS);
	dev_submit(c2);
	run_until_done(c2);
	while (S.now < DEADLINE_MS)
		step();
	check("NO_BOUNCE_REUSE_WHILE_DEVICE_LIVE", S.violations == 0);
	check("NO_STALE_DMA_INTO_BOUNCE", S.corrupt == 0);

	/* S5: after a stuck command and reset, a new read works and matches. */
	sim_init();
	recovery_init();
	s1 = drv_io(0, 2, 0);
	run_until_done(s1);
	t0 = S.now;
	s2 = drv_io(0, 5, 0);
	run_until_done(s2);
	check("POST_RESET_READ_OK",
	    s1->done && s2->done && s2->status == 0 && S.now - t0 <= DEADLINE_MS);
	check("POST_RESET_DATA_MATCH",
	    s2->done && crc_block(s2->buf) == crc_expected(5));
	check("RESET_RAN", S.resets >= 1);
}
#endif

int
main(void)
{
#ifdef NVME_TEST_PRESENT
	printf("MODE: present (model of current IONVMEController wait behaviour)\n");
	run_present();
#else
	printf("MODE: ported (FreeBSD nvme_qpair timeout/abort/reset logic)\n");
	run_ported();
#endif
	printf("FAILS=%d\n", fails);
	return fails == 0 ? 0 : 1;
}
