#import <runtime/objc.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSInvocation.h>
#include <Foundation/NSMethodSignature.h>
#include <Foundation/NSException.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const char *skipTypeQualifiers(const char *type) {
    while (type && (*type == 'r' || *type == 'n' || *type == 'N' ||
                    *type == 'o' || *type == 'O' || *type == 'R' || *type == 'V')) {
        type++;
    }
    return type;
}

#if defined(__arm64__)
static int countDoubleHFA(const char **type, int *count) {
    const char *p = *type;
    while (*p) {
        if (*p == '"') {
            p++;
            while (*p && *p != '"') p++;
            if (*p == '"') p++;
            continue;
        }
        if (*p >= '0' && *p <= '9') {
            p++;
            continue;
        }
        if (*p == '{') {
            p++;
            while (*p && *p != '=' && *p != '}') p++;
            if (*p == '=') p++;
            while (*p && *p != '}') {
                if (!countDoubleHFA(&p, count)) return 0;
            }
            if (*p != '}') return 0;
            p++;
            *type = p;
            return 1;
        }
        if (*p == 'd') {
            (*count)++;
            p++;
            *type = p;
            return 1;
        }
        return 0;
    }
    return 0;
}

static int isDoubleHFA(const char *type, int *count) {
    if (type == NULL || type[0] != '{') return 0;
    *count = 0;
    const char *p = type;
    if (!countDoubleHFA(&p, count)) return 0;
    return *p == '\0' && *count >= 1 && *count <= 4;
}

#endif

static void OBJCRaiseException(const char *name,const char *format,...) {
    va_list arguments;

    va_start(arguments,format);

    fprintf(stderr,"ObjC:%s:",name);
    vfprintf(stderr,format,arguments);
    fprintf(stderr,"\n");
    fflush(stderr);
    va_end(arguments);
}

#if !FOUNDATION_DISALLOW_FORWARDING
@interface NSObject(fastforwarding)
-forwardingTargetForSelector:(SEL)selector;
@end

@interface NSInvocation(_private)
+(NSInvocation *)invocationWithMethodSignature:(NSMethodSignature *)signature arguments:(void *)arguments;
@end

id NSObjCGetFastForwardTarget(id object,SEL selector){
   id check=nil;
   Class cls = object != nil ? object_getClass(object) : Nil;

   if(cls != Nil && class_respondsToSelector(cls, @selector(forwardingTargetForSelector:)))
    if((check=[object forwardingTargetForSelector:selector])==object)
     check=nil;

   return check;
}
#endif

#if defined(__arm64__)
typedef struct _NSForwardFrameArm64 {
    uint8_t  q[8][16];
    uint64_t x[9];
    void    *stackArgs;
    uint64_t retX[2];
    uint8_t  retQ[4][16];
} NSForwardFrame;
#elif defined(__x86_64__)
typedef struct _NSForwardFrameX86_64 {
    uint8_t  xmm[8][16];
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t r8;
    uint64_t r9;
    uint64_t rax;
    uint64_t isStret;
    void    *stackArgs;
    uint64_t retInt[2];
    uint64_t _pad;
    uint8_t  retXmm[2][16];
} NSForwardFrame;
#endif

