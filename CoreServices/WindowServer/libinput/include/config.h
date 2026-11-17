/*
 * config.h for libinput on ravynOS
 * Generated for the ravynOS port - minimal configuration
 */

#ifndef LIBINPUT_CONFIG_H
#define LIBINPUT_CONFIG_H

/* We do not have libwacom */
#define HAVE_LIBWACOM 0

/* We do not have debug GUI */
#define HAVE_DEBUG_GUI 0

/* We have locale support */
#define HAVE_LOCALE_H 1
#define HAVE_XLOCALE_H 1

/* We have versionsort (from libc) */
#define HAVE_VERSIONSORT 1

/* libevdev property support */
#define HAVE_LIBEVDEV_DISABLE_PROPERTY 1

/* Installed tests are not built */
#define HAVE_INSTALLED_TESTS 0

/* Meson build root (not used) */
#define MESON_BUILD_ROOT ""

#endif /* LIBINPUT_CONFIG_H */
