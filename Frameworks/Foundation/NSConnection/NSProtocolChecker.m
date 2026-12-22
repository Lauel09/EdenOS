/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSProtocolChecker.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSMethodSignature.h>
#import <objc/runtime.h>
#include <stdlib.h>

static struct objc_method_description _nsprotocolchecker_find_method(Protocol *proto, SEL sel)
{
    struct objc_method_description empty = { NULL, NULL };
    if (proto == NULL || sel == NULL) {
        return empty;
    }
    struct objc_method_description desc = protocol_getMethodDescription(proto, sel, YES, YES);
    if (desc.types != NULL) {
        return desc;
    }
    desc = protocol_getMethodDescription(proto, sel, NO, YES);
    if (desc.types != NULL) {
        return desc;
    }
    unsigned int count = 0;
    Protocol **parents = protocol_copyProtocolList(proto, &count);
    if (parents != NULL) {
        for (unsigned int i = 0; i < count; i++) {
            desc = _nsprotocolchecker_find_method(parents[i], sel);
            if (desc.types != NULL) {
                free(parents);
                return desc;
            }
        }
        free(parents);
    }
    return empty;
}

@implementation NSProtocolChecker

+ protocolCheckerWithTarget:(NSObject *)target protocol:(Protocol *)protocol {
    return [[[self alloc] initWithTarget:target protocol:protocol] autorelease];
}

- initWithTarget:(NSObject *)target protocol:(Protocol *)protocol {
    _target = [target retain];
    _protocol = [protocol retain];
    return self;
}

- (void)dealloc {
    [_target release];
    [_protocol release];
    [super dealloc];
}

- (NSObject *)target {
    return _target;
}

- (Protocol *)protocol {
    return _protocol;
}

- (BOOL)conformsToProtocol:(Protocol *)aProtocol {
    if (_protocol != NULL && aProtocol != NULL) {
        return protocol_conformsToProtocol(_protocol, aProtocol);
    }
    return NO;
}

- (BOOL)respondsToSelector:(SEL)aSelector {
    struct objc_method_description desc = _nsprotocolchecker_find_method(_protocol, aSelector);
    if (desc.types == NULL) {
        return NO;
    }
    return [_target respondsToSelector:aSelector];
}

static void _nsprotocolchecker_strip_qualifiers(const char *src, char *dst, size_t cap)
{
    if (src == NULL || dst == NULL || cap == 0) {
        if (dst != NULL && cap > 0) dst[0] = '\0';
        return;
    }
    size_t out = 0;
    int depth = 0;
    BOOL inQuotes = NO;
    for (const char *p = src; *p != '\0' && out + 1 < cap; p++) {
        char c = *p;
        if (c == '"') {
            inQuotes = !inQuotes;
            dst[out++] = c;
            continue;
        }
        if (!inQuotes) {
            if (c == '{' || c == '(' || c == '[') {
                depth++;
            } else if ((c == '}' || c == ')' || c == ']') && depth > 0) {
                depth--;
            } else if (depth == 0 &&
                       (c == 'r' || c == 'n' || c == 'N' || c == 'o' ||
                        c == 'O' || c == 'R' || c == 'V')) {
                continue;
            }
        }
        dst[out++] = c;
    }
    dst[out] = '\0';
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)aSelector {
    struct objc_method_description desc = _nsprotocolchecker_find_method(_protocol, aSelector);
    if (desc.types != NULL) {
        char clean[512];
        _nsprotocolchecker_strip_qualifiers(desc.types, clean, sizeof(clean));
        return [NSMethodSignature signatureWithObjCTypes:clean];
    }
    return nil;
}

- (void)forwardInvocation:(NSInvocation *)anInvocation {
    SEL sel = [anInvocation selector];
    struct objc_method_description desc = _nsprotocolchecker_find_method(_protocol, sel);
    if (desc.types == NULL) {
        [self doesNotRecognizeSelector:sel];
        return;
    }
    [anInvocation invokeWithTarget:_target];
}

@end
