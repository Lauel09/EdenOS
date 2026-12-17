/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* ravynOS build compat: the ravynOS SDK ships arpa/nameser.h but resolv.h
 * includes <nameser.h>.  Apple's SDK provides both paths. */
#ifndef RAVYN_C2_NAMESER_COMPAT_H
#define RAVYN_C2_NAMESER_COMPAT_H
#include <arpa/nameser.h>
#endif
