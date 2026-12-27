/* Copyright (c) 2006-2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSStringUTF8.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSValue.h>

#import "NSString/NSString_cString.h"

#ifdef __APPLE__
#include <dlfcn.h>
#include <limits.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

typedef void (*NSLogCStringFunc)(const char *string, unsigned length, BOOL withSyslogBanner);

// These are private-yet-sort-of-documented in Cocoa.
FOUNDATION_EXPORT NSLogCStringFunc _NSLogCStringFunction(void);
FOUNDATION_EXPORT void _NSSetLogCStringFunction(NSLogCStringFunc proc);

static void NSLogDefaultCStringFunction(const char *string, unsigned length, BOOL withSyslogBanner);

static NSLogCStringFunc sNSLogCString = NSLogDefaultCStringFunction;


#ifndef __APPLE__
static void NSLogFormat(NSString *format,...) {
   NSString *string;
   va_list   arguments;

   va_start(arguments,format);
   string=NSStringNewWithFormat(format,nil,arguments,NULL);
   va_end(arguments);

   NSPlatformLogString(string);

   [string release];
}
#endif

#ifdef __APPLE__
extern void NSPlatformLogCString(const char *utf8, unsigned length, BOOL withSyslogBanner);
extern void NSPlatformLogSyslogCString(const char *utf8, unsigned length);
extern bool _libtrace_show_private(const char *subsystem);
extern int *__CFConstantStringClassReference;
extern int *__NSConstantStringClassReference;
#endif

static void NSLogDefaultCStringFunction(const char *string, unsigned length, BOOL withSyslogBanner) {
#ifdef __APPLE__
   NSPlatformLogCString(string, length, withSyslogBanner);
#else
   NSString *message = [[NSString alloc] initWithBytes:string length:length encoding:NSUTF8StringEncoding];
   if (withSyslogBanner)
   {
      NSString *date=[[NSDate date]
                      descriptionWithCalendarFormat:@"%Y-%m-%d %H:%M:%S.%F"
                      timeZone:[NSTimeZone systemTimeZone] locale:nil];
      NSString *process=[[NSProcessInfo processInfo] processName];

      NSLogFormat(@"%@ %@[%d:%lx] %@",date,process,NSPlatformProcessID(),NSPlatformThreadID(),message);
   }
   else
   {
      NSPlatformLogString(message);
   }
   [message release];
#endif
}

#ifdef __APPLE__
typedef struct {
   char *data;
   size_t len;
   size_t cap;
   char stack[512];
} NSLogBuf;

static void nslog_buf_init(NSLogBuf *b) {
   b->data = b->stack;
   b->len = 0;
   b->cap = sizeof(b->stack);
   b->stack[0] = '\0';
}

static void nslog_buf_free(NSLogBuf *b) {
   if (b->data != b->stack)
      free(b->data);
   b->data = b->stack;
   b->len = 0;
   b->cap = sizeof(b->stack);
}

static void nslog_buf_append(NSLogBuf *b, const char *s, size_t n) {
   if (b == NULL || n == 0)
      return;
   if (b->len + n + 1 > b->cap) {
      size_t ncap = b->cap * 2;
      while (ncap < b->len + n + 1)
         ncap *= 2;
      char *nb = (b->data == b->stack) ? (char *)malloc(ncap) : (char *)realloc(b->data, ncap);
      if (nb == NULL)
         return;
      if (b->data == b->stack)
         memcpy(nb, b->stack, b->len);
      b->data = nb;
      b->cap = ncap;
   }
   memcpy(b->data + b->len, s, n);
   b->len += n;
   b->data[b->len] = '\0';
}

static void nslog_buf_append_str(NSLogBuf *b, const char *s) {
   if (b != NULL && s != NULL)
      nslog_buf_append(b, s, strlen(s));
}

static void nslog_buf_append_padded(NSLogBuf *b, const char *s, size_t n, int width, BOOL leftAdj) {
   if (b == NULL)
      return;
   if (width <= 0 || (size_t)width <= n) {
      nslog_buf_append(b, s, n);
      return;
   }
   size_t pad = (size_t)width - n;
   char spaces[32];
   memset(spaces, ' ', sizeof(spaces));
   if (!leftAdj) {
      while (pad > 0) {
         size_t chunk = pad < sizeof(spaces) ? pad : sizeof(spaces);
         nslog_buf_append(b, spaces, chunk);
         pad -= chunk;
      }
   }
   nslog_buf_append(b, s, n);
   if (leftAdj) {
      while (pad > 0) {
         size_t chunk = pad < sizeof(spaces) ? pad : sizeof(spaces);
         nslog_buf_append(b, spaces, chunk);
         pad -= chunk;
      }
   }
}

static void nslog_append_formatted(NSLogBuf *full, NSLogBuf *pub, const char *cfmt, ...) {
   char stackBuf[256];
   va_list ap, ap2;
   va_start(ap, cfmt);
   va_copy(ap2, ap);
   int n = vsnprintf(stackBuf, sizeof(stackBuf), cfmt, ap);
   va_end(ap);
   if (n <= 0) {
      va_end(ap2);
      return;
   }
   if ((size_t)n < sizeof(stackBuf)) {
      va_end(ap2);
      nslog_buf_append(full, stackBuf, (size_t)n);
      nslog_buf_append(pub, stackBuf, (size_t)n);
      return;
   }
   char *heapBuf = (char *)malloc((size_t)n + 1);
   if (heapBuf == NULL) {
      va_end(ap2);
      nslog_buf_append(full, stackBuf, sizeof(stackBuf) - 1);
      nslog_buf_append(pub, stackBuf, sizeof(stackBuf) - 1);
      return;
   }
   int n2 = vsnprintf(heapBuf, (size_t)n + 1, cfmt, ap2);
   va_end(ap2);
   if (n2 > 0) {
      size_t outn = (size_t)n2 <= (size_t)n ? (size_t)n2 : (size_t)n;
      nslog_buf_append(full, heapBuf, outn);
      nslog_buf_append(pub, heapBuf, outn);
   }
   free(heapBuf);
}

static BOOL nslog_is_constant_string(id obj) {
   if (obj == nil)
      return NO;
   Class cls = object_getClass(obj);
   if (cls == (Class)&__CFConstantStringClassReference ||
       cls == (Class)&__NSConstantStringClassReference)
      return YES;
   const char *name = class_getName(cls);
   return name != NULL && (strcmp(name, "__NSCFConstantString") == 0 ||
                           strcmp(name, "NSConstantString") == 0);
}

/* Format an NSNumber (including subclasses) by numeric value without invoking
 * a subclass's overridden -description, matching macOS 26.0 system log behavior. */
