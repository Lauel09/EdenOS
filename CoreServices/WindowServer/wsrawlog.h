/* stderr logger: NSLog's date banner reaches NSUserDefaults, which crashes
 * in the arm64 Foundation bring-up (A14). Same formatting, no banner. */
#ifndef WSRAWLOG_H
#define WSRAWLOG_H

#import <Foundation/NSString.h>
#include <stdarg.h>
#include <stdio.h>

static void ws_rawlog(NSString *format, ...)
{
    va_list args;
    va_start(args, format);
    NSString *s = [[NSString alloc] initWithFormat:format arguments:args];
    va_end(args);
    if (s != nil) {
        const char *c = [s UTF8String];
        if (c != NULL) {
            fputs(c, stderr);
            fputc('\n', stderr);
        }
    }
}

#define NSLog(...) ws_rawlog(__VA_ARGS__)

#endif
