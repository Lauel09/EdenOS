/* SPDX-License-Identifier: MPL-2.0
 *
 * pmenergy.h -- Clean-room Power Management energy impact API for EdenOS.
 */

#ifndef EDEN_PMENERGY_H
#define EDEN_PMENERGY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Structure sizes by ABI version (verified against macOS libpmenergy/libpmsample):
 *   version 1 (default): 408 bytes
 *   version 2:           440 bytes
 *   version 3 / 0:       456 bytes
 */
#define PM_TASK_ENERGY_DATA_V1_SIZE 408U
#define PM_TASK_ENERGY_DATA_V2_SIZE 440U
#define PM_TASK_ENERGY_DATA_V3_SIZE 456U

#define PM_TASK_ENERGY_VERSION_DEFAULT 1
#define PM_TASK_ENERGY_VERSION_1       1
#define PM_TASK_ENERGY_VERSION_2       2
#define PM_TASK_ENERGY_VERSION_3       3

/* Verified byte offsets within pm_task_energy_data_t */
#define PM_OFF_PID                      0x000U
#define PM_OFF_NAME                     0x004U
#define PM_NAME_LEN                     128U
#define PM_OFF_TOTAL_USER               0x084U
#define PM_OFF_TOTAL_SYSTEM             0x08cU
#define PM_OFF_TASK_INTERRUPT_WAKEUPS   0x094U
#define PM_OFF_TASK_PLATFORM_IDLE_WKUPS 0x09cU
#define PM_OFF_TIMER_WAKEUPS_BIN_1      0x0a4U
#define PM_OFF_TIMER_WAKEUPS_BIN_2      0x0acU
#define PM_OFF_NETWORK_RECV_PACKETS     0x0c0U
#define PM_OFF_NETWORK_SENT_PACKETS     0x0c8U
#define PM_OFF_DISKIO_BYTESREAD         0x138U
#define PM_OFF_DISKIO_BYTESWRITTEN      0x140U
#define PM_OFF_GPU_TIME                 0x148U
#define PM_OFF_TASK_ENERGY              0x170U
#define PM_OFF_TIMESTAMP                0x178U
#define PM_OFF_FLAGS                    0x180U
#define PM_OFF_SAMPLE_TIME              0x188U

typedef struct pm_task_energy_data {
    uint8_t raw[PM_TASK_ENERGY_DATA_V1_SIZE];
} pm_task_energy_data_t;

double pm_mach_time_to_ns(uint64_t mach_time);
double pm_energy_impact(const pm_task_energy_data_t *pm_energy);
double pm_energy_impact_internal(const pm_task_energy_data_t *pm_energy, int version);

void pm_task_add(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                 pm_task_energy_data_t *result);
void pm_task_add_version(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                         pm_task_energy_data_t *result, int version);
void pm_task_subtract(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                      pm_task_energy_data_t *result);
void pm_task_subtract_version(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                              pm_task_energy_data_t *result, bool *underflow, int version);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_PMENERGY_H */