static void nslog_format_nsnumber_value(NSNumber *num, char *out, size_t outSize, size_t *outLen) {
   *outLen = 0;
   if (num == nil || outSize == 0)
      return;
   const char *t = [num objCType];
   int n = 0;
   if (t != NULL && t[0] != '\0') {
      switch (t[0]) {
         case 'B':
            n = snprintf(out, outSize, "%d", [num boolValue] ? 1 : 0);
            break;
         case 'c':
            n = snprintf(out, outSize, "%d", (int)[num charValue]);
            break;
         case 'C':
            n = snprintf(out, outSize, "%u", (unsigned)[num unsignedCharValue]);
            break;
         case 's':
            n = snprintf(out, outSize, "%d", (int)[num shortValue]);
            break;
         case 'S':
            n = snprintf(out, outSize, "%u", (unsigned)[num unsignedShortValue]);
            break;
         case 'i':
            n = snprintf(out, outSize, "%d", [num intValue]);
            break;
         case 'I':
            n = snprintf(out, outSize, "%u", [num unsignedIntValue]);
            break;
         case 'l':
            n = snprintf(out, outSize, "%ld", [num longValue]);
            break;
         case 'L':
            n = snprintf(out, outSize, "%lu", [num unsignedLongValue]);
            break;
         case 'q':
            n = snprintf(out, outSize, "%lld", [num longLongValue]);
            break;
         case 'Q':
            n = snprintf(out, outSize, "%llu", [num unsignedLongLongValue]);
            break;
         case 'f':
            n = snprintf(out, outSize, "%.7g", (double)[num floatValue]);
            break;
         case 'd':
            n = snprintf(out, outSize, "%.16g", [num doubleValue]);
            break;
         default:
            n = snprintf(out, outSize, "%lld", [num longLongValue]);
            break;
      }
   } else {
      n = snprintf(out, outSize, "%lld", [num longLongValue]);
   }
   if (n > 0)
      *outLen = (size_t)n < outSize ? (size_t)n : outSize - 1;
}

