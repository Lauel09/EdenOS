/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * guigate_panic.c -- Panic the kernel on purpose for HB-GUI-interact-gate.sh.
 *
 * With EDEN_BREAK_PANIC=1 the gate starts this after the desktop is up, so the
 * serial check sees a real panic and the gate fails. Not used in normal runs.
 *
 * Usage: guigate-panic [seconds]
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/reboot.h>
#include <unistd.h>

int main(int argc, char **argv) {
    unsigned int seconds = argc > 1 ? (unsigned int)strtoul(argv[1], NULL, 10) : 1;

    fprintf(stderr, "GUIGATE-PANIC in %u s\n", seconds);
    fflush(stderr);
    sleep(seconds);
    if (reboot_np(RB_PANIC, "guigate-panic: deliberate panic (EDEN_BREAK_PANIC=1)") != 0) {
        fprintf(stderr, "GUIGATE-PANIC reboot_np failed\n");
        return 1;
    }
    return 0;
}
