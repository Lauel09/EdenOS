#include <stddef.h>
#import <CoreGraphics/CGAffineTransform.h>
#import <CoreGraphics/CGFunction.h>
#import <CoreGraphics/CGPath.h>
#import <CoreGraphics/CGPattern.h>
#import <Onyx2D/O2AffineTransform.h>
#import <Onyx2D/O2Function.h>
#import <Onyx2D/O2Pattern.h>
#import <Onyx2D/O2Path.h>

static inline CGAffineTransform CGAffineTransformFromO2(O2AffineTransform xform) {
    CGAffineTransform result = {xform.a, xform.b, xform.c, xform.d, xform.tx, xform.ty};

    return result;
}

/* Apple: public CoreGraphics arrays are CGFloat (double on LP64); Onyx2D's
   arrays are O2Float (float).  Convert element-by-element. */
static inline void O2ConvertCGFloatArray(const CGFloat *src, O2Float *dst, size_t count) {
    for (size_t i = 0; i < count; i++) dst[i] = (O2Float)src[i];
}

static inline O2AffineTransform O2AffineTransformFromCG(CGAffineTransform xform) {
    O2AffineTransform result = {xform.a, xform.b, xform.c, xform.d, xform.tx, xform.ty};

    return result;
}

/* Apple: CGAffineTransform has six CGFloats (doubles on LP64, 48 bytes);
   O2AffineTransform has six O2Floats (floats, 24 bytes).  Reinterpret-casting
   the pointer reads the low 32 bits of each double -- e.g. 1.0 becomes 0.0f --
   and also advances the pointer by the wrong stride.  Convert every field.
   A compound literal lives for the enclosing block, so taking its address is
   safe for the duration of the O2Path* call.  NULL keeps its Apple meaning of
   "no transform". */
#define O2AffineTransformPtrFromCG(xform) \
    ((xform) ? &(O2AffineTransform){ (O2Float)(xform)->a, (O2Float)(xform)->b, \
                                     (O2Float)(xform)->c, (O2Float)(xform)->d, \
                                     (O2Float)(xform)->tx, (O2Float)(xform)->ty } \
             : (const O2AffineTransform *)NULL)

static inline const O2FunctionCallbacks *O2FunctionCallbacksFromCG(const CGFunctionCallbacks *callbacks) {
    return (const O2FunctionCallbacks *)callbacks;
}

static inline const O2PatternCallbacks *O2PatternCallbacksFromCG(const CGPatternCallbacks *callbacks) {
    return (const O2PatternCallbacks *)callbacks;
}

static inline O2PathApplierFunction O2PathApplierFunctionFromCG(const CGPathApplierFunction function) {
    return (O2PathApplierFunction)function;
}