/* Strict allowlist matching macOS 26.0 NSLog top-level system-log visibility.
 * Note: NSNumber and NSError (including subclasses) are formatted separately
 * so subclass -description overrides cannot leak private text. */
static BOOL nslog_object_is_public_desc(id obj) {
   if (obj == nil)
      return YES;
   Class cls = object_getClass(obj);
   if (cls == Nil)
      return NO;
   if (class_isMetaClass(cls))
      return YES;
   if (nslog_is_constant_string(obj))
      return YES;
   if ([obj isKindOfClass:[NSException class]])
      return YES;
   if ([obj isKindOfClass:[NSDate class]])
      return YES;
   return NO;
}

static BOOL nslog_is_static_cstring(const char *s) {
   if (s == NULL)
      return NO;
   Dl_info info;
   if (dladdr(s, &info) != 0 && info.dli_fbase != NULL) {
      const struct mach_header_64 *mh = (const struct mach_header_64 *)info.dli_fbase;
      if (mh->magic == MH_MAGIC_64) {
         unsigned long seg_size = 0;
         uint8_t *seg = getsegmentdata(mh, "__TEXT", &seg_size);
         if (seg != NULL && (uintptr_t)s >= (uintptr_t)seg &&
             (uintptr_t)s < (uintptr_t)(seg + seg_size))
            return YES;
      }
   }
   return NO;
}

static char *nslog_nsstring_to_utf8(NSString *str, size_t *outLen) {
   *outLen = 0;
   if (str == nil)
      return NULL;
   NSUInteger length = [str length];
   if (length == 0)
      return NULL;
   unichar stackBuf[256];
   unichar *unicode = stackBuf;
   if (length > 256) {
      unicode = NSZoneMalloc(NULL, length * sizeof(unichar));
      if (unicode == NULL)
         return NULL;
   }
   NSUInteger byteLength = 0;
   [str getCharacters:unicode];
   char *bytes = NSUnicodeToUTF8(unicode, length, NO, &byteLength, NULL, YES);
   if (unicode != stackBuf)
      NSZoneFree(NULL, unicode);
   if (bytes == NULL)
      return NULL;
   /* NSUnicodeToUTF8 with zeroTerminate=YES includes the trailing NUL in
    * byteLength; exclude it so stderr/syslog never emit a NUL byte. */
   while (byteLength > 0 && bytes[byteLength - 1] == '\0')
      byteLength--;
   *outLen = (size_t)byteLength;
   return bytes;
}

