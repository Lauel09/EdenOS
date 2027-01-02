/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* EdenOS build compat: the EdenOS SDK ships arpa/nameser.h but resolv.h
 * includes <nameser.h>.  Apple's SDK provides both paths. */
#ifndef EDEN_C2_NAMESER_COMPAT_H
#define EDEN_C2_NAMESER_COMPAT_H
#include <arpa/nameser.h>
#endif
