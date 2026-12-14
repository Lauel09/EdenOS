/* SPDX-License-Identifier: MPL-2.0 */
/* F25 per-symbol umbrella re-export probe.
 *   dlopen the umbrella normally and resolve every symbol of the closure list
 *   through its re-export chain; then dlopen it RTLD_FIRST and resolve the
 *   umbrella's own export-trie symbols.  Prints one MISSING line per failure
 *   plus a summary; exits nonzero if any symbol is missing. */

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static unsigned long resolve(void *handle, const char *list_path) {
    FILE *list = fopen(list_path, "r");
    if (!list) {
        printf("list=FAIL %s\n", list_path);
        return 1;
    }
    char line[1024];
    unsigned long symbols = 0, missing = 0;
    while (fgets(line, sizeof line, list)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0])
            continue;
        symbols++;
        const char *sym = line[0] == '_' ? line + 1 : line;
        if (!dlsym(handle, sym)) {
            printf("MISSING %s\n", line);
            missing++;
        }
    }
    fclose(list);
    printf("symbols=%lu missing=%lu\n", symbols, missing);
    return missing;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s <umbrella-install-name> <closure-list> <own-list>\n", argv[0]);
        return 2;
    }
    const char *umbrella = argv[1];
    const char *name = base_name(umbrella);
    printf("umbrella=%s\n", name);

    unsigned long missing = 0;
    void *handle = dlopen(umbrella, RTLD_LAZY);
    if (!handle) {
        printf("dlopen=FAIL %s\n", dlerror());
        printf("RESULT: FAIL\n");
        return 1;
    }
    printf("dlopen=ok\n");

    char number_name[128], string_name[128];
    snprintf(number_name, sizeof number_name, "_%sVersionNumber", name);
    snprintf(string_name, sizeof string_name, "_%sVersionString", name);
    double *number = dlsym(handle, number_name + 1);
    char *string = dlsym(handle, string_name + 1);
    if (number)
        printf("%s=%.1f\n", number_name + 1, *number);
    if (string)
        printf("%s=%s\n", string_name + 1, string);

    printf("closure:\n");
    missing += resolve(handle, argv[2]);

    void *first = dlopen(umbrella, RTLD_FIRST);
    if (!first) {
        printf("dlopen-first=FAIL %s\n", dlerror());
        missing++;
    } else {
        printf("own:\n");
        missing += resolve(first, argv[3]);
    }

    printf("RESULT: %s\n", missing ? "FAIL" : "PASS");
    return missing ? 1 : 0;
}