static void nslog_append_redacted_nserror(NSLogBuf *pub, NSError *err, int depth) {
   if (pub == NULL)
      return;
   if (err == nil || depth > 4) {
      nslog_buf_append_str(pub, "<private>");
      return;
   }
   NSString *dom = [err domain];
   NSInteger code = [err code];
   NSDictionary *ui = [err userInfo];
   char hdr[64];
   nslog_buf_append_str(pub, "Error Domain=");
   if (dom != nil && [dom isKindOfClass:[NSString class]]) {
      size_t dlen = 0;
      char *du = nslog_nsstring_to_utf8(dom, &dlen);
      if (du != NULL) {
         nslog_buf_append(pub, du, dlen);
         NSZoneFree(NULL, du);
      } else {
         nslog_buf_append_str(pub, "");
      }
   } else {
      nslog_buf_append_str(pub, "<private>");
   }
   int n = snprintf(hdr, sizeof(hdr), " Code=%ld", (long)code);
   if (n > 0)
      nslog_buf_append(pub, hdr, (size_t)n);

   id locDesc = (ui != nil) ? [ui objectForKey:NSLocalizedDescriptionKey] : nil;
   if (locDesc != nil && nslog_is_constant_string(locDesc)) {
      size_t llen = 0;
      char *lu = nslog_nsstring_to_utf8((NSString *)locDesc, &llen);
      if (lu != NULL) {
         nslog_buf_append_str(pub, " \"");
         nslog_buf_append(pub, lu, llen);
         nslog_buf_append_str(pub, "\"");
         NSZoneFree(NULL, lu);
      }
   } else if (dom != nil && [dom isEqualToString:NSPOSIXErrorDomain]) {
      const char *es = strerror((int)code);
      if (es != NULL && es[0] != '\0') {
         nslog_buf_append_str(pub, " \"");
         nslog_buf_append_str(pub, es);
         nslog_buf_append_str(pub, "\"");
      }
   }

   if (ui != nil && [ui count] > 0) {
      nslog_buf_append_str(pub, " UserInfo={");
      BOOL first = YES;
      for (id key in ui) {
         if (!first)
            nslog_buf_append_str(pub, ", ");
         first = NO;
         /* macOS 26.0 keeps userInfo string keys visible (even runtime keys). */
         if (key != nil && [key isKindOfClass:[NSString class]]) {
            size_t klen = 0;
            char *ku = nslog_nsstring_to_utf8((NSString *)key, &klen);
            if (ku != NULL) {
               nslog_buf_append(pub, ku, klen);
               NSZoneFree(NULL, ku);
            }
         } else {
            nslog_buf_append_str(pub, "<private>");
         }
         nslog_buf_append_str(pub, "=");
         id val = [ui objectForKey:key];
         if (val == nil) {
            nslog_buf_append_str(pub, "(null)");
         } else if ([val isKindOfClass:[NSError class]]) {
            char ptrbuf[32];
            int pn = snprintf(ptrbuf, sizeof(ptrbuf), "%p {", (void *)val);
            if (pn > 0)
               nslog_buf_append(pub, ptrbuf, (size_t)pn);
            nslog_append_redacted_nserror(pub, (NSError *)val, depth + 1);
            nslog_buf_append_str(pub, "}");
         } else if ([val isKindOfClass:[NSNumber class]]) {
            char nbuf[64];
            size_t nlen = 0;
            nslog_format_nsnumber_value((NSNumber *)val, nbuf, sizeof(nbuf), &nlen);
            nslog_buf_append(pub, nbuf, nlen);
         } else if (nslog_is_constant_string(val)) {
            size_t vlen = 0;
            char *vu = nslog_nsstring_to_utf8((NSString *)val, &vlen);
            if (vu != NULL) {
               nslog_buf_append(pub, vu, vlen);
               NSZoneFree(NULL, vu);
            }
         } else if (class_isMetaClass(object_getClass(val))) {
            const char *cname = class_getName((Class)val);
            nslog_buf_append_str(pub, cname ? cname : "<private>");
         } else {
            /* NSDate, runtime NSString, NSURL, collections, etc. are <private> in userInfo. */
            nslog_buf_append_str(pub, "<private>");
         }
      }
      nslog_buf_append_str(pub, "}");
   }
}

/* Single-pass dual formatter for eligible ASCII constant format strings.
 * Calls -description at most once per %@ argument. pub may be NULL when only
 * the unredacted output is needed. */
