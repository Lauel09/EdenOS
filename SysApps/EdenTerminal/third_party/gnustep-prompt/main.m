/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* Standalone GNUstep Prompt. GPL-2.0-or-later; see COPYING. */
#import "AppController.h"
#include <execinfo.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <objc/objc-exception.h>

static void
A23Backtrace (void)
{
  void *frames[64];
  int count = backtrace (frames, 64);
  if (count > 0)
    backtrace_symbols_fd (frames, count, 2);
}

static void
A23SignalHandler (int sig)
{
  static const char message[] = "\nA23-SIG handler\n";
  (void)!write (2, message, sizeof (message) - 1);
  A23Backtrace ();
  signal (sig, SIG_DFL);
  raise (sig);
}

static void
A23Uncaught (id exception)
{
  NSLog (@"A23-UNCAUGHT name=%@ reason=%@", [exception name],
         [exception reason]);
  A23Backtrace ();
}

int
main (int argc, const char **argv)
{
  if (!getenv ("A23_BT_OFF"))
    {
      struct sigaction action;
      memset (&action, 0, sizeof (action));
      action.sa_handler = A23SignalHandler;
      sigemptyset (&action.sa_mask);
      sigaction (SIGABRT, &action, NULL);
      sigaction (SIGSEGV, &action, NULL);
      sigaction (SIGBUS, &action, NULL);
      objc_setUncaughtExceptionHandler (A23Uncaught);
    }
  CREATE_AUTORELEASE_POOL (pool);
  [NSApplication sharedApplication];
  AppController *controller = [AppController new];
  [NSApp setDelegate:controller];
  [NSApp run];
  [NSApp setDelegate:nil];
  RELEASE (controller);
  RELEASE (pool);
  return 0;
}
