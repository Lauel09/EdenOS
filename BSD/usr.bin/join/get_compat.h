/*-
 * X1 port note: Apple's text_cmds join build obtains this header from the
 * xcodeproj; it is not shipped in the apple-oss-distributions source tree.
 * The FreeBSD fallback in join.c defines COMPAT_MODE(func, mode) as 1, and
 * host probe (macOS 26.0, /usr/bin/join) confirms the Unix2003 behaviour.
 * Provide the same definition locally rather than bending join.c.
 */
#ifndef _GET_COMPAT_H_
#define _GET_COMPAT_H_
#define COMPAT_MODE(func, mode) 1
#endif
