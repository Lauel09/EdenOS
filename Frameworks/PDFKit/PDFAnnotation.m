// SPDX-License-Identifier: MPL-2.0
//
// PDFAnnotation.m — PDF page annotations (Link, Highlight, Text, FreeText, Widget, etc.)
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"

@implementation PDFAnnotation {
    NSMutableDictionary *_properties;
    BOOL _isFromPDFium;
    PDFDestination *_destination;
    NSURL *_URL;
}

+ (NSString *)_normalizedTypeString:(NSString *)rawType {
    if (!rawType) return @"";
    if ([rawType hasPrefix:@"/"]) {
        return [rawType substringFromIndex:1];
    }
    return rawType;
}

- (instancetype)init {
    return [self initWithBounds:NSZeroRect forType:PDFAnnotationSubtypeText withProperties:nil];
}

- (instancetype)initWithBounds:(PDFRect)bounds
                       forType:(PDFAnnotationSubtype)annotationType
                withProperties:(NSDictionary *)properties {
    self = [super init];
    if (self) {
        _bounds = bounds;
        _type = [[PDFAnnotation _normalizedTypeString:annotationType] copy];
        _shouldDisplay = YES;
        _shouldPrint = YES;
        _properties = properties ? [properties mutableCopy] : [[NSMutableDictionary alloc] init];

        if (properties[PDFAnnotationKeyColor]) {
            _color = properties[PDFAnnotationKeyColor];
        } else if ([_type isEqualToString:@"Highlight"]) {
            _color = [NSColor colorWithCalibratedRed:1.0 green:0.92 blue:0.32 alpha:0.45];
        } else if ([_type isEqualToString:@"Underline"] || [_type isEqualToString:@"StrikeOut"]) {
            _color = [NSColor colorWithCalibratedRed:0.12 green:0.48 blue:0.39 alpha:0.85];
        } else if ([_type isEqualToString:@"Link"]) {
            _color = [NSColor clearColor];
        } else {
            _color = [NSColor colorWithCalibratedRed:0.98 green:0.86 blue:0.36 alpha:0.85];
        }

        if ([properties[PDFAnnotationKeyContents] isKindOfClass:[NSString class]]) {
            _contents = [properties[PDFAnnotationKeyContents] copy];
        }
        if ([properties[PDFAnnotationKeyAction] isKindOfClass:[PDFAction class]]) {
            _action = properties[PDFAnnotationKeyAction];
        }
        if ([properties[PDFAnnotationKeyDestination] isKindOfClass:[PDFDestination class]]) {
            _destination = properties[PDFAnnotationKeyDestination];
        }
    }
    return self;
}

- (BOOL)_isFromPDFium {
    return _isFromPDFium;
}

- (void)set_isFromPDFium:(BOOL)val {
    _isFromPDFium = val;
}

- (void)setType:(NSString *)type {
    _type = [[PDFAnnotation _normalizedTypeString:type] copy];
}

- (PDFDestination *)destination {
    if (_destination) return _destination;
    if ([_action isKindOfClass:[PDFActionGoTo class]]) {
        return ((PDFActionGoTo *)_action).destination;
    }
    return nil;
}

- (void)setDestination:(PDFDestination *)destination {
    _destination = destination;
    if (destination) {
        _action = [[PDFActionGoTo alloc] initWithDestination:destination];
    }
}

- (NSURL *)URL {
    if (_URL) return _URL;
    if ([_action isKindOfClass:[PDFActionURL class]]) {
        return ((PDFActionURL *)_action).URL;
    }
    return nil;
}

- (void)setURL:(NSURL *)URL {
    _URL = [URL copy];
    if (URL) {
        _action = [[PDFActionURL alloc] initWithURL:URL];
    }
}

- (BOOL)hasAppearanceStream {
    return _isFromPDFium;
}

- (BOOL)setValue:(id)value forAnnotationKey:(PDFAnnotationKey)key {
    if (!key || !value) return NO;
    _properties[key] = value;
    if ([key isEqualToString:PDFAnnotationKeyColor] && [value isKindOfClass:[NSColor class]]) {
        _color = value;
    } else if ([key isEqualToString:PDFAnnotationKeyContents] && [value isKindOfClass:[NSString class]]) {
        _contents = [value copy];
    } else if ([key isEqualToString:PDFAnnotationKeyAction] && [value isKindOfClass:[PDFAction class]]) {
        _action = value;
    } else if ([key isEqualToString:PDFAnnotationKeyDestination] && [value isKindOfClass:[PDFDestination class]]) {
        _destination = value;
    }
    return YES;
}

