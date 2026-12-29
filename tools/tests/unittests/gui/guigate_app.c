/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * guigate_app.c -- A minimal stay-alive test app for HB-GUI-interact-gate.sh.
 *
 * Prints a marker once it is running, then sleeps forever. The gate starts it,
 * waits for the marker, and checks 20 s later that it is still alive, proving
 * a launched program does not crash. No window, no pointer, no screen access.
 */
#include <stdio.h>
#include <unistd.h>

int main(void) {
    fprintf(stderr, "GUIGATE-APP-READY\n");
    fflush(stderr);
    for (;;) {
        sleep(1);
    }
    return 0;
}
