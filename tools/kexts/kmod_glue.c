/* ravynOS kext kmod/C++ runtime glue (not Apple source).
 *
 * Apple's kext link line is `.o -lkmodc++ kmod_info.o -lkmod`; our SDK has no
 * libkmodc++ and its libkmod.a c_start.o defines __cxa_atexit as a void no-op
 * that leaves %eax undefined.  A clang-built C++ kext tests that return value
 * and executes `ud2` when it is non-zero (panic trap 6 in __GLOBAL__D_a during
 * OSRuntimeInitializeCPP).  Supply the standard ABI here instead, with no
 * -lkmod archive member pulled in, so there is no duplicate definition.
 *
 * _start/_stop semantics follow Apple's published libkern/kmod/c_start.c and
 * c_stop.c (APSL): call the kext's _realmain/_antimain when present.
 * Kexts staged by our booter are never unloaded, so __cxa_atexit destructor
 * registration is a no-op that must report success (0).
 */
#include <mach/kmod.h>

extern kmod_start_func_t *_realmain;
extern kmod_stop_func_t *_antimain;

kern_return_t _start(kmod_info_t *ki, void *data)
{
    if (_realmain) return _realmain(ki, data);
    (void)ki; (void)data;
    return KERN_SUCCESS;
}

kern_return_t _stop(kmod_info_t *ki, void *data)
{
    if (_antimain) return _antimain(ki, data);
    (void)ki; (void)data;
    return KERN_SUCCESS;
}

int __cxa_atexit(void (*func)(void *), void *arg, void *dso)
{
    (void)func; (void)arg; (void)dso;
    return 0;
}
/* ___cxa_pure_virtual is deliberately left undefined: the kernel exports it,
 * and kxld rejects a kext that defines a symbol the kernel already has. */
