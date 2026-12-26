/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextContentManager implementation. */
#import "NSTextContentManager.h"
#import "NSTextLayoutManager.h"

@interface NSTextContentManagerLocation : NSObject <NSTextLocation> {
    NSInteger _value;
}
- (instancetype)initWithValue:(NSInteger)value;
@property (readonly) NSInteger value;
@end

@implementation NSTextContentManagerLocation
- (instancetype)initWithValue:(NSInteger)value {
    self = [super init];
    if (self != nil)
        _value = value;
    return self;
}
- (NSInteger)value {
    return _value;
}
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    NSInteger other = [(NSTextContentManagerLocation *)location value];
    if (_value < other)
        return NSOrderedAscending;
    if (_value > other)
        return NSOrderedDescending;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSTextContentManagerLocation class]])
        return NO;
    return _value == [(NSTextContentManagerLocation *)object value];
}
- (NSUInteger)hash {
    return (NSUInteger)_value;
}
- (NSString *)description {
    return [NSString stringWithFormat:@"%ld", (long)_value];
}
@end

@implementation NSTextContentManager {
    id<NSTextContentManagerDelegate> _delegate;
    NSMutableArray *_textLayoutManagers;
    NSTextLayoutManager *_primaryTextLayoutManager;
    NSTextRange *_documentRange;
    BOOL _hasEditingTransaction;
    BOOL _automaticallySynchronizesTextLayoutManagers;
    BOOL _automaticallySynchronizesToBackingStore;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _textLayoutManagers = [[NSMutableArray alloc] init];
        _automaticallySynchronizesTextLayoutManagers = YES;
        _automaticallySynchronizesToBackingStore = NO;
    }
    return self;
}

- (void)dealloc {
    [_textLayoutManagers release];
    [_documentRange release];
    [super dealloc];
}

- (id<NSTextContentManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSTextContentManagerDelegate>)delegate {
    _delegate = delegate;
}

- (NSArray *)textLayoutManagers {
    return [[_textLayoutManagers copy] autorelease];
}

- (NSTextLayoutManager *)primaryTextLayoutManager {
    return _primaryTextLayoutManager;
}

- (void)setPrimaryTextLayoutManager:(NSTextLayoutManager *)manager {
    /* Host only accepts a manager already present in textLayoutManagers. */
    if (manager != nil && ![_textLayoutManagers containsObject:manager])
        _primaryTextLayoutManager = nil;
    else
        _primaryTextLayoutManager = manager;
}

- (BOOL)hasEditingTransaction {
    return _hasEditingTransaction;
}

- (BOOL)automaticallySynchronizesTextLayoutManagers {
    return _automaticallySynchronizesTextLayoutManagers;
}

- (void)setAutomaticallySynchronizesTextLayoutManagers:(BOOL)flag {
    _automaticallySynchronizesTextLayoutManagers = flag;
}

- (BOOL)automaticallySynchronizesToBackingStore {
    return _automaticallySynchronizesToBackingStore;
}

- (void)setAutomaticallySynchronizesToBackingStore:(BOOL)flag {
    _automaticallySynchronizesToBackingStore = flag;
}

- (NSTextRange *)documentRange {
    if (_documentRange == nil) {
        NSTextContentManagerLocation *start =
            [[NSTextContentManagerLocation alloc] initWithValue:0];
        NSTextContentManagerLocation *end =
            [[NSTextContentManagerLocation alloc] initWithValue:NSIntegerMax];
        _documentRange = [[NSTextRange alloc] initWithLocation:start endLocation:end];
        [start release];
        [end release];
    }
    return _documentRange;
}

- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (textLayoutManager == nil)
        return;
    [_textLayoutManagers addObject:textLayoutManager];
    [textLayoutManager setTextContentManager:self];
}

- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (textLayoutManager == nil)
        return;
    while ([_textLayoutManagers containsObject:textLayoutManager])
        [_textLayoutManagers removeObjectIdenticalTo:textLayoutManager];
    if ([textLayoutManager textContentManager] == self)
        [textLayoutManager setTextContentManager:nil];
    if (_primaryTextLayoutManager == textLayoutManager)
        _primaryTextLayoutManager = nil;
}

- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction {
    BOOL previous = _hasEditingTransaction;
    _hasEditingTransaction = YES;
    @try {
        if (transaction != nil)
            transaction();
    } @finally {
        _hasEditingTransaction = previous;
    }
}

- (NSArray *)textElementsForRange:(NSTextRange *)range {
    (void)range;
    return [NSArray array];
}

@end
