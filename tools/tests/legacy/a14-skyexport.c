/*
 * a14-skyexport: list the exported symbol names of the host's SkyLight
 * framework image as dyld sees it (clean-room: names only, no disassembly).
 *
 * Usage: a14-skyexport [prefix ...]      default prefixes: SLS CGS WS CA
 * Exit: 0 on success.  Build: clang -o a14-skyexport a14-skyexport.c
 */
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const uint8_t *g_base;

static uint64_t uleb(const uint8_t **pp)
{
    const uint8_t *p = *pp;
    uint64_t v = 0;
    unsigned shift = 0;
    do {
        uint8_t b = *p++;
        v |= (uint64_t)(b & 0x7f) << shift;
        shift += 7;
    } while (shift < 64 && (p[-1] & 0x80));
    *pp = p;
    return v;
}

static void walk(const uint8_t *node, char *prefix, size_t plen,
                 const char **prefixes, int nprefix, unsigned depth)
{
    const uint8_t *p = node;
    uint64_t terminal = uleb(&p);
    const uint8_t *term_end = p + terminal;
    if (terminal) {
        const uint8_t *t = p;
        uint64_t flags = uleb(&t);
        if (flags != 0) {
            /* address / reexport / stub info follows; names are what we need */
            for (int i = 0; i < nprefix; i++) {
                if (strncmp(prefix, prefixes[i], strlen(prefixes[i])) == 0)
                    puts(prefix);
            }
        }
        p = term_end;
    }
    if (depth > 128)
        return;
    uint8_t nchildren = *p++;
    for (unsigned i = 0; i < nchildren; i++) {
        const char *edge = (const char *)p;
        size_t elen = strlen(edge);
        p += elen + 1;
        uint64_t off = uleb(&p);
        if (plen + elen >= 4096)
            continue;
        memcpy(prefix + plen, edge, elen + 1);
        walk(g_base + off, prefix, plen + elen, prefixes, nprefix, depth + 1);
        prefix[plen] = '\0';
    }
}

int main(int argc, char **argv)
{
    const char *prefixes[16] = {"SLS", "CGS", "WS", "CA"};
    int nprefix = 4;
    if (argc > 1) {
        nprefix = 0;
        for (int i = 1; i < argc && nprefix < 16; i++)
            prefixes[nprefix++] = argv[i];
    }

    if (!dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
                RTLD_LAZY)) {
        fprintf(stderr, "a14-skyexport: dlopen: %s\n", dlerror());
        return 1;
    }

    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char *name = _dyld_get_image_name(i);
        if (!name || !strstr(name, "SkyLight.framework"))
            continue;
        const struct mach_header_64 *mh =
            (const struct mach_header_64 *)_dyld_get_image_header(i);
        const uint8_t *base = (const uint8_t *)mh;
        intptr_t slide = _dyld_get_image_vmaddr_slide(i);
        uint32_t off = 0, size = 0;
        const struct load_command *lc =
            (const struct load_command *)(mh + 1);
        for (uint32_t c = 0; c < mh->ncmds; c++) {
            if (lc->cmd == LC_DYLD_INFO_ONLY || lc->cmd == LC_DYLD_INFO) {
                const struct dyld_info_command *d =
                    (const struct dyld_info_command *)lc;
                off = d->export_off;
                size = d->export_size;
            } else if (lc->cmd == LC_DYLD_EXPORTS_TRIE) {
                const struct linkedit_data_command *d =
                    (const struct linkedit_data_command *)lc;
                off = d->dataoff;
                size = d->datasize;
            }
            lc = (const struct load_command *)((const uint8_t *)lc +
                                               lc->cmdsize);
        }
        if (!size) {
            fprintf(stderr, "a14-skyexport: no export trie in %s\n", name);
            return 1;
        }
        /* Shared-cache images: linkedit offsets are relative to the image
         * base; slide keeps the bytes readable from this process. */
        g_base = base;
        (void)slide;
        char prefix[4096] = {0};
        fprintf(stderr, "a14-skyexport: %s export trie %u bytes\n", name, size);
        walk(base + off, prefix, 0, prefixes, nprefix, 0);
        return 0;
    }
    fprintf(stderr, "a14-skyexport: SkyLight image not found\n");
    return 1;
}
