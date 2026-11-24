/* ravynOS build compat: the ravynOS SDK ships arpa/nameser.h but resolv.h
 * includes <nameser.h>.  Apple's SDK provides both paths. */
#ifndef RAVYN_C2_NAMESER_COMPAT_H
#define RAVYN_C2_NAMESER_COMPAT_H
#include <arpa/nameser.h>
#endif
