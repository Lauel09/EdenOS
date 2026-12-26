/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSUserInterfaceCompressionOptions implementation. */
#import "NSUserInterfaceCompressionOptions.h"

static NSString *const kEdenCompressionBreakEqualWidths =
    @"NSUserInterfaceCompressionOptionsBreakEqualWidthsIdentifier";
static NSString *const kEdenCompressionHideImages =
    @"NSUserInterfaceCompressionOptionsHideImagesIdentifier";
static NSString *const kEdenCompressionHideText =
    @"NSUserInterfaceCompressionOptionsHideTextIdentifier";
static NSString *const kEdenCompressionReduceMetrics =
    @"NSUserInterfaceCompressionOptionsReduceMetricsIdentifier";

@implementation NSUserInterfaceCompressionOptions

- (instancetype)initWithIdentifierSet:(NSSet *)set {
    self = [super init];
    if (self != nil)
        _identifiers = [set copy] ?: [[NSSet alloc] init];
    return self;
}

- (instancetype)init {
    return [self initWithIdentifierSet:[NSSet set]];
}

- (instancetype)initWithIdentifier:(NSString *)identifier {
    NSSet *set = identifier != nil ? [NSSet setWithObject:identifier] : [NSSet set];
    return [self initWithIdentifierSet:set];
}

- (instancetype)initWithIdentifiers:(NSArray<NSString *> *)identifiers {
    NSSet *set = identifiers != nil ? [NSSet setWithArray:identifiers] : [NSSet set];
    return [self initWithIdentifierSet:set];
}

- (void)dealloc {
    [_identifiers release];
    [super dealloc];
}

+ (NSUserInterfaceCompressionOptions *)breakEqualWidthsOption {
    return [[[self alloc] initWithIdentifier:kEdenCompressionBreakEqualWidths] autorelease];
}

+ (NSUserInterfaceCompressionOptions *)hideImagesOption {
    return [[[self alloc] initWithIdentifier:kEdenCompressionHideImages] autorelease];
}

+ (NSUserInterfaceCompressionOptions *)hideTextOption {
    return [[[self alloc] initWithIdentifier:kEdenCompressionHideText] autorelease];
}

+ (NSUserInterfaceCompressionOptions *)reduceMetricsOption {
    return [[[self alloc] initWithIdentifier:kEdenCompressionReduceMetrics] autorelease];
}

+ (NSUserInterfaceCompressionOptions *)standardOptions {
    NSArray *ids = [NSArray arrayWithObjects:kEdenCompressionBreakEqualWidths,
                                             kEdenCompressionHideImages,
                                             kEdenCompressionHideText,
                                             kEdenCompressionReduceMetrics, nil];
    return [[[self alloc] initWithIdentifiers:ids] autorelease];
}

- (BOOL)isEmpty {
    return [_identifiers count] == 0;
}

- (BOOL)containsOptions:(NSUserInterfaceCompressionOptions *)options {
    if (options == nil)
        return YES;
    return [options->_identifiers isSubsetOfSet:_identifiers];
}

- (BOOL)intersectsOptions:(NSUserInterfaceCompressionOptions *)options {
    if (options == nil)
        return NO;
    return [_identifiers intersectsSet:options->_identifiers];
}

- (NSUserInterfaceCompressionOptions *)optionsByAddingOptions:
    (NSUserInterfaceCompressionOptions *)options {
    NSMutableSet *merged = [[_identifiers mutableCopy] autorelease];
    if (options != nil)
        [merged unionSet:options->_identifiers];
    return [[[NSUserInterfaceCompressionOptions alloc] initWithIdentifierSet:merged] autorelease];
}

- (NSUserInterfaceCompressionOptions *)optionsByRemovingOptions:
    (NSUserInterfaceCompressionOptions *)options {
    NSMutableSet *remaining = [[_identifiers mutableCopy] autorelease];
    if (options != nil)
        [remaining minusSet:options->_identifiers];
    return [[[NSUserInterfaceCompressionOptions alloc] initWithIdentifierSet:remaining] autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [[NSUserInterfaceCompressionOptions alloc] initWithIdentifierSet:_identifiers];
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSUserInterfaceCompressionOptions class]])
        return NO;
    NSUserInterfaceCompressionOptions *other = (NSUserInterfaceCompressionOptions *)object;
    return [_identifiers isEqualToSet:other->_identifiers];
}

- (NSUInteger)hash {
    return [_identifiers hash];
}

@end
