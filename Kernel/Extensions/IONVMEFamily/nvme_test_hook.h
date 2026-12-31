/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Test-only hooks for the NVMe recovery gate.  Compiled only when
 * NVME_EDEN_TEST_HOOK is defined; the shipped kext never contains this.
 */
#ifndef _NVME_TEST_HOOK_H
#define _NVME_TEST_HOOK_H

#ifdef NVME_EDEN_TEST_HOOK

#ifdef __cplusplus
extern "C" {
#endif

extern int nvme_test_mode;
extern int nvme_test_epoch;
extern int nvme_test_opcode;
extern int nvme_test_abort_complete;
extern int nvme_test_timeout_s;
extern int nvme_test_admin_timeout_s;
extern int nvme_test_enable_aborts;
extern int nvme_test_retry_count;
extern int nvme_test_dropped;
extern int nvme_test_abort_synth;

struct nvme_controller;
struct nvme_qpair;
struct nvme_tracker;

void nvme_test_hook_register(void);
void nvme_test_hook_attach(struct nvme_controller *ctrlr);
void nvme_test_hook_detach(struct nvme_controller *ctrlr);
void nvme_test_hook_apply(struct nvme_controller *ctrlr);
int nvme_test_hook_drop_cqe(struct nvme_qpair *qpair,
    struct nvme_tracker *tr);
int nvme_test_hook_take_stalled(struct nvme_tracker **stalledp);

#ifdef __cplusplus
}
#endif

#endif /* NVME_EDEN_TEST_HOOK */

#endif /* _NVME_TEST_HOOK_H */
