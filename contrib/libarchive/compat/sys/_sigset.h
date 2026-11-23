/*-
 * ravynOS B3: <sys/_sigset.h> compatibility shim.
 *
 * Apple's spawn.h (used by libarchive's filter_fork_posix.c) expects the
 * private __mode_t/__pid_t/__sigset_t typedefs from this Apple-private header.
 * ravynOS's SDK provides the public __darwin_* equivalents instead, so alias
 * them here and let Apple's source compile unchanged.
 */
#ifndef B3_COMPAT_SYS__SIGSET_H
#define B3_COMPAT_SYS__SIGSET_H

#include <sys/_types.h>
#include <sys/_types/_mode_t.h>
#include <sys/_types/_pid_t.h>
#include <sys/_types/_sigset_t.h>

#ifndef __mode_t
#define __mode_t __darwin_mode_t
typedef __mode_t __b3_mode_t;
#endif
#ifndef __pid_t
#define __pid_t __darwin_pid_t
typedef __pid_t __b3_pid_t;
#endif
#ifndef __sigset_t
#define __sigset_t __darwin_sigset_t
typedef __sigset_t __b3_sigset_t;
#endif

#endif /* B3_COMPAT_SYS__SIGSET_H */