static void nslog_format_dual_ascii(const unichar *fmt, NSUInteger fmtLen,
                                    va_list arguments, NSLogBuf *full, NSLogBuf *pub) {
   NSUInteger i = 0;
   while (i < fmtLen) {
      if (fmt[i] != '%') {
         char c = (char)fmt[i++];
         nslog_buf_append(full, &c, 1);
         nslog_buf_append(pub, &c, 1);
         continue;
      }
      NSUInteger specStart = i++;
      if (i < fmtLen && fmt[i] == '%') {
         char pct = '%';
         nslog_buf_append(full, &pct, 1);
         nslog_buf_append(pub, &pct, 1);
         i++;
         continue;
      }

      /* Build a clean C format specifier in cfmt for scalar formatting */
      char cfmt[64];
      size_t cf = 0;
      cfmt[cf++] = '%';

      BOOL leftAdj = NO;
      while (i < fmtLen) {
         unichar ch = fmt[i];
         if (ch == '-' || ch == '+' || ch == ' ' || ch == '#' || ch == '0') {
            if (ch == '-')
               leftAdj = YES;
            if (cf + 2 < sizeof(cfmt))
               cfmt[cf++] = (char)ch;
            i++;
         } else {
            break;
         }
      }

      int width = 0;
      BOOL hasWidth = NO;
      if (i < fmtLen && fmt[i] == '*') {
         width = va_arg(arguments, int);
         hasWidth = YES;
         if (width < 0) {
            if (!leftAdj && cf + 2 < sizeof(cfmt))
               cfmt[cf++] = '-';
            leftAdj = YES;
            width = (width == INT_MIN) ? INT_MAX : -width;
         }
         int wn = snprintf(cfmt + cf, sizeof(cfmt) - cf, "%d", width);
         if (wn > 0 && cf + (size_t)wn < sizeof(cfmt))
            cf += (size_t)wn;
         i++;
      } else {
         while (i < fmtLen && fmt[i] >= '0' && fmt[i] <= '9') {
            hasWidth = YES;
            width = width * 10 + (int)(fmt[i] - '0');
            if (cf + 2 < sizeof(cfmt))
               cfmt[cf++] = (char)fmt[i];
            i++;
         }
      }

      int prec = -1;
      if (i < fmtLen && fmt[i] == '.') {
         i++;
         if (i < fmtLen && fmt[i] == '*') {
            int p = va_arg(arguments, int);
            i++;
            if (p >= 0) {
               prec = p;
               int pn = snprintf(cfmt + cf, sizeof(cfmt) - cf, ".%d", prec);
               if (pn > 0 && cf + (size_t)pn < sizeof(cfmt))
                  cf += (size_t)pn;
            }
            /* Negative '*' precision means no precision given (C99/POSIX). */
         } else {
            prec = 0;
            if (cf + 2 < sizeof(cfmt))
               cfmt[cf++] = '.';
            while (i < fmtLen && fmt[i] >= '0' && fmt[i] <= '9') {
               prec = prec * 10 + (int)(fmt[i] - '0');
               if (cf + 2 < sizeof(cfmt))
                  cfmt[cf++] = (char)fmt[i];
               i++;
            }
         }
      }

      enum { LEN_NONE, LEN_HH, LEN_H, LEN_L, LEN_LL, LEN_Z, LEN_T, LEN_J, LEN_LD } lmod = LEN_NONE;
      if (i < fmtLen) {
         unichar m = fmt[i];
         if (m == 'h') {
            i++;
            if (i < fmtLen && fmt[i] == 'h') {
               lmod = LEN_HH;
               if (cf + 3 < sizeof(cfmt)) { cfmt[cf++] = 'h'; cfmt[cf++] = 'h'; }
               i++;
            } else {
               lmod = LEN_H;
               if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 'h';
            }
         } else if (m == 'l') {
            i++;
            if (i < fmtLen && fmt[i] == 'l') {
               lmod = LEN_LL;
               if (cf + 3 < sizeof(cfmt)) { cfmt[cf++] = 'l'; cfmt[cf++] = 'l'; }
               i++;
            } else {
               lmod = LEN_L;
               if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 'l';
            }
         } else if (m == 'q') {
            lmod = LEN_LL;
            if (cf + 3 < sizeof(cfmt)) { cfmt[cf++] = 'l'; cfmt[cf++] = 'l'; }
            i++;
         } else if (m == 'z') {
            lmod = LEN_Z;
            if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 'z';
            i++;
         } else if (m == 't') {
            lmod = LEN_T;
            if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 't';
            i++;
         } else if (m == 'j') {
            lmod = LEN_J;
            if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 'j';
            i++;
         } else if (m == 'L') {
            lmod = LEN_LD;
            if (cf + 2 < sizeof(cfmt)) cfmt[cf++] = 'L';
            i++;
         }
      }

      if (i >= fmtLen) {
         for (NSUInteger k = specStart; k < fmtLen; k++) {
            char c = (char)fmt[k];
            nslog_buf_append(full, &c, 1);
            nslog_buf_append(pub, &c, 1);
         }
         break;
      }

      unichar conv = fmt[i++];
      if (cf + 2 < sizeof(cfmt))
         cfmt[cf++] = (char)conv;
      cfmt[cf] = '\0';

      if (conv == '@') {
         id obj = va_arg(arguments, id);
         int w = hasWidth ? width : 0;
         if (obj == nil) {
            /* macOS ignores width for %@ on stderr, applies it in system log. */
            nslog_buf_append(full, "(null)", 6);
            nslog_buf_append_padded(pub, "(null)", 6, w, leftAdj);
         } else {
            /* Call -description ONCE for full (and allowed public objects). */
            NSString *desc = [obj description];
            size_t dlen = 0;
            char *du = nslog_nsstring_to_utf8(desc, &dlen);
            const char *fullStr = du ? du : (desc ? "" : "(null)");
            size_t fullLen = du ? dlen : (desc ? 0 : 6);
            nslog_buf_append(full, fullStr, fullLen);
            if (pub != NULL) {
               if ([obj isKindOfClass:[NSNumber class]]) {
                  char nbuf[64];
                  size_t nlen = 0;
                  nslog_format_nsnumber_value((NSNumber *)obj, nbuf, sizeof(nbuf), &nlen);
                  nslog_buf_append_padded(pub, nbuf, nlen, w, leftAdj);
               } else if ([obj isKindOfClass:[NSError class]]) {
                  NSLogBuf errBuf;
                  nslog_buf_init(&errBuf);
                  nslog_append_redacted_nserror(&errBuf, (NSError *)obj, 0);
                  nslog_buf_append_padded(pub, errBuf.data, errBuf.len, w, leftAdj);
                  nslog_buf_free(&errBuf);
               } else if (nslog_object_is_public_desc(obj)) {
                  nslog_buf_append_padded(pub, fullStr, fullLen, w, leftAdj);
               } else {
                  /* <private> is never padded. */
                  nslog_buf_append_str(pub, "<private>");
               }
            }
            if (du != NULL)
               NSZoneFree(NULL, du);
         }
      } else if (conv == 's') {
         const char *s = va_arg(arguments, const char *);
         if (s == NULL) {
            nslog_buf_append_padded(full, "(null)", 6, hasWidth ? width : 0, leftAdj);
            nslog_buf_append_padded(pub, "(null)", 6, hasWidth ? width : 0, leftAdj);
         } else {
            size_t slen = (prec >= 0) ? strnlen(s, (size_t)prec) : strlen(s);
            nslog_buf_append_padded(full, s, slen, hasWidth ? width : 0, leftAdj);
            if (nslog_is_static_cstring(s)) {
               nslog_buf_append_padded(pub, s, slen, hasWidth ? width : 0, leftAdj);
            } else {
               nslog_buf_append_str(pub, "<private>");
            }
         }
      } else if (conv == 'S') {
         const unichar *ws = va_arg(arguments, const unichar *);
         if (ws == NULL) {
            nslog_buf_append_padded(full, "(null)", 6, hasWidth ? width : 0, leftAdj);
            nslog_buf_append_padded(pub, "(null)", 6, hasWidth ? width : 0, leftAdj);
         } else {
            NSUInteger wlen = 0;
            while (ws[wlen] != 0)
               wlen++;
            if (prec >= 0 && (NSUInteger)prec < wlen)
               wlen = (NSUInteger)prec;
            NSUInteger blen = 0;
            char *ub = NSUnicodeToUTF8(ws, wlen, NO, &blen, NULL, YES);
            if (ub != NULL) {
               while (blen > 0 && ub[blen - 1] == '\0')
                  blen--;
               nslog_buf_append_padded(full, ub, (size_t)blen, hasWidth ? width : 0, leftAdj);
               NSZoneFree(NULL, ub);
            }
            nslog_buf_append_str(pub, "<private>");
         }
      } else {
         switch (conv) {
            case 'D':
               cfmt[cf - 1] = 'd';
               /* fall through */
            case 'd': case 'i':
               if (lmod == LEN_LL) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, long long));
               else if (lmod == LEN_L) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, long));
               else if (lmod == LEN_Z) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, ssize_t));
               else if (lmod == LEN_T) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, ptrdiff_t));
               else if (lmod == LEN_J) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, intmax_t));
               else nslog_append_formatted(full, pub, cfmt, va_arg(arguments, int));
               break;
            case 'U':
               cfmt[cf - 1] = 'u';
               /* fall through */
            case 'O':
               if (conv == 'O')
                  cfmt[cf - 1] = 'o';
               /* fall through */
            case 'u': case 'o': case 'x': case 'X':
               if (lmod == LEN_LL) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, unsigned long long));
               else if (lmod == LEN_L) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, unsigned long));
               else if (lmod == LEN_Z) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, size_t));
               else if (lmod == LEN_T) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, ptrdiff_t));
               else if (lmod == LEN_J) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, uintmax_t));
               else nslog_append_formatted(full, pub, cfmt, va_arg(arguments, unsigned int));
               break;
            case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A':
               if (lmod == LEN_LD) nslog_append_formatted(full, pub, cfmt, va_arg(arguments, long double));
               else nslog_append_formatted(full, pub, cfmt, va_arg(arguments, double));
               break;
            case 'c':
               nslog_append_formatted(full, pub, cfmt, va_arg(arguments, int));
               break;
            case 'C': {
               unichar uc = (unichar)va_arg(arguments, int);
               NSUInteger blen = 0;
               char *ub = NSUnicodeToUTF8(&uc, 1, NO, &blen, NULL, YES);
               if (ub != NULL) {
                  while (blen > 0 && ub[blen - 1] == '\0')
                     blen--;
                  nslog_buf_append_padded(full, ub, (size_t)blen, hasWidth ? width : 0, leftAdj);
                  nslog_buf_append_padded(pub, ub, (size_t)blen, hasWidth ? width : 0, leftAdj);
                  NSZoneFree(NULL, ub);
               }
               break;
            }
            case 'p':
               nslog_append_formatted(full, pub, cfmt, va_arg(arguments, void *));
               break;
            case 'n': {
               int *np = va_arg(arguments, int *);
               if (np != NULL)
                  *np = (int)full->len;
               break;
            }
            default: {
               char ch = (char)conv;
               nslog_buf_append(full, &ch, 1);
               nslog_buf_append(pub, &ch, 1);
               break;
            }
         }
      }
   }
}

