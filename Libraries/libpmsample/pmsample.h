/* SPDX-License-Identifier: MPL-2.0
 *
 * pmsample.h -- Clean-room Power Management task sampling API for EdenOS.
 */

#ifndef EDEN_PMSAMPLE_H
#define EDEN_PMSAMPLE_H

#include <mach/mach_types.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include <pmenergy.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PM_SAMPLE_NAME     0x01U
#define PM_SAMPLE_INTERVAL 0x02U
#define PM_SAMPLE_CPU      0x04U
#define PM_SAMPLE_NETWORK  0x08U
#define PM_SAMPLE_DISK     0x10U
#define PM_SAMPLE_GPU      0x20U
#define PM_SAMPLE_ENERGY   0x40U
#define PM_SAMPLE_ALL      0xffU

typedef struct pm_samples_state *pm_samples_t;

int pm_sample_task(mach_port_t task, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                   uint8_t flags);
int pm_sample_task_version(mach_port_t task, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                           uint8_t flags, int version);

int pm_sample_pid(pid_t pid, pm_task_energy_data_t *pm_energy, uint64_t mach_time, uint8_t flags);
int pm_sample_pid_version(pid_t pid, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                          uint8_t flags, int version);

int pm_sample_task_and_pid(mach_port_t task, pid_t pid, pm_task_energy_data_t *pm_energy,
                           uint64_t mach_time, uint8_t flags);
int pm_sample_task_and_pid_version(mach_port_t task, pid_t pid, pm_task_energy_data_t *pm_energy,
                                   uint64_t mach_time, uint8_t flags, int version);

pm_samples_t pm_samples_init(void);
pm_samples_t pm_samples_init_version(int version);

void pm_samples_destroy(pm_samples_t samples);
void pm_samples_destroy_version(pm_samples_t samples, int version);

int pm_samples_sample(pm_samples_t samples, uint64_t mach_time, uint8_t flags);
int pm_samples_sample_version(pm_samples_t samples, uint64_t mach_time, uint8_t flags, int version);

int pm_samples_num_tasks(pm_samples_t samples);
int pm_samples_num_tasks_version(pm_samples_t samples, int version);

pm_task_energy_data_t *pm_samples_get(pm_samples_t samples, pid_t pid);
pm_task_energy_data_t *pm_samples_get_version(pm_samples_t samples, pid_t pid, int version);

pm_samples_t pm_samples_copy(pm_samples_t samples);
pm_samples_t pm_samples_copy_version(pm_samples_t samples, int version);

pm_samples_t pm_samples_delta(pm_samples_t current, pm_samples_t previous, pm_samples_t result);
pm_samples_t pm_samples_delta_version(pm_samples_t current, pm_samples_t previous,
                                      pm_samples_t result, int version);

int pm_samples_to_array(pm_samples_t samples, pm_task_energy_data_t *array, size_t count);
int pm_samples_to_array_version(pm_samples_t samples, pm_task_energy_data_t *array, size_t count,
                                int version);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_PMSAMPLE_H */