void NSObjCForwardInvocation(void *returnValue,id object,SEL selector,va_list arguments){
   Class objCls = object != nil ? object_getClass(object) : Nil;
   NSMethodSignature *signature =
       (objCls != Nil && class_respondsToSelector(objCls, @selector(methodSignatureForSelector:)))
           ? [object methodSignatureForSelector:selector]
           : nil;
   if(signature==nil) {
    if (objCls != Nil && class_respondsToSelector(objCls, @selector(doesNotRecognizeSelector:)))
     [object doesNotRecognizeSelector:selector];
    else
     [NSException raise:NSInvalidArgumentException
                 format:@"%c[%s %s]: unrecognized selector sent to %s %p",
                        (objCls != Nil && class_isMetaClass(objCls)) ? '+' : '-',
                        objCls != Nil ? class_getName(objCls) : "(null)",
                        selector != NULL ? sel_getName(selector) : "(null selector)",
                        (objCls != Nil && class_isMetaClass(objCls)) ? "class" : "instance",
                        (void *)object];
   }
   else {
#if FOUNDATION_DISALLOW_FORWARDING
    Class class = object_getClass(object);
    OBJCRaiseException("ForwardingDisallowed", "%c[%s %s(%d)]", class_isMetaClass(class) ? '+' : '-', class_getName(class) , sel_getName(selector), selector);
#endif

    NSUInteger frameLength = [signature frameLength];
    uint8_t *packedFrame = __builtin_alloca(frameLength);
    bzero(packedFrame, frameLength);
    *(id *)packedFrame = object;
    *(SEL *)(packedFrame + sizeof(id)) = selector;

    NSUInteger argc = [signature numberOfArguments];
    for (NSUInteger i = 2; i < argc; ++i) {
        NSUInteger size = 0, align = 0;
        const char *type = skipTypeQualifiers([signature getArgumentTypeAtIndex:i]);
        NSGetSizeAndAlignment(type, &size, &align);
        NSUInteger offset = [signature _argumentOffsetAtIndex:i];

        if (type[0] == 'f' || type[0] == 'd') {
            double val = va_arg(arguments, double);
            if (type[0] == 'f') {
                float fval = (float)val;
                memcpy(packedFrame + offset, &fval, sizeof(float));
            } else {
                memcpy(packedFrame + offset, &val, sizeof(double));
            }
        } else if (size <= sizeof(uintptr_t)) {
            uintptr_t val = va_arg(arguments, uintptr_t);
            memcpy(packedFrame + offset, &val, size);
        } else {
            NSRaiseException(NSInvalidArgumentException, object, selector,
                @"Unhandled argument type %s size %lu in NSObjCForwardInvocation", type, (unsigned long)size);
        }
    }

    NSInvocation *invocation=[NSInvocation invocationWithMethodSignature:signature arguments:packedFrame];
    [invocation setTarget:object];

    [object forwardInvocation:invocation];
    if (returnValue != NULL)
        [invocation getReturnValue:returnValue];
   }
}