static void nslog_scan_format_ascii(const unichar *fmt, NSUInteger len,
                                    BOOL *isAscii, BOOL *hasPositional,
                                    BOOL *hasPrivateCandidate) {
   *isAscii = YES;
   *hasPositional = NO;
   *hasPrivateCandidate = NO;
   NSUInteger i = 0;
   while (i < len) {
      if (fmt[i] >= 0x80) {
         *isAscii = NO;
         return;
      }
      if (fmt[i] != '%') {
         i++;
         continue;
      }
      i++;
      if (i < len && fmt[i] == '%') {
         i++;
         continue;
      }
      while (i < len) {
         unichar c = fmt[i];
         if (c >= 0x80) {
            *isAscii = NO;
            return;
         }
         if (c >= '0' && c <= '9') {
            NSUInteger j = i;
            while (j < len && fmt[j] >= '0' && fmt[j] <= '9')
               j++;
            if (j < len && fmt[j] == '$') {
               *hasPositional = YES;
               return;
            }
            i = j;
            continue;
         }
         if (c == '-' || c == '+' || c == ' ' || c == '#' || c == '.' || c == '*' ||
             c == 'h' || c == 'l' || c == 'q' || c == 'z' || c == 't' || c == 'j' || c == 'L') {
            i++;
            continue;
         }
         if (c == '@' || c == 's' || c == 'S')
            *hasPrivateCandidate = YES;
         i++;
         break;
      }
   }
}
#endif

