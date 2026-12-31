/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * What dwiic.c needs from its host.  EdenDesignWareI2C.cpp implements it in
 * the kext; the host unit test implements it over a simulated register block.
 */
#ifndef EDEN_DWIIC_OS_H
#define EDEN_DWIIC_OS_H

#include <stddef.h>
#include <stdint.h>

/* transfer operations: bit 0 asks for STOP, bit 1 is a write, bit 2 a block read */
#define I2C_OP_READ_WITH_STOP	1
#define I2C_OP_WRITE_WITH_STOP	3
#define I2C_OP_READ_P(x)	(!((x) & 2))
#define I2C_OP_WRITE_P(x)	((x) & 2)
#define I2C_OP_STOP_P(x)	((x) & 1)
#define I2C_OP_BLKMODE_P(x)	((x) & 4)

/* transfer flags */
#define I2C_F_POLL		0x01

#ifdef __cplusplus
extern "C" {
#endif

struct dwiic_softc;

uint32_t eden_dwiic_reg_read(struct dwiic_softc *, int);
void	 eden_dwiic_reg_write(struct dwiic_softc *, int, uint32_t);
void	 eden_dwiic_delay_us(unsigned int);
/* The lock keeps the interrupt action out between unmasking and sleeping. */
void	 eden_dwiic_intr_lock(struct dwiic_softc *);
void	 eden_dwiic_intr_unlock(struct dwiic_softc *);
/* Sleeps with the interrupt lock held; returns nonzero on timeout. */
int	 eden_dwiic_sleep(struct dwiic_softc *, const volatile void *, unsigned int ms);
void	 eden_dwiic_wakeup(struct dwiic_softc *, const volatile void *);
void	 eden_dwiic_log(const char *, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif

#endif /* EDEN_DWIIC_OS_H */
