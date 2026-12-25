/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * CoreWLANIPC.h -- Bounded-timeout socket IPC helpers and explicit secret
 *                  memory wiping shared by CoreWLAN.framework and host tests.
 */

#ifndef _COREWLAN_IPC_H
#define _COREWLAN_IPC_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Bounded IPC timeouts for /var/run/airportd.sock so a stalled or restarting
 * airportd daemon can never block SystemUIServer or client apps indefinitely.
 */
#define CW_IPC_SEND_TIMEOUT_MS      2000u
#define CW_IPC_RECV_TIMEOUT_MS      3000u
#define CW_IPC_LONG_RECV_TIMEOUT_MS 15000u

/* Numeric opcodes matching airportd_proto.h (verified via _Static_assert). */
#define CW_IPC_OP_SCAN_NUM          4u
#define CW_IPC_OP_ASSOCIATE_NUM     5u

/*
 * Wipe sensitive buffers (such as Wi-Fi passphrases) using volatile stores
 * plus a compiler barrier so dead-store elimination cannot remove the wipe.
 */
static inline void cw_secure_zero(void *buf, size_t len)
{
    if (!buf || len == 0)
        return;
    volatile unsigned char *p = (volatile unsigned char *)buf;
    while (len--) {
        *p++ = 0;
    }
    __asm__ __volatile__("" : : "r"(buf) : "memory");
}

static inline void cw_timeout_ms_for_op(uint32_t op, uint32_t *send_ms_out,
                                        uint32_t *recv_ms_out)
{
    if (send_ms_out)
        *send_ms_out = CW_IPC_SEND_TIMEOUT_MS;
    if (recv_ms_out) {
        if (op == CW_IPC_OP_SCAN_NUM || op == CW_IPC_OP_ASSOCIATE_NUM)
            *recv_ms_out = CW_IPC_LONG_RECV_TIMEOUT_MS;
        else
            *recv_ms_out = CW_IPC_RECV_TIMEOUT_MS;
    }
}

static inline int cw_socket_set_timeouts(int fd, uint32_t send_ms,
                                         uint32_t recv_ms)
{
    if (fd < 0 || send_ms == 0 || recv_ms == 0)
        return -1;

    struct timeval stv;
    stv.tv_sec = (time_t)(send_ms / 1000u);
    stv.tv_usec = (suseconds_t)((send_ms % 1000u) * 1000u);
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof(stv)) != 0)
        return -1;

    struct timeval rtv;
    rtv.tv_sec = (time_t)(recv_ms / 1000u);
    rtv.tv_usec = (suseconds_t)((recv_ms % 1000u) * 1000u);
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &rtv, sizeof(rtv)) != 0)
        return -1;

#ifdef SO_NOSIGPIPE
    int nosig = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &nosig, sizeof(nosig));
#endif

    return 0;
}

static inline int cw_io_err_to_status(int err)
{
    if (err == EAGAIN || err == EWOULDBLOCK || err == ETIMEDOUT)
        return ETIMEDOUT;
    if (err == EPIPE || err == ECONNRESET)
        return ECONNRESET;
    return EIO;
}

static inline int cw_read_exact_fd(int fd, void *buf, size_t len, int *err_out)
{
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, p + got, len - got);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (err_out)
                *err_out = cw_io_err_to_status(errno);
            return -1;
        }
        if (n == 0) {
            if (err_out)
                *err_out = ECONNRESET;
            return -1;
        }
        got += (size_t)n;
    }
    return 0;
}

static inline int cw_write_exact_fd(int fd, const void *buf, size_t len,
                                    int *err_out)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = write(fd, p + sent, len - sent);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (err_out)
                *err_out = cw_io_err_to_status(errno);
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* _COREWLAN_IPC_H */
