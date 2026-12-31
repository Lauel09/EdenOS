/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * XNU OSAL glue header for upstream MIT-licensed uACPI.
 */

#ifndef _IOACPIFAMILY_UACPI_OSAL_XNU_H
#define _IOACPIFAMILY_UACPI_OSAL_XNU_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void     uacpi_osal_set_rsdp(uint64_t rsdp_phys);
uint64_t uacpi_osal_get_rsdp(void);
void     uacpi_osal_set_verbose(bool verbose);
void     uacpi_osal_init(void);
int      uacpi_osal_dispatch_interrupt(unsigned irq);

#ifdef __cplusplus
}
#endif

#endif /* _IOACPIFAMILY_UACPI_OSAL_XNU_H */
