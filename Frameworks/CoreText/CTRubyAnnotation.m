/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTRubyAnnotation.h>
#import <CoreText/CTInternal.h>
#import <Foundation/Foundation.h>

const CFStringRef kCTRubyAnnotationSizeFactorAttributeName = (CFStringRef)@"CTRubyAnnotationSizeFactor";
const CFStringRef kCTRubyAnnotationScaleToFitAttributeName = (CFStringRef)@"CTRubyAnnotationScaleToFit";

@interface _EdenCTRubyAnnotation : NSObject {
@public
    CTRubyAlignment _alignment;
    CTRubyOverhang _overhang;
    CGFloat _sizeFactor;
    CFStringRef _texts[kCTRubyPositionCount];
    CFDictionaryRef _attributes;
}
@end

@implementation _EdenCTRubyAnnotation
- (void)dealloc {
    for (unsigned i = 0; i < kCTRubyPositionCount; i++)
        if (_texts[i]) CFRelease(_texts[i]);
    if (_attributes) CFRelease(_attributes);
    [super dealloc];
}
@end

CFTypeID CTRubyAnnotationGetTypeID(void) { return (CFTypeID)_EdenCTRubyAnnotationTypeID; }

CTRubyAnnotationRef CTRubyAnnotationCreate(CTRubyAlignment alignment, CTRubyOverhang overhang,
    CGFloat sizeFactor, CFStringRef text[kCTRubyPositionCount]) {
    _EdenCTRubyAnnotation *ruby = [[_EdenCTRubyAnnotation alloc] init];
    ruby->_alignment = alignment;
    ruby->_overhang = overhang;
    ruby->_sizeFactor = sizeFactor;
    if (text) {
        for (unsigned i = 0; i < kCTRubyPositionCount; i++)
            if (text[i]) ruby->_texts[i] = CFStringCreateCopy(NULL, text[i]);
    }
    return (CTRubyAnnotationRef)ruby;
}

CTRubyAnnotationRef CTRubyAnnotationCreateWithAttributes(CTRubyAlignment alignment, CTRubyOverhang overhang,
    CTRubyPosition position, CFStringRef string, CFDictionaryRef attributes) {
    _EdenCTRubyAnnotation *ruby = [[_EdenCTRubyAnnotation alloc] init];
    ruby->_alignment = alignment;
    ruby->_overhang = overhang;
    ruby->_sizeFactor = 1.0;
    if (attributes) {
        ruby->_attributes = (CFDictionaryRef)CFRetain(attributes);
        CFTypeRef factor = CFDictionaryGetValue(attributes, kCTRubyAnnotationSizeFactorAttributeName);
        if (factor && CFGetTypeID(factor) == CFNumberGetTypeID()) {
            double value = 0;
            CFNumberGetValue((CFNumberRef)factor, kCFNumberDoubleType, &value);
            ruby->_sizeFactor = (CGFloat)value;
        }
    }
    if (string && position < kCTRubyPositionCount)
        ruby->_texts[position] = CFStringCreateCopy(NULL, string);
    return (CTRubyAnnotationRef)ruby;
}

CTRubyAnnotationRef CTRubyAnnotationCreateCopy(CTRubyAnnotationRef rubyAnnotation) {
    _EdenCTRubyAnnotation *src = (_EdenCTRubyAnnotation *)rubyAnnotation;
    if (src == NULL) return NULL;
    _EdenCTRubyAnnotation *copy = [[_EdenCTRubyAnnotation alloc] init];
    copy->_alignment = src->_alignment;
    copy->_overhang = src->_overhang;
    copy->_sizeFactor = src->_sizeFactor;
    for (unsigned i = 0; i < kCTRubyPositionCount; i++)
        if (src->_texts[i]) copy->_texts[i] = CFStringCreateCopy(NULL, src->_texts[i]);
    if (src->_attributes) copy->_attributes = (CFDictionaryRef)CFRetain(src->_attributes);
    return (CTRubyAnnotationRef)copy;
}

CTRubyAlignment CTRubyAnnotationGetAlignment(CTRubyAnnotationRef rubyAnnotation) {
    _EdenCTRubyAnnotation *ruby = (_EdenCTRubyAnnotation *)rubyAnnotation;
    return ruby ? ruby->_alignment : kCTRubyAlignmentInvalid;
}

CTRubyOverhang CTRubyAnnotationGetOverhang(CTRubyAnnotationRef rubyAnnotation) {
    _EdenCTRubyAnnotation *ruby = (_EdenCTRubyAnnotation *)rubyAnnotation;
    return ruby ? ruby->_overhang : kCTRubyOverhangInvalid;
}

CGFloat CTRubyAnnotationGetSizeFactor(CTRubyAnnotationRef rubyAnnotation) {
    _EdenCTRubyAnnotation *ruby = (_EdenCTRubyAnnotation *)rubyAnnotation;
    return ruby ? ruby->_sizeFactor : 0;
}

CFStringRef CTRubyAnnotationGetTextForPosition(CTRubyAnnotationRef rubyAnnotation, CTRubyPosition position) {
    _EdenCTRubyAnnotation *ruby = (_EdenCTRubyAnnotation *)rubyAnnotation;
    if (ruby == NULL || position >= kCTRubyPositionCount) return NULL;
    return ruby->_texts[position];
}

CFDictionaryRef _EdenCTRubyAnnotationGetAttributes(CTRubyAnnotationRef rubyAnnotation) {
    _EdenCTRubyAnnotation *ruby = (_EdenCTRubyAnnotation *)rubyAnnotation;
    return ruby ? ruby->_attributes : NULL;
}

BOOL _EdenCTRubyAnnotationIsRuby(CFTypeRef obj) {
    return obj != NULL && [(id)obj isKindOfClass:[_EdenCTRubyAnnotation class]];
}
