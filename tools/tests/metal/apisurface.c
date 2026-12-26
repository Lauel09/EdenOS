/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Metal protocol selector coverage scanner (APP-SHARED-METAL-3 slice 14).
 * Reads the protocol method lists, reports which EdenMTL* classes implement
 * each selector, and optionally scans Mach-O images for __objc_selrefs. */
#include <objc/message.h>
#include <objc/runtime.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern id MTLCreateSystemDefaultDevice(void);
struct mach_header_64;
extern uint32_t _dyld_image_count(void);
extern const char *_dyld_get_image_name(uint32_t);
extern const struct mach_header_64 *_dyld_get_image_header(uint32_t);
extern uint8_t *getsectiondata(const struct mach_header_64 *, const char *, const char *,
                               unsigned long *);

typedef struct {
    const char *protocol_name;
    const char *class_name;
} ms_binding_t;

static const ms_binding_t g_bindings[] = {
    {"MTLDevice", "EdenMTLDevice"},
    {"MTLDeviceSPI", "EdenMTLDevice"},
    {"MTLCommandQueue", "EdenMTLCommandQueue"},
    {"MTLCommandQueueSPI", "EdenMTLCommandQueue"},
    {"MTLCommandBuffer", "EdenMTLCommandBuffer"},
    {"MTLCommandBufferSPI", "EdenMTLCommandBuffer"},
    {"MTLRenderCommandEncoder", "EdenMTLRenderCommandEncoder"},
    {"MTLRenderCommandEncoderSPI", "EdenMTLRenderCommandEncoder"},
    {"MTLComputeCommandEncoder", "EdenMTLComputeCommandEncoder"},
    {"MTLComputeCommandEncoderSPI", "EdenMTLComputeCommandEncoder"},
    {"MTLBlitCommandEncoder", "EdenMTLBlitCommandEncoder"},
    {"MTLBlitCommandEncoderSPI", "EdenMTLBlitCommandEncoder"},
    {"MTLBuffer", "EdenMTLBuffer"},
    {"MTLBufferSPI", "EdenMTLBuffer"},
    {"MTLTexture", "EdenMTLTexture"},
    {"MTLTextureSPI", "EdenMTLTexture"},
    {"MTLLibrary", "EdenMTLLibrary"},
    {"MTLLibrarySPI", "EdenMTLLibrary"},
    {"MTLFunction", "EdenMTLFunction"},
    {"MTLFunctionSPI", "EdenMTLFunction"},
    {"MTLRenderPipelineState", "EdenMTLRenderPipelineState"},
    {"MTLComputePipelineState", "EdenMTLComputePipelineState"},
    {"MTLSamplerState", "EdenMTLSamplerState"},
    {"MTLDepthStencilState", "EdenMTLDepthStencilState"},
    {"MTLHeap", "EdenMTLHeap"},
    {"MTLFence", "EdenMTLFence"},
    {"MTLEvent", "EdenMTLEvent"},
    {"MTLSharedEvent", "EdenMTLSharedEvent"},
    {"MTLArgumentEncoder", "EdenMTLArgumentEncoder"},
    {"MTLParallelRenderCommandEncoder", "EdenMTLParallelRenderCommandEncoder"},
    {"MTLIndirectCommandBuffer", "EdenMTLIndirectCommandBuffer"},
    {"MTLDynamicLibrary", "EdenMTLDynamicLibrary"},
    {"MTLBinaryArchive", "EdenMTLBinaryArchive"},
    {"MTLVisibleFunctionTable", "EdenMTLVisibleFunctionTable"},
};
#define MS_BINDING_COUNT (sizeof(g_bindings) / sizeof(g_bindings[0]))
#define MS_METHOD_LIMIT 4096

typedef struct {
    const char *name;
    unsigned binding;
    int required;
} ms_method_t;

static ms_method_t g_methods[MS_METHOD_LIMIT];
static unsigned g_method_count;

static void ms_collect_protocol(Protocol *protocol, unsigned binding, int depth, int *saw_proto) {
    const char *pname = protocol_getName(protocol);
    if (pname != NULL)
        *saw_proto = 1;
    if (depth > 4 || (pname != NULL && strcmp(pname, "NSObject") == 0))
        return;
    for (int required = 1; required >= 0; required--) {
        unsigned n = 0;
        struct objc_method_description *descs =
            protocol_copyMethodDescriptionList(protocol, required ? YES : NO, YES, &n);
        for (unsigned k = 0; k < n && g_method_count < MS_METHOD_LIMIT; k++) {
            g_methods[g_method_count].name = sel_getName(descs[k].name);
            g_methods[g_method_count].binding = binding;
            g_methods[g_method_count].required = required;
            g_method_count++;
        }
        free(descs);
    }
    unsigned n = 0;
    Protocol *__unsafe_unretained *parents = protocol_copyProtocolList(protocol, &n);
    for (unsigned k = 0; k < n; k++)
        ms_collect_protocol(parents[k], binding, depth + 1, saw_proto);
    free(parents);
}

static const char *ms_method_state(unsigned binding, SEL sel) {
    Class cls = objc_getClass(g_bindings[binding].class_name);
    if (cls == Nil)
        return "MISSING(no class)";
    for (Class k = cls; k != Nil; k = class_getSuperclass(k)) {
        unsigned n = 0;
        Method *methods = class_copyMethodList(k, &n);
        int found = 0;
        for (unsigned i = 0; i < n; i++) {
            if (sel_isEqual(method_getName(methods[i]), sel)) {
                found = 1;
                break;
            }
        }
        free(methods);
        if (found) {
            const char *cname = class_getName(k);
            if (strncmp(cname, "EdenMTL", 7) == 0 || strcmp(cname, "NSObject") == 0)
                return "ours";
            return "apple";
        }
    }
    return "MISSING";
}

