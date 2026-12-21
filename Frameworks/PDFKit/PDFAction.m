// SPDX-License-Identifier: MPL-2.0
//
// PDFAction.m — PDFAction, PDFActionGoTo, PDFActionURL, PDFActionNamed
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"

@implementation PDFAction

- (NSString *)type {
    return @"";
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] init];
}

@end

@implementation PDFActionGoTo

- (instancetype)init {
    return [self initWithDestination:[[PDFDestination alloc] init]];
}

- (instancetype)initWithDestination:(PDFDestination *)destination {
    self = [super init];
    if (self) {
        _destination = destination;
    }
    return self;
}

- (NSString *)type {
    return @"GoTo";
}

- (id)copyWithZone:(NSZone *)zone {
    return [[PDFActionGoTo allocWithZone:zone] initWithDestination:[_destination copyWithZone:zone]];
}

@end

@implementation PDFActionURL

- (instancetype)init {
    return [self initWithURL:[NSURL URLWithString:@"about:blank"]];
}

- (instancetype)initWithURL:(NSURL *)url {
    self = [super init];
    if (self) {
        _URL = [url copy];
    }
    return self;
}

- (NSString *)type {
    return @"URI";
}

- (id)copyWithZone:(NSZone *)zone {
    return [[PDFActionURL allocWithZone:zone] initWithURL:[_URL copyWithZone:zone]];
}

@end

@implementation PDFActionNamed

- (instancetype)init {
    return [self initWithName:kPDFActionNamedNone];
}

- (instancetype)initWithName:(PDFActionNamedName)name {
    self = [super init];
    if (self) {
        _name = name;
    }
    return self;
}

- (NSString *)type {
    return @"Named";
}

- (id)copyWithZone:(NSZone *)zone {
    return [[PDFActionNamed allocWithZone:zone] initWithName:_name];
}

@end
