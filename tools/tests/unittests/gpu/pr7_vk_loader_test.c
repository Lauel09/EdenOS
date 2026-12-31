/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for driver-neutral libvulkan.1.dylib ICD selection (PR 7 / #450, #451):
 *   - Discovers hardware ICD via mock EdenGPUAccelerator (VulkanICDPath, IsHardware,
 *     EdenGPUPriority) without hardcoded "venus" checks
 *   - Selects higher-priority non-Venus HW ICD (e.g. Intel ANV) over Venus
 *   - Ignores IsHardware=0 accelerators
 *   - Honors eden_gpu=off (both probe hook and EDEN_GPU=off env)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eden_vk_loader.h"

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

typedef struct mock_accel_ctx {
    int gpu_disabled;
    size_t count;
    eden_vk_accel_desc_t list[4];
} mock_accel_ctx_t;

static size_t mock_probe_accels(void *ctx, eden_vk_accel_desc_t *out, size_t max_count) {
    mock_accel_ctx_t *m = (mock_accel_ctx_t *)ctx;
    size_t n = m->count < max_count ? m->count : max_count;
    for (size_t i = 0; i < n; i++)
        out[i] = m->list[i];
    return n;
}

static int mock_gpu_disabled(void *ctx) {
    return ((mock_accel_ctx_t *)ctx)->gpu_disabled;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <mock_anv.dylib> <mock_venus.dylib>\n", argv[0]);
        return 2;
    }
    const char *anv_path = argv[1];
    const char *venus_path = argv[2];

    unsetenv("EDEN_VK_ICD");
    unsetenv("EDEN_VK_ICD_PATH");
    unsetenv("EDEN_GPU");

    /* 1. Non-Venus HW ICD (ANV, prio 100) beats Venus (prio 50) */
    mock_accel_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.count = 3;
    snprintf(ctx.list[0].icd_path, sizeof(ctx.list[0].icd_path), "%s", venus_path);
    snprintf(ctx.list[0].icd_name, sizeof(ctx.list[0].icd_name), "venus");
    ctx.list[0].is_hardware = 1;
    ctx.list[0].priority = 50u;

    snprintf(ctx.list[1].icd_path, sizeof(ctx.list[1].icd_path), "%s", anv_path);
    snprintf(ctx.list[1].icd_name, sizeof(ctx.list[1].icd_name), "anv");
    ctx.list[1].is_hardware = 1;
    ctx.list[1].priority = 100u;

    /* Higher-priority entry with IsHardware=0 must be ignored */
    snprintf(ctx.list[2].icd_path, sizeof(ctx.list[2].icd_path), "%s", venus_path);
    snprintf(ctx.list[2].icd_name, sizeof(ctx.list[2].icd_name), "fake-sw");
    ctx.list[2].is_hardware = 0;
    ctx.list[2].priority = 200u;

    eden_vk_loader_set_probe_hooks(mock_probe_accels, mock_gpu_disabled, &ctx);
    CHECK(eden_vk_loader_reselect() == 0, "reselect succeeds with mock ANV");
    CHECK(eden_vk_loader_is_hardware() == 1, "selected ICD reported as hardware");
    CHECK(strcmp(eden_vk_loader_selected_icd_name(), "anv") == 0,
          "non-Venus HW ICD 'anv' selected by priority");
    CHECK(strcmp(eden_vk_loader_selected_icd_path(), anv_path) == 0,
          "selected ICD path matches mock ANV");

    /* 2. eden_gpu=off via hook disables hardware ICD selection */
    ctx.gpu_disabled = 1;
    eden_vk_loader_set_probe_hooks(mock_probe_accels, mock_gpu_disabled, &ctx);
    (void)eden_vk_loader_reselect();
    CHECK(eden_vk_loader_gpu_disabled() == 1, "gpu_disabled reports 1");
    CHECK(eden_vk_loader_is_hardware() == 0, "eden_gpu=off prevents HW ICD selection");
    CHECK(strcmp(eden_vk_loader_selected_icd_name(), "anv") != 0,
          "ANV not loaded when eden_gpu=off");

    /* 3. EDEN_GPU=off via environment variable disables hardware ICD selection */
    ctx.gpu_disabled = 0;
    setenv("EDEN_GPU", "off", 1);
    eden_vk_loader_set_probe_hooks(mock_probe_accels, NULL, &ctx);
    (void)eden_vk_loader_reselect();
    CHECK(eden_vk_loader_gpu_disabled() == 1, "EDEN_GPU=off detected via env");
    CHECK(eden_vk_loader_is_hardware() == 0, "EDEN_GPU=off blocks HW ICD selection");
    unsetenv("EDEN_GPU");

    /* 4. Single hardware Venus ICD still works when ANV is absent */
    ctx.count = 1;
    eden_vk_loader_set_probe_hooks(mock_probe_accels, mock_gpu_disabled, &ctx);
    CHECK(eden_vk_loader_reselect() == 0, "reselect succeeds with mock Venus");
    CHECK(eden_vk_loader_is_hardware() == 1, "Venus reported as hardware");
    CHECK(strcmp(eden_vk_loader_selected_icd_name(), "venus") == 0, "Venus selected");

    eden_vk_loader_set_probe_hooks(NULL, NULL, NULL);
    printf("pr7_vk_loader_test: %d checks, %d failures\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
