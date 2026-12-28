/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUISessionControl.c -- Client for loginwindow's session control socket.
 */
#include "SUISessionControl.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

int SUISessionSendCommand(const char *socket_path, const char *command, char *out_reply,
                          size_t out_reply_size) {
    if (out_reply && out_reply_size > 0)
        out_reply[0] = '\0';
    if (!socket_path || !socket_path[0] || !command || !command[0])
        return -1;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;

    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }

    char line[160];
    int n = snprintf(line, sizeof(line), "%s\n", command);
    if (n <= 0 || (size_t)n >= sizeof(line)) {
        close(fd);
        return -1;
    }
    ssize_t written = write(fd, line, (size_t)n);
    if (written != n) {
        close(fd);
        return -1;
    }

    char reply[256];
    ssize_t got = 0;
    while ((size_t)got + 1 < sizeof(reply)) {
        ssize_t r = read(fd, reply + got, sizeof(reply) - 1 - (size_t)got);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            break;
        got += r;
        if (memchr(reply, '\n', (size_t)got) != NULL)
            break;
    }
    close(fd);
    reply[got] = '\0';
    if (out_reply && out_reply_size > 0) {
        strncpy(out_reply, reply, out_reply_size - 1);
        out_reply[out_reply_size - 1] = '\0';
    }

    if (got < 2)
        return -1;
    if (reply[0] != 'O' || reply[1] != 'K')
        return -1;
    if (got > 2 && reply[2] != ' ' && reply[2] != '\r' && reply[2] != '\n' && reply[2] != '\0')
        return -1;
    return 0;
}
