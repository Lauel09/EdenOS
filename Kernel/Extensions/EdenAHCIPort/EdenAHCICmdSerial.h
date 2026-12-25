/*
 * EdenOS — derived from ravynOS (2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenAHCICmdSerial.h: arch-neutral per-port slot-0 command serialization for
 * EdenAHCIPort (P1-LIVE-41).
 *
 * Shared directly between Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.cpp
 * and host ASan/UBSan concurrency tests.
 *
 * Lock order:
 *   fCommandLock protects PortState::serial.{cmd_busy, stopping}.
 *   When a caller holds cmd_busy == true on a port, it exclusively owns that
 *   port's slot 0, command header/table, DMA bounce buffer, and PORT_CI/IS
 *   registers across the entire setup -> DMA -> IOLockSleepDeadline -> copy-out
 *   window, even though IOLockSleepDeadline releases fCommandLock while asleep.
 */

#ifndef _EDEN_AHCI_CMD_SERIAL_H
#define _EDEN_AHCI_CMD_SERIAL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct EdenAHCIPortSerialState {
    bool     cmd_busy;
    bool     stopping;
    uint32_t wait_channel;     /* DMA completion sleep/wakeup event address */
    uint32_t cmd_busy_channel; /* Per-port slot-0 ownership queue address */
} EdenAHCIPortSerialState;

typedef struct EdenAHCISerialOps {
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    /*
     * Releases the lock held by caller, sleeps until wakeup on `channel` or
     * `timeout_ms` elapses, then reacquires the lock before returning.
     * Matches IOLockSleepDeadline(fCommandLock, channel, deadline, THREAD_UNINT).
     */
    void (*sleep_ms)(void *ctx, void *channel, uint32_t timeout_ms);
    /*
     * Releases the lock held by caller, sleeps until wakeup on `channel`,
     * then reacquires the lock before returning.
     * Matches IOLockSleep(fCommandLock, channel, THREAD_UNINT).
     */
    void (*sleep_wait)(void *ctx, void *channel);
    /*
     * Wakes waiter(s) sleeping on `channel`.
     * Matches IOLockWakeup(fCommandLock, channel, one_thread).
     */
    void (*wakeup)(void *ctx, void *channel, bool one_thread);
} EdenAHCISerialOps;

static inline void
eden_ahci_serial_init(EdenAHCIPortSerialState *st)
{
    st->cmd_busy = false;
    st->stopping = false;
    st->wait_channel = 0;
    st->cmd_busy_channel = 0;
}

/*
 * Acquires exclusive slot-0 ownership for `st` and returns with the lock held.
 * If another command owns slot 0 (even while sleeping mid-DMA), waits until
 * that owner releases slot 0 or the port begins stopping.
 * Returns false (with lock released) if the port is stopping.
 */
static inline bool
eden_ahci_serial_acquire(EdenAHCIPortSerialState *st,
                         const EdenAHCISerialOps *ops,
                         void                    *ctx)
{
    ops->lock(ctx);
    while (st->cmd_busy && !st->stopping) {
        ops->sleep_wait(ctx, &st->cmd_busy_channel);
    }
    if (st->stopping) {
        ops->unlock(ctx);
        return false;
    }
    st->cmd_busy = true;
    return true;
}

/*
 * Sleeps mid-DMA for up to `timeout_ms` while preserving `st->cmd_busy == true`
 * so no concurrent caller on the same port can touch slot 0 or dmaBuf.
 * Must be called with the lock held and `st->cmd_busy == true`.
 */
static inline void
eden_ahci_serial_wait_dma(EdenAHCIPortSerialState *st,
                          const EdenAHCISerialOps *ops,
                          void                    *ctx,
                          uint32_t                 timeout_ms)
{
    ops->sleep_ms(ctx, &st->wait_channel, timeout_ms);
}

/*
 * Releases exclusive slot-0 ownership, wakes any queued callers or stop()
 * drainer on this port, and unlocks.
 * Must be called with the lock held and `st->cmd_busy == true`.
 */
static inline void
eden_ahci_serial_release(EdenAHCIPortSerialState *st,
                         const EdenAHCISerialOps *ops,
                         void                    *ctx)
{
    st->cmd_busy = false;
    ops->wakeup(ctx, &st->cmd_busy_channel, false);
    ops->unlock(ctx);
}

/*
 * Wakes the in-flight DMA waiter on this port from ISR/workloop context.
 */
static inline void
eden_ahci_serial_notify_irq(EdenAHCIPortSerialState *st,
                            const EdenAHCISerialOps *ops,
                            void                    *ctx)
{
    ops->wakeup(ctx, &st->wait_channel, false);
}

/*
 * Marks the port as stopping, wakes queued callers and any in-flight DMA
 * waiter, and waits until the active slot-0 owner (if any) releases the port.
 */
static inline void
eden_ahci_serial_begin_stop(EdenAHCIPortSerialState *st,
                            const EdenAHCISerialOps *ops,
                            void                    *ctx)
{
    ops->lock(ctx);
    st->stopping = true;
    ops->wakeup(ctx, &st->cmd_busy_channel, false);
    ops->wakeup(ctx, &st->wait_channel, false);
    while (st->cmd_busy) {
        ops->sleep_wait(ctx, &st->cmd_busy_channel);
    }
    ops->unlock(ctx);
}

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_AHCI_CMD_SERIAL_H */
