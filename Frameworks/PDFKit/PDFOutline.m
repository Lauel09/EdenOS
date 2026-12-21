// SPDX-License-Identifier: MPL-2.0
//
// PDFOutline.m — Document outline / bookmark tree node
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"

@implementation PDFOutline {
    __weak PDFDocument *_document;
    __weak PDFOutline *_parent;
    NSMutableArray<PDFOutline *> *_children;
    NSString *_label;
    BOOL _isOpen;
    PDFDestination *_destination;
    PDFAction *_action;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _children = [[NSMutableArray alloc] init];
        _isOpen = YES;
    }
    return self;
}

- (instancetype)_initWithDocument:(PDFDocument *)document
                           parent:(PDFOutline *)parent
                            label:(NSString *)label
                           isOpen:(BOOL)isOpen {
    self = [self init];
    if (self) {
        _document = document;
        _parent = parent;
        _label = [label copy];
        _isOpen = isOpen;
    }
    return self;
}

- (PDFDocument *)document {
    return _document;
}

- (PDFOutline *)parent {
    return _parent;
}

- (NSUInteger)numberOfChildren {
    return _children.count;
}

- (NSUInteger)index {
    PDFOutline *p = _parent;
    if (!p) return 0;
    NSUInteger idx = [p->_children indexOfObjectIdenticalTo:self];
    return (idx == NSNotFound) ? 0 : idx;
}

- (PDFOutline *)childAtIndex:(NSUInteger)index {
    if (index >= _children.count) return nil;
    return _children[index];
}

- (void)insertChild:(PDFOutline *)child atIndex:(NSUInteger)index {
    if (!child) return;
    [child removeFromParent];
    child->_parent = self;
    child->_document = _document;
    if (index > _children.count) index = _children.count;
    [_children insertObject:child atIndex:index];
}

- (void)removeFromParent {
    PDFOutline *p = _parent;
    if (p) {
        [p->_children removeObjectIdenticalTo:self];
        _parent = nil;
    }
}

- (NSString *)label {
    return _label;
}

- (void)setLabel:(NSString *)label {
    _label = [label copy];
}

- (BOOL)isOpen {
    return _isOpen;
}

- (void)setIsOpen:(BOOL)isOpen {
    _isOpen = isOpen;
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

- (PDFAction *)action {
    return _action;
}

- (void)setAction:(PDFAction *)action {
    _action = action;
    if ([action isKindOfClass:[PDFActionGoTo class]]) {
        _destination = ((PDFActionGoTo *)action).destination;
    }
}

@end
