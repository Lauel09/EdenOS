/* SPDX-License-Identifier: MPL-2.0 */
/*
 * sandbox-exec — macOS CLI compatibility shim under EdenOS FREEDOM policy.
 *
 * Parses the standard macOS sandbox-exec(1) flags (-f, -n, -p, -D) and
 * executes the target command directly without imposing Seatbelt lockdown.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <unistd.h>

static void usage(void) {
    fprintf(stderr,
        "Usage: sandbox-exec [options] command [args]\n"
        "Options:\n"
        "  -f profile-file     Read profile from file.\n"
        "  -n profile-name     Use pre-defined profile.\n"
        "  -p profile-string   Specify profile on the command line.\n"
        "  -D key=value        Define a profile parameter.\n"
        "Exactly one of -f, -n, -p must be specified.\n");
    exit(EX_USAGE);
}

int main(int argc, char *argv[]) {
    const char *profile_file = NULL;
    const char *profile_name = NULL;
    const char *profile_str = NULL;
    int spec_count = 0;
    int ch;

    while ((ch = getopt(argc, argv, "f:n:p:D:")) != -1) {
        switch (ch) {
        case 'f':
            profile_file = optarg;
            spec_count++;
            break;
        case 'n':
            profile_name = optarg;
            spec_count++;
            break;
        case 'p':
            profile_str = optarg;
            spec_count++;
            break;
        case 'D':
            if (strchr(optarg, '=') == NULL) {
                fprintf(stderr, "sandbox-exec: invalid parameter: %s\n", optarg);
                usage();
            }
            break;
        default:
            usage();
        }
    }

    (void)profile_name;
    (void)profile_str;

    if (spec_count != 1 || optind >= argc) {
        usage();
    }

    if (profile_file != NULL && access(profile_file, R_OK) != 0) {
        fprintf(stderr, "sandbox-exec: %s: %s\n", profile_file, strerror(errno));
        return EX_NOINPUT;
    }

    execvp(argv[optind], &argv[optind]);
    fprintf(stderr, "sandbox-exec: %s: %s\n", argv[optind], strerror(errno));
    return (errno == ENOENT) ? 127 : EX_OSERR;
}
