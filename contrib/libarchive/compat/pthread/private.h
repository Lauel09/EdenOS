/*-
 * ravynOS B3: <pthread/private.h> compatibility shim.
 *
 * Apple's libarchive uses pthread_fchdir_np() for per-thread cwd restoration
 * during extraction.  ravynOS's libsystem_pthread exports the symbol but the
 * SDK does not ship this private header, so declare it here.  Apple's source
 * compiles unchanged; its existing runtime fallback handles ENOTSUP.
 */
#ifndef B3_COMPAT_PTHREAD_PRIVATE_H
#define B3_COMPAT_PTHREAD_PRIVATE_H

__BEGIN_DECLS
int pthread_fchdir_np(int fd);
__END_DECLS

#endif /* B3_COMPAT_PTHREAD_PRIVATE_H */
