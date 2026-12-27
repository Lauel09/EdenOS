/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Lauel09
 * Contributor email: 19989996+Lauel09@users.noreply.github.com
 * Year: 2026
 */
/*
 * Timeout, abort and reset decisions for the NVMe queue pair.
 *
 * Ported from nvme_qpair_timeout(), nvme_abort_complete() and
 * nvme_qpair_submit_tracker() in FreeBSD sys/dev/nvme/nvme_qpair.c
 * (commit 23ad750008374f8906f1afb68acc1d2a2a24a5c5). The FreeBSD
 * copyright and licence notice is kept in NVMeRecovery.c.
 */
#ifndef _PD_NVME_RECOVERY_H
#define _PD_NVME_RECOVERY_H

#include <stdbool.h>
#include <stdint.h>

#define NVME_RECOVERY_NO_DEADLINE INT64_MAX

#define NVME_ABORT_NONE   0 /* No abort submitted */
#define NVME_ABORT_SENT   1 /* Abort submitted, not yet completed */
#define NVME_ABORT_FAILED 2 /* Abort did not abort the command */

#define NVME_MAX_ABORTS_PER_PASS 16

enum nvme_recovery_state {
	RECOVERY_NONE = 0, /* Normal operations */
	RECOVERY_WAITING,  /* Waiting for the reset to complete */
};

struct nvme_tracker {
	struct nvme_tracker *next;	/* Outstanding list, submission order */
	uint16_t cid;
	bool is_abort_cmd;
	int abort_state;
	int64_t deadline;		/* Milliseconds; NVME_RECOVERY_NO_DEADLINE for async */
};

struct nvme_recovery_ops {
	void *ctx;
	/* Return true if CSTS reads all 1s or CFS is set. */
	bool (*fatal)(void *ctx);
	/* Reap completions that an interrupt may have missed. */
	void (*poll)(void *ctx);
	/* Submit an abort for tr. Return 0 when the abort was sent. */
	int (*send_abort)(void *ctx, struct nvme_tracker *tr);
	/* Start a controller reset; call nvme_recovery_reset_done() when it ends. */
	void (*begin_reset)(void *ctx);
	/* Complete tr with an error; called for every outstanding tracker on reset. */
	void (*fail_tr)(void *ctx, struct nvme_tracker *tr);
};

struct nvme_recovery {
	struct nvme_tracker *head;
	struct nvme_tracker *tail;
	enum nvme_recovery_state state;
	bool enable_aborts;
	uint32_t outstanding_aborts;
	uint32_t acl;			/* Abort Command Limit from Identify */
	const struct nvme_recovery_ops *ops;
};

void nvme_recovery_submit(struct nvme_recovery *r, struct nvme_tracker *tr,
    int64_t now, int64_t timeout_ms);
void nvme_recovery_complete(struct nvme_recovery *r, struct nvme_tracker *tr);
void nvme_recovery_abort_done(struct nvme_recovery *r,
    struct nvme_tracker *target, bool not_aborted);
int  nvme_recovery_timeout(struct nvme_recovery *r, int64_t now);
void nvme_recovery_reset_done(struct nvme_recovery *r);

#endif /* _PD_NVME_RECOVERY_H */
