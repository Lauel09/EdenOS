/*-
 * ravynOS B3: Apple open(2) flags missing from the ravynOS SDK.
 *
 * Apple's libarchive uses O_SEARCH / O_NOFOLLOW_ANY for secure path walking
 * during extraction.  The ravynOS SDK does not declare them yet; these are the
 * public values from the host SDK (SDK: MacOSX.sdk/usr/include/sys/fcntl.h).
 * Defining them here lets Apple's source compile unchanged.
 */
#ifndef B3_COMPAT_APPLE_FLAGS_H
#define B3_COMPAT_APPLE_FLAGS_H

#include <sys/fcntl.h>

#ifndef O_EXEC
#define O_EXEC 0x40000000
#endif
#ifndef O_SEARCH
#define O_SEARCH (O_EXEC | O_DIRECTORY)
#endif
#ifndef O_NOFOLLOW_ANY
#define O_NOFOLLOW_ANY 0x20000000
#endif

#endif /* B3_COMPAT_APPLE_FLAGS_H */