static void ms_run_queries(id device) {
    for (unsigned i = 0; i < g_method_count; i++) {
        if (strncmp(g_bindings[g_methods[i].binding].protocol_name, "MTLDevice", 9) != 0 ||
            strchr(g_methods[i].name, ':') != NULL)
            continue;
        SEL sel = sel_registerName(g_methods[i].name);
        Method method = class_getInstanceMethod(object_getClass(device), sel);
        if (method == NULL)
            continue;
        const char *name = g_methods[i].name;
        if (strncmp(name, "max", 3) != 0 && strncmp(name, "min", 3) != 0 &&
            strncmp(name, "supports", 8) != 0 && strstr(name, "Alignment") == NULL &&
            strstr(name, "Size") == NULL && strstr(name, "Support") == NULL)
            continue;
        char ret[16];
        method_getReturnType(method, ret, sizeof(ret));
        if (ret[0] == '\0' || strchr("cBiIsSlLqQ", ret[0]) == NULL)
            continue;
        int fds[2];
        unsigned long long value = 0;
        if (pipe(fds) != 0)
            continue;
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            value = ((unsigned long long (*)(id, SEL))objc_msgSend)(device, sel);
            ssize_t ignored = write(fds[1], &value, sizeof(value));
            (void)ignored;
            _exit(0);
        }
        close(fds[1]);
        ssize_t got = read(fds[0], &value, sizeof(value));
        close(fds[0]);
        waitpid(pid, NULL, 0);
        if (got != (ssize_t)sizeof(value)) {
            printf("query\t%s\tCRASH\n", name);
            continue;
        }
        if (strchr("cB", ret[0]) != NULL)
            value &= 0xffu;
        else if (strchr("iI", ret[0]) != NULL)
            value &= 0xffffffffu;
        else if (strchr("sS", ret[0]) != NULL)
            value &= 0xffffu;
        printf("query\t%s\t%llu\n", name, value);
    }
}

int main(int argc, char **argv) {
    id device = MTLCreateSystemDefaultDevice();
    fprintf(stderr, "apisurface: device %s\n",
            device != nil ? object_getClassName(device) : "(none)");
    for (unsigned b = 0; b < MS_BINDING_COUNT; b++) {
        Protocol *protocol = objc_getProtocol(g_bindings[b].protocol_name);
        if (protocol != NULL) {
            int saw = 0;
            ms_collect_protocol(protocol, b, 0, &saw);
        } else {
            printf("noproto\t%s\n", g_bindings[b].protocol_name);
        }
    }
    printf("protocol methods\t%u\n", g_method_count);
    if (argc > 1 && strcmp(argv[1], "--queries") == 0) {
        if (device != nil)
            ms_run_queries(device);
        return 0;
    }
    for (unsigned i = 0; i < g_method_count; i++) {
        printf("all\t%s\t%s\t%s\t%d\n", g_bindings[g_methods[i].binding].protocol_name,
               g_methods[i].name,
               ms_method_state(g_methods[i].binding, sel_registerName(g_methods[i].name)),
               g_methods[i].required);
    }
    static const char *segments[] = {"__DATA", "__DATA_CONST", "__DATA_DIRTY", "__AUTH_CONST",
                                     "__AUTH"};
    for (int a = 1; a < argc; a++) {
        const char *path = argv[a];
        if (dlopen(path, RTLD_LAZY) == NULL && strstr(path, "/MacOS/") == NULL) {
            printf("nodlopen\t%s\t%s\n", path, dlerror());
            continue;
        }
        const struct mach_header_64 *header = NULL;
        uint32_t image_count = _dyld_image_count();
        for (uint32_t i = 0; i < image_count; i++) {
            const char *iname = _dyld_get_image_name(i);
            if (iname != NULL && strcmp(iname, path) == 0) {
                header = (const struct mach_header_64 *)_dyld_get_image_header(i);
                break;
            }
        }
        if (header == NULL) {
            printf("noimage\t%s\n", path);
            continue;
        }
        const char *slash = strrchr(path, '/');
        const char *base = slash != NULL ? slash + 1 : path;
        unsigned long total = 0;
        for (unsigned s = 0; s < sizeof(segments) / sizeof(segments[0]); s++) {
            unsigned long size = 0;
            SEL *refs =
                (SEL *)getsectiondata(header, segments[s], "__objc_selrefs", &size);
            if (refs == NULL)
                continue;
            unsigned long count = size / sizeof(SEL);
            total += count;
            for (unsigned long r = 0; r < count; r++) {
                const char *name = sel_getName(refs[r]);
                if (name == NULL)
                    continue;
                for (unsigned i = 0; i < g_method_count; i++) {
                    if (strcmp(g_methods[i].name, name) == 0) {
                        printf("ref\t%s\t%s\t%s\t%s\n", base,
                               g_bindings[g_methods[i].binding].protocol_name, name,
                               ms_method_state(g_methods[i].binding, refs[r]));
                    }
                }
            }
        }
        printf("image\t%s\t%lu selrefs\n", base, total);
        fflush(stdout);
    }
    return 0;
}
