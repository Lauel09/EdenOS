// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Vali0004. From PureDarwin/xnu-loader, see ../LICENSE.
#ifndef CONSOLE_H
#define CONSOLE_H

#include "common.h"

VOID log_info(CONST CHAR16 *fmt, ...);
VOID log_error(CONST CHAR16 *fmt, ...);
VOID log_screen_quiet(VOID);
// Draw the log on the framebuffer on Apple firmware or with fbcon=1 in boot-args.txt.
VOID console_fb_init(AppContext *ctx);
VOID console_fb_stop(VOID);

#endif