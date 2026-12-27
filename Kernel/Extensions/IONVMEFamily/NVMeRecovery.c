/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2012-2014 Intel Corporation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Modifications for EdenOS (2026): only the timeout, abort and reset
 * decision logic is ported, as a plain C state machine with no kernel
 * locks, callouts or taskqueues. The caller supplies the device hooks.
 * The decision logic follows nvme_qpair_timeout(), nvme_abort_complete()
 * and nvme_qpair_submit_tracker() in the FreeBSD source.
 */

#include "NVMeRecovery.h"

#include <stddef.h>

static bool
nvme_recovery_contains(const struct nvme_recovery *r, const struct nvme_tracker *tr)
{
	for (const struct nvme_tracker *t = r->head; t != NULL; t = t->next)
		if (t == tr)
			return true;
	return false;
}

void
nvme_recovery_submit(struct nvme_recovery *r, struct nvme_tracker *tr,
    int64_t now, int64_t timeout_ms)
{
	tr->next = NULL;
	tr->abort_state = NVME_ABORT_NONE;
	tr->deadline = timeout_ms < 0 ? NVME_RECOVERY_NO_DEADLINE :
	    now + timeout_ms;
	if (r->tail != NULL)
		r->tail->next = tr;
	else
		r->head = tr;
	r->tail = tr;
}

void
nvme_recovery_complete(struct nvme_recovery *r, struct nvme_tracker *tr)
{
	struct nvme_tracker *prev = NULL;

	for (struct nvme_tracker *t = r->head; t != NULL; prev = t, t = t->next) {
		if (t != tr)
			continue;
		if (prev != NULL)
			prev->next = t->next;
		else
			r->head = t->next;
		if (r->tail == t)
			r->tail = prev;
		t->next = NULL;
		return;
	}
}

/*
 * An abort completed. If the drive did not abort the target, the target
 * is marked as failed so that the next timeout pass resets the controller.
 */
void
nvme_recovery_abort_done(struct nvme_recovery *r, struct nvme_tracker *target,
    bool not_aborted)
{
	r->outstanding_aborts--;
	if (not_aborted && nvme_recovery_contains(r, target) &&
	    target->abort_state == NVME_ABORT_SENT)
		target->abort_state = NVME_ABORT_FAILED;
}

static int
nvme_recovery_begin_reset(struct nvme_recovery *r)
{
	r->state = RECOVERY_WAITING;
	r->ops->begin_reset(r->ops->ctx);
	return 1;
}

/*
 * One pass of the qpair watchdog. Returns nonzero to keep the watchdog
 * armed, zero when nothing is outstanding.
 */
int
nvme_recovery_timeout(struct nvme_recovery *r, int64_t now)
{
	struct nvme_tracker *tr;
	struct nvme_tracker *abort_tr[NVME_MAX_ABORTS_PER_PASS];
	bool idle = true;
	bool fast = false;
	unsigned naborts = 0;
	unsigned i;

	switch (r->state) {
	case RECOVERY_NONE:
		if (r->ops->fatal(r->ops->ctx))
			return nvme_recovery_begin_reset(r);

		/* Fast check: nothing timed out, so nothing to do. */
		for (tr = r->head; tr != NULL; tr = tr->next) {
			if (tr->deadline == NVME_RECOVERY_NO_DEADLINE)
				continue;
			idle = false;
			if (now <= tr->deadline)
				fast = true;
			break;
		}
		if (idle || fast)
			break;

		/* A stale command may mean a missed interrupt: poll once. */
		r->ops->poll(r->ops->ctx);

		idle = true;
		for (tr = r->head; tr != NULL; tr = tr->next) {
			if (tr->deadline == NVME_RECOVERY_NO_DEADLINE)
				continue;
			idle = false;
			if (now <= tr->deadline)
				break;
			if (r->enable_aborts && tr->abort_state == NVME_ABORT_NONE &&
			    !tr->is_abort_cmd) {
				if (naborts < NVME_MAX_ABORTS_PER_PASS)
					abort_tr[naborts++] = tr;
			} else if (r->enable_aborts &&
			    tr->abort_state == NVME_ABORT_SENT) {
				continue;
			} else {
				/* A live command the drive won't abort: reset. */
				return nvme_recovery_begin_reset(r);
			}
		}

		for (i = 0; i < naborts; i++) {
			if (r->outstanding_aborts > r->acl)
				break;
			r->outstanding_aborts++;
			abort_tr[i]->abort_state = NVME_ABORT_SENT;
		}
		naborts = i;

		for (i = 0; i < naborts; i++) {
			tr = abort_tr[i];
			if (r->ops->send_abort(r->ops->ctx, tr) == 0)
				continue;
			/* Not sent: retry on a later pass. */
			if (nvme_recovery_contains(r, tr) &&
			    tr->abort_state == NVME_ABORT_SENT)
				tr->abort_state = NVME_ABORT_NONE;
			r->outstanding_aborts--;
		}
		break;

	case RECOVERY_WAITING:
		idle = false;	/* keep polling until the reset ends */
		break;
	}

	return idle ? 0 : 1;
}

/*
 * The controller reset finished. Every command still outstanding is
 * failed, because the drive has discarded them. Only now may their
 * buffers be reused.
 */
void
nvme_recovery_reset_done(struct nvme_recovery *r)
{
	struct nvme_tracker *tr;

	while ((tr = r->head) != NULL) {
		r->head = tr->next;
		tr->next = NULL;
		r->ops->fail_tr(r->ops->ctx, tr);
	}
	r->tail = NULL;
	r->outstanding_aborts = 0;
	r->state = RECOVERY_NONE;
}