- (id)valueForAnnotationKey:(PDFAnnotationKey)key {
    if (!key) return nil;
    if ([key isEqualToString:PDFAnnotationKeySubtype]) return _type;
    if ([key isEqualToString:PDFAnnotationKeyContents]) return _contents;
    if ([key isEqualToString:PDFAnnotationKeyColor]) return _color;
    if ([key isEqualToString:PDFAnnotationKeyAction]) return _action;
    if ([key isEqualToString:PDFAnnotationKeyDestination]) return self.destination;
    return _properties[key];
}

- (void)removeValueForAnnotationKey:(PDFAnnotationKey)key {
    if (!key) return;
    [_properties removeObjectForKey:key];
}

- (void)drawWithBox:(PDFDisplayBox)box inContext:(CGContextRef)context {
    (void)box;
    if (!context || !_shouldDisplay) return;
    if (CGRectIsEmpty(_bounds)) return;

    CGContextSaveGState(context);
    NSColor *c = _color ?: [NSColor colorWithCalibratedRed:1.0 green:0.92 blue:0.32 alpha:0.40];
    CGFloat r = 1.0, g = 0.92, b = 0.32, a = 0.40;
    NSColor *rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (rgb) {
        [rgb getRed:&r green:&g blue:&b alpha:&a];
    }

    if ([_type isEqualToString:@"Highlight"]) {
        CGContextSetRGBFillColor(context, r, g, b, (a > 0.01 && a < 0.99) ? a : 0.38);
        CGContextFillRect(context, _bounds);
    } else if ([_type isEqualToString:@"Underline"]) {
        CGContextSetRGBStrokeColor(context, r, g, b, (a > 0.01) ? a : 0.85);
        CGContextSetLineWidth(context, 1.5);
        CGContextMoveToPoint(context, CGRectGetMinX(_bounds), CGRectGetMinY(_bounds) + 1.0);
        CGContextAddLineToPoint(context, CGRectGetMaxX(_bounds), CGRectGetMinY(_bounds) + 1.0);
        CGContextStrokePath(context);
    } else if ([_type isEqualToString:@"StrikeOut"]) {
        CGContextSetRGBStrokeColor(context, r, g, b, (a > 0.01) ? a : 0.85);
        CGContextSetLineWidth(context, 1.5);
        CGFloat midY = CGRectGetMidY(_bounds);
        CGContextMoveToPoint(context, CGRectGetMinX(_bounds), midY);
        CGContextAddLineToPoint(context, CGRectGetMaxX(_bounds), midY);
        CGContextStrokePath(context);
    } else if ([_type isEqualToString:@"Square"] || [_type isEqualToString:@"FreeText"] || [_type isEqualToString:@"Text"]) {
        CGContextSetRGBFillColor(context, r, g, b, (a > 0.01 && a < 0.99) ? a : 0.25);
        CGContextFillRect(context, _bounds);
        CGContextSetRGBStrokeColor(context, r, g, b, 0.85);
        CGContextSetLineWidth(context, 1.0);
        CGContextStrokeRect(context, _bounds);
    } else if ([_type isEqualToString:@"Circle"]) {
        CGContextSetRGBStrokeColor(context, r, g, b, 0.85);
        CGContextSetLineWidth(context, 1.5);
        CGContextStrokeEllipseInRect(context, _bounds);
    }
    CGContextRestoreGState(context);
}

- (id)copyWithZone:(NSZone *)zone {
    PDFAnnotation *copy = [[PDFAnnotation allocWithZone:zone] initWithBounds:_bounds
                                                                     forType:_type ?: @"Text"
                                                              withProperties:_properties];
    copy.shouldDisplay = _shouldDisplay;
    copy.shouldPrint = _shouldPrint;
    copy.modificationDate = [_modificationDate copyWithZone:zone];
    copy.userName = [_userName copyWithZone:zone];
    copy.contents = [_contents copyWithZone:zone];
    copy.color = [_color copyWithZone:zone];
    copy.action = [_action copyWithZone:zone];
    copy.destination = [_destination copyWithZone:zone];
    copy.URL = [_URL copyWithZone:zone];
    return copy;
}

@end
