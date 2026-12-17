/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* C9: config.h for the vendored libxkbcommon 1.6.0 world build.
 * Mirrors meson's configuration_data subset; the Apple US layout is compiled
 * into WindowServer (eden-us-keymap.h), so DFLT_XKB_CONFIG_ROOT is only a
 * last-resort fallback. */
#ifndef C9_XKB_CONFIG_H
#define C9_XKB_CONFIG_H
#define EXIT_INVALID_USAGE 2
#define LIBXKBCOMMON_VERSION "1.6.0"
#define _GNU_SOURCE 1
#define DFLT_XKB_CONFIG_ROOT "/System/Library/KeyboardLayout"
#define DFLT_XKB_CONFIG_EXTRA_PATH "/Library/KeyboardLayout"
#define XLOCALEDIR "/System/Library/Locale"
#define DEFAULT_XKB_RULES "evdev"
#define DEFAULT_XKB_MODEL "pc105"
#define DEFAULT_XKB_LAYOUT "us"
#define DEFAULT_XKB_VARIANT NULL
#define DEFAULT_XKB_OPTIONS NULL
#define HAVE_ASPRINTF 1
#define HAVE_VASPRINTF 1
#define HAVE_STRNDUP 1
#define HAVE_MMAP 1
#define HAVE_UNISTD_H 1
#endif