void NSObjCForwardSlow(NSForwardFrame *frame) {
#if defined(__arm64__)
    memset(frame->retX, 0, sizeof(frame->retX));
    memset(frame->retQ, 0, sizeof(frame->retQ));
    id object = (id)(uintptr_t)frame->x[0];
    SEL selector = (SEL)(uintptr_t)frame->x[1];
#elif defined(__x86_64__)
    memset(frame->retInt, 0, sizeof(frame->retInt));
    memset(frame->retXmm, 0, sizeof(frame->retXmm));
    id object = (id)(uintptr_t)(frame->isStret ? frame->rsi : frame->rdi);
    SEL selector = (SEL)(uintptr_t)(frame->isStret ? frame->rdx : frame->rsi);
#endif

    Class objCls = object != nil ? object_getClass(object) : Nil;
    NSMethodSignature *signature =
        (objCls != Nil && class_respondsToSelector(objCls, @selector(methodSignatureForSelector:)))
            ? [object methodSignatureForSelector:selector]
            : nil;
    if (signature == nil) {
        if (objCls != Nil && class_respondsToSelector(objCls, @selector(doesNotRecognizeSelector:))) {
            [object doesNotRecognizeSelector:selector];
        } else {
            [NSException raise:NSInvalidArgumentException
                        format:@"%c[%s %s]: unrecognized selector sent to %s %p",
                               (objCls != Nil && class_isMetaClass(objCls)) ? '+' : '-',
                               objCls != Nil ? class_getName(objCls) : "(null)",
                               selector != NULL ? sel_getName(selector) : "(null selector)",
                               (objCls != Nil && class_isMetaClass(objCls)) ? "class" : "instance",
                               (void *)object];
        }
        return;
    }

#if FOUNDATION_DISALLOW_FORWARDING
    Class cls = object_getClass(object);
    OBJCRaiseException("ForwardingDisallowed", "%c[%s %s(%p)]",
        class_isMetaClass(cls) ? '+' : '-', class_getName(cls), sel_getName(selector), selector);
#endif

    NSUInteger frameLength = [signature frameLength];
    uint8_t *packedFrame = __builtin_alloca(frameLength > 0 ? frameLength : 16);
    bzero(packedFrame, frameLength);
    if (frameLength >= sizeof(id))
        *(id *)packedFrame = object;
    if (frameLength >= sizeof(id) + sizeof(SEL))
        *(SEL *)(packedFrame + sizeof(id)) = selector;

    NSUInteger argc = [signature numberOfArguments];
#if defined(__arm64__)
    NSUInteger intIdx = 2; /* x2..x7 */
    NSUInteger fpIdx = 0;  /* q0..q7 */
    const uint8_t *stackCursor = (const uint8_t *)frame->stackArgs;
#elif defined(__x86_64__)
    uint64_t intRegs[6] = { frame->rdi, frame->rsi, frame->rdx, frame->rcx, frame->r8, frame->r9 };
    NSUInteger intIdx = frame->isStret ? 3 : 2;
    NSUInteger fpIdx = 0;  /* xmm0..xmm7 */
    const uint8_t *stackCursor = (const uint8_t *)frame->stackArgs;
#endif

    for (NSUInteger i = 2; i < argc; ++i) {
        NSUInteger size = 0, align = 0;
        const char *type = skipTypeQualifiers([signature getArgumentTypeAtIndex:i]);
        NSGetSizeAndAlignment(type, &size, &align);
        NSUInteger offset = [signature _argumentOffsetAtIndex:i];

        if (type[0] == 'f' || type[0] == 'd') {
            if (fpIdx < 8) {
#if defined(__arm64__)
                memcpy(packedFrame + offset, frame->q[fpIdx], size);
#elif defined(__x86_64__)
                memcpy(packedFrame + offset, frame->xmm[fpIdx], size);
#endif
                fpIdx++;
            } else {
                memcpy(packedFrame + offset, stackCursor, size);
                stackCursor += sizeof(uintptr_t);
            }
        } else if (size <= sizeof(uintptr_t)) {
#if defined(__arm64__)
            if (intIdx < 8) {
                memcpy(packedFrame + offset, &frame->x[intIdx], size);
                intIdx++;
            } else {
                memcpy(packedFrame + offset, stackCursor, size);
                stackCursor += sizeof(uintptr_t);
            }
#elif defined(__x86_64__)
            if (intIdx < 6) {
                memcpy(packedFrame + offset, &intRegs[intIdx], size);
                intIdx++;
            } else {
                memcpy(packedFrame + offset, stackCursor, size);
                stackCursor += sizeof(uintptr_t);
            }
#endif
        } else {
            NSRaiseException(NSInvalidArgumentException, object, selector,
                @"Unhandled argument type %s size %lu in NSObjCForwardSlow", type, (unsigned long)size);
        }
    }

    NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature arguments:packedFrame];
    [invocation setTarget:object];
    [object forwardInvocation:invocation];

    const char *retType = skipTypeQualifiers([signature methodReturnType]);
    NSUInteger retSize = [signature methodReturnLength];
    if (retSize == 0 || (retType != NULL && retType[0] == 'v'))
        return;

#if defined(__arm64__)
    if (retType[0] == 'f' || retType[0] == 'd') {
        [invocation getReturnValue:&frame->retQ[0]];
    } else {
        int hfaCount = 0;
        if (isDoubleHFA(retType, &hfaCount)) {
            double values[4] = {0.0, 0.0, 0.0, 0.0};
            [invocation getReturnValue:values];
            for (int i = 0; i < hfaCount; i++)
                memcpy(&frame->retQ[i][0], &values[i], sizeof(double));
        } else if (retSize <= sizeof(frame->retX)) {
            [invocation getReturnValue:&frame->retX[0]];
        } else if (frame->x[8] != 0) {
            [invocation getReturnValue:(void *)(uintptr_t)frame->x[8]];
        }
    }
#elif defined(__x86_64__)
    if (frame->isStret) {
        if (frame->rdi != 0)
            [invocation getReturnValue:(void *)(uintptr_t)frame->rdi];
        frame->retInt[0] = frame->rdi;
    } else if (retType[0] == 'f' || retType[0] == 'd') {
        [invocation getReturnValue:&frame->retXmm[0]];
    } else if (retSize <= sizeof(frame->retInt)) {
        [invocation getReturnValue:&frame->retInt[0]];
    }
#endif
}
