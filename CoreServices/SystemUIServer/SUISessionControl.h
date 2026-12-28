/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUISessionControl.h -- Client for loginwindow's session control socket
 * (/var/run/eden-loginwindow.sock), used by the Eden menu for Log Out,
 * Restart and Shut Down.
 */
#ifndef SUI_SESSION_CONTROL_H
#define SUI_SESSION_CONTROL_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_LOGINWINDOW_SOCKET_PATH "/var/run/eden-loginwindow.sock"

/*
 * Send one command line ("LOGOUT", "RESTART", "SHUTDOWN", "LOCK", ...) to the
 * loginwindow control socket and wait briefly for its reply.  Returns 0 when
 * the daemon answers with an OK reply, -1 on connect/write/read/timeout/error.
 * If out_reply is non-empty it receives the daemon's full reply line.
 */
int SUISessionSendCommand(const char *socket_path, const char *command, char *out_reply,
                          size_t out_reply_size);

#ifdef __cplusplus
}
#endif

#endif /* SUI_SESSION_CONTROL_H */
