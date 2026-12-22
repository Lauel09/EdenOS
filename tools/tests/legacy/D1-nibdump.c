/* Host probe for D1 step 1: dump the decoded NIBArchive tree.
 * Runs on the Apple host with the system clang; the guest probe runs the same
 * D1NibArchiveCore dump through the in-guest NSNibArchiveDecoder.  Output is
 * compared per check (tools/tests/D1-gate1.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "D1NibArchiveCore.h"

static const char *base(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

int main(int argc, char **argv) {
    int i;
    int digest = (argc > 1 && strcmp(argv[1], "--digest") == 0);
    if (digest) i = 2;
    if (argc <= i) { fprintf(stderr, "usage: D1-nibdump [--digest] FILE...\n"); return 2; }
    printf("D1NIB-BEGIN\n");
    for (; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        unsigned char *buf;
        long n;
        if (!f) { printf("=== %s ===\nOPEN-FAIL\n", base(argv[i])); continue; }
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        buf = (unsigned char *)malloc((size_t)n ? (size_t)n : 1);
        if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
            printf("=== %s ===\nREAD-FAIL\n", base(argv[i]));
        } else if (digest) {
            uint64_t h; uint32_t lines;
            d1_archive_digest(buf, (uint32_t)n, &h, &lines);
            printf("D1NIB %s %016llx %u\n", base(argv[i]),
                   (unsigned long long)h, lines);
        } else {
            printf("=== %s ===\n", base(argv[i]));
            d1_archive_dump(stdout, buf, (uint32_t)n);
        }
        free(buf);
        fclose(f);
    }
    printf("D1NIB-END\n");
    return 0;
}