void NSLogv(NSString *format,va_list arguments) {
   if (format == nil)
      return;

#ifdef __APPLE__
   bool showPrivate = _libtrace_show_private("");
   BOOL isConst = nslog_is_constant_string(format);
   NSUInteger fmtLen = [format length];
   if (fmtLen == 0) {
      sNSLogCString("", 0, YES);
      NSPlatformLogSyslogCString((showPrivate || isConst) ? "" : "<private>",
                                 (showPrivate || isConst) ? 0 : 9);
      return;
   }
   unichar fmtStack[256];
   unichar *fmtBuf = fmtStack;
   if (fmtLen > 256) {
      fmtBuf = NSZoneMalloc(NULL, fmtLen * sizeof(unichar));
      if (fmtBuf == NULL)
         return;
   }
   [format getCharacters:fmtBuf];
   BOOL isAscii = NO, hasPositional = NO, hasPrivCand = NO;
   if (isConst)
      nslog_scan_format_ascii(fmtBuf, fmtLen, &isAscii, &hasPositional, &hasPrivCand);

   if (isConst && isAscii && !hasPositional) {
      NSLogBuf full, pub;
      nslog_buf_init(&full);
      BOOL needPub = hasPrivCand && !showPrivate;
      if (needPub)
         nslog_buf_init(&pub);
      nslog_format_dual_ascii(fmtBuf, fmtLen, arguments, &full, needPub ? &pub : NULL);
      if (fmtBuf != fmtStack)
         NSZoneFree(NULL, fmtBuf);
      sNSLogCString(full.data, (unsigned)full.len, YES);
      if (needPub)
         NSPlatformLogSyslogCString(pub.data, (unsigned)pub.len);
      else
         NSPlatformLogSyslogCString(full.data, (unsigned)full.len);
      nslog_buf_free(&full);
      if (needPub)
         nslog_buf_free(&pub);
      return;
   }

   if (fmtBuf != fmtStack)
      NSZoneFree(NULL, fmtBuf);

   /* Fast paths: either ineligible format (runtime/non-ASCII/positional ->
    * syslog gets "<private>" unless showPrivate) or eligible scalar-only
    * format (same text for both stderr and syslog). Format once. */
   NSString *string = NSStringNewWithFormat(format, nil, arguments, NULL);
   if (string == nil)
      return;
   size_t byteLength = 0;
   char *bytes = nslog_nsstring_to_utf8(string, &byteLength);
   [string release];
   if (bytes == NULL) {
      sNSLogCString("", 0, YES);
      if (showPrivate || (isConst && isAscii && !hasPositional))
         NSPlatformLogSyslogCString("", 0);
      else
         NSPlatformLogSyslogCString("<private>", 9);
      return;
   }
   sNSLogCString(bytes, (unsigned)byteLength, YES);
   if (showPrivate || (isConst && isAscii && !hasPositional))
      NSPlatformLogSyslogCString(bytes, (unsigned)byteLength);
   else
      NSPlatformLogSyslogCString("<private>", 9);
   NSZoneFree(NULL, bytes);
#else
   NSString *string=NSStringNewWithFormat(format,nil,arguments,NULL);
   if (string == nil)
      return;

   NSUInteger length=[string length];
   if (length == 0) {
      [string release];
      sNSLogCString("", 0, YES);
      return;
   }

   unichar stackBuf[256];
   unichar *unicode = stackBuf;
   if (length > 256) {
      unicode = NSZoneMalloc(NULL, length * sizeof(unichar));
      if (unicode == NULL) {
         [string release];
         return;
      }
   }

   NSUInteger byteLength = 0;
   [string getCharacters:unicode];
   char *bytes = NSUnicodeToUTF8(unicode, length, NO, &byteLength, NULL, YES);
   if (unicode != stackBuf)
      NSZoneFree(NULL, unicode);
   [string release];
   if (bytes == NULL) return;

   /* NSUnicodeToUTF8 with zeroTerminate=YES includes the trailing NUL in
    * byteLength; exclude it so stderr/syslog never emit a NUL byte. */
   while (byteLength > 0 && bytes[byteLength - 1] == '\0')
      byteLength--;

   sNSLogCString(bytes, (unsigned)byteLength, YES);
   NSZoneFree(NULL, bytes);
#endif
}

