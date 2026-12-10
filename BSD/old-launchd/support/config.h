#ifndef __LAUNCHCTL_CONFIG_H__
#define __LAUNCHCTL_CONFIG_H__

/*
 * D9b: launchctl-specific build configuration.
 *
 * Apple's BSD/old-launchd/src/config.h derives HAVE_LIBAUDITD from
 * TARGET_OS_EMBEDDED and tests for systemstats; neither is built in this
 * sysroot yet.  Keep both off rather than linking against absent libraries.
 * This file shadows src/config.h because launchctl.c includes "config.h"
 * from its own directory.
 */

#include <TargetConditionals.h>

#define HAVE_LIBAUDITD 0
#define HAVE_SYSTEMSTATS 0

#endif /* __LAUNCHCTL_CONFIG_H__ */
