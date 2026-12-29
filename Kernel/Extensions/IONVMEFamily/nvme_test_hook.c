/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Test-only fault injection for the NVMe recovery gate.  This file is built
 * only with NVME_EDEN_TEST_HOOK and is not part of the shipped kext.
 */
#include "nvme_private.h"
#include "nvme_test_hook.h"

static struct nvme_controller *nvme_test_ctrlr;
static struct nvme_tracker *nvme_test_stalled;
static int nvme_test_last_epoch = -1;
static bool nvme_test_mode1_done;
static int nvme_test_applied_timeout;
static int nvme_test_applied_admin_timeout;
static int nvme_test_applied_aborts;
static int nvme_test_applied_retries;
static bool nvme_test_mode2_logged;

void
nvme_test_hook_attach(struct nvme_controller *ctrlr)
{
    nvme_test_hook_register();
    nvme_test_ctrlr = ctrlr;
    nvme_test_stalled = NULL;
    nvme_test_last_epoch = -1;
    nvme_test_mode1_done = false;
    nvme_test_applied_timeout = -1;
    nvme_test_applied_admin_timeout = -1;
    nvme_test_applied_aborts = -2;
    nvme_test_applied_retries = -2;
    nvme_test_mode2_logged = false;
    nvme_test_dropped = 0;
    nvme_test_abort_synth = 0;
}

void
nvme_test_hook_detach(struct nvme_controller *ctrlr)
{
    if (nvme_test_ctrlr == ctrlr) {
        nvme_test_ctrlr = NULL;
        nvme_test_stalled = NULL;
    }
}

void
nvme_test_hook_apply(struct nvme_controller *ctrlr)
{
    if (ctrlr == NULL)
        return;
    if (nvme_test_timeout_s >= 5 &&
        nvme_test_timeout_s != nvme_test_applied_timeout) {
        ctrlr->timeout_period = nvme_test_timeout_s;
        nvme_test_applied_timeout = nvme_test_timeout_s;
    }
    if (nvme_test_admin_timeout_s >= 5 &&
        nvme_test_admin_timeout_s != nvme_test_applied_admin_timeout) {
        ctrlr->admin_timeout_period = nvme_test_admin_timeout_s;
        nvme_test_applied_admin_timeout = nvme_test_admin_timeout_s;
    }
    if (nvme_test_enable_aborts >= 0 &&
        nvme_test_enable_aborts != nvme_test_applied_aborts) {
        ctrlr->enable_aborts = (uint32_t)nvme_test_enable_aborts;
        nvme_test_applied_aborts = nvme_test_enable_aborts;
    }
    if (nvme_test_retry_count >= 0 &&
        nvme_test_retry_count != nvme_test_applied_retries) {
        nvme_retry_count = nvme_test_retry_count;
        nvme_test_applied_retries = nvme_test_retry_count;
    }
    if (nvme_test_timeout_s >= 5 || nvme_test_admin_timeout_s >= 5 ||
        nvme_test_enable_aborts >= 0 || nvme_test_retry_count >= 0) {
        nvme_os_printf("nvme_test: apply ioTO=%d adminTO=%d aborts=%d retries=%d\n",
            ctrlr->timeout_period, ctrlr->admin_timeout_period,
            ctrlr->enable_aborts, nvme_retry_count);
        nvme_test_timeout_s = 0;
        nvme_test_admin_timeout_s = 0;
        nvme_test_enable_aborts = -1;
        nvme_test_retry_count = -1;
        nvme_test_applied_timeout = -1;
        nvme_test_applied_admin_timeout = -1;
        nvme_test_applied_aborts = -2;
        nvme_test_applied_retries = -2;
    }
}

int
nvme_test_hook_drop_cqe(struct nvme_qpair *qpair, struct nvme_tracker *tr)
{
    if (nvme_test_epoch != nvme_test_last_epoch) {
        nvme_test_last_epoch = nvme_test_epoch;
        nvme_test_stalled = NULL;
        nvme_test_mode1_done = false;
        nvme_test_mode2_logged = false;
    }
    if (nvme_test_mode == 0 || qpair == NULL || tr == NULL ||
        tr->req == NULL)
        return (0);
    if (nvme_test_mode == 2) {
        if (!nvme_test_mode2_logged) {
            nvme_test_mode2_logged = true;
            nvme_os_printf("nvme_test: dropping all completions\n");
        }
        nvme_test_dropped++;
        return (1);
    }
    if (nvme_test_mode != 1 || qpair->id == 0)
        return (0);
    if (nvme_test_mode1_done)
        return (0);
    if (tr->req->cmd.opc != (uint8_t)nvme_test_opcode)
        return (0);
    nvme_test_mode1_done = true;
    nvme_test_dropped++;
    if (nvme_test_abort_complete != 0)
        nvme_test_stalled = tr;
    nvme_os_printf("nvme_test: dropped opcode=0x%x cid=%u qid=%u\n",
        tr->req->cmd.opc, tr->cid, qpair->id);
    return (1);
}

int
nvme_test_hook_take_stalled(struct nvme_tracker **stalledp)
{
    struct nvme_tracker *tr = nvme_test_stalled;

    if (nvme_test_abort_complete == 0 || tr == NULL || stalledp == NULL)
        return (0);
    if (tr->req == NULL || tr->qpair == NULL ||
        tr->qpair->act_tr[tr->cid] != tr) {
        nvme_test_stalled = NULL;
        return (0);
    }
    *stalledp = tr;
    nvme_test_stalled = NULL;
    nvme_test_abort_synth++;
    nvme_os_printf("nvme_test: abort completes stalled cid=%u\n", tr->cid);
    return (1);
}
