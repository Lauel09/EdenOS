/* SPDX-License-Identifier: MPL-2.0 */
/*
 * mkbom -- create a BOM (Bill of Materials) file from a directory or filelist.
 * Links /usr/lib/libbom.dylib (in-tree xcbuild/libbom + bom_paths).
 */

#include <bom/bom.h>
#include <bom/bom_paths.h>

#include <err.h>
#include <getopt.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void) {
    fprintf(stderr,
        "usage: mkbom [-s] [-u uid] [-g gid] directory bomfile\n"
        "       mkbom [-s] [-u uid] [-g gid] -i filelist bomfile\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    struct bom_create_opts opts;
    memset(&opts, 0, sizeof(opts));
    const char *filelist = NULL;

    int ch;
    while ((ch = getopt(argc, argv, "g:hi:su:")) != -1) {
        switch (ch) {
        case 'u':
            opts.override_uid = true;
            opts.uid = (uint32_t)strtoul(optarg, NULL, 10);
            break;
        case 'g':
            opts.override_gid = true;
            opts.gid = (uint32_t)strtoul(optarg, NULL, 10);
            break;
        case 's':
            opts.simplified = true;
            break;
        case 'i':
            filelist = optarg;
            break;
        case 'h':
        default:
            usage();
        }
    }

    argc -= optind;
    argv += optind;

    if (filelist) {
        if (argc != 1)
            usage();
        if (bom_create_from_filelist(filelist, argv[0], &opts) != 0)
            err(1, "failed to create BOM %s from filelist %s", argv[0], filelist);
    } else {
        if (argc != 2)
            usage();
        if (bom_create_from_dir(argv[0], argv[1], &opts) != 0)
            err(1, "failed to create BOM %s from %s", argv[1], argv[0]);
    }
    return 0;
}