void NSLog(NSString *format,...) {
   va_list arguments;

   va_start(arguments,format);
   NSLogv(format,arguments);
   va_end(arguments);
}

NSLogCStringFunc _NSLogCStringFunction(void)
{
   return sNSLogCString;
}

void _NSSetLogCStringFunction(NSLogCStringFunc proc)
{
   sNSLogCString=proc?proc:NSLogDefaultCStringFunction;
}


const char *NSGetSizeAndAlignment(const char *type, NSUInteger *size, NSUInteger *alignment)
{
    NSUInteger ignore = 0;
    if (!size) {
        size = &ignore;
    }
    if (!alignment) {
        alignment = &ignore;
    }

    *size = 0;
    *alignment = 0;

    *size = objc_ext_sizeof_type(type);
    *alignment = objc_ext_alignof_type(type);
    return objc_ext_skip_type_specifier(type, NO);
}


SEL NSSelectorFromString(NSString *selectorName) {
   NSUInteger length=[selectorName length];
   char     cString[length+1];

   [selectorName getCString:cString maxLength:length+1 encoding:NSASCIIStringEncoding];

   return sel_getUid(cString);
}

NSString *NSStringFromSelector(SEL selector) {
   if(selector==NULL)
    return @"";

    const char *name = sel_getName(selector);
    return NSAutorelease(NSString_anyCStringNewWithBytes(NSASCIIStringEncoding, NULL,name, strlen(name)));
}

Class NSClassFromString(NSString *className) {
   if (className != nil) {
    NSUInteger length=[className length];
    char     cString[length+1];

    [className getCString:cString maxLength:length+1 encoding:NSASCIIStringEncoding];

    return objc_lookUpClass(cString);
   }
   else
    return nil;
}

NSString *NSStringFromClass(Class class) {
   if(class==Nil)
    return nil;

    const char *name = class_getName(class);
    return NSAutorelease(NSString_anyCStringNewWithBytes(NSASCIIStringEncoding, NULL,name, strlen(name)));
}

NSString *NSStringFromProtocol(Protocol *proto) {
   if(proto==NULL)
    return @"nil";

    const char *name = protocol_getName(proto);
    if(name==NULL)
     return @"nil";
    return NSAutorelease(NSString_anyCStringNewWithBytes(NSASCIIStringEncoding, NULL,name, strlen(name)));
}

