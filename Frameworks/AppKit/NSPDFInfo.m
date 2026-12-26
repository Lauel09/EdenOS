/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPDFInfo implementation. */
#import "NSPDFInfo.h"

@implementation NSPDFInfo {
    NSURL *_URL;
    NSArray *_tagNames;
    NSPaperOrientation _orientation;
    CGSize _paperSize;
    NSMutableDictionary *_attributes;
    BOOL _fileExtensionHidden;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _tagNames = [[NSArray alloc] init];
        _orientation = NSPaperOrientationPortrait;
        _paperSize = CGSizeMake(595.0, 842.0);
        _attributes = [[NSMutableDictionary alloc] init];
        _fileExtensionHidden = YES;
    }
    return self;
}

- (void)dealloc {
    [_URL release];
    [_tagNames release];
    [_attributes release];
    [super dealloc];
}

- (NSURL *)URL {
    return _URL;
}

- (void)setURL:(NSURL *)URL {
    if (_URL != URL) {
        [_URL release];
        _URL = [URL copy];
    }
}

- (BOOL)isFileExtensionHidden {
    return _fileExtensionHidden;
}

- (void)setFileExtensionHidden:(BOOL)fileExtensionHidden {
    _fileExtensionHidden = fileExtensionHidden ? YES : NO;
}

- (NSArray<NSString *> *)tagNames {
    return _tagNames;
}

- (void)setTagNames:(NSArray<NSString *> *)tagNames {
    NSArray *copy = [tagNames copy] ?: [[NSArray alloc] init];
    [_tagNames release];
    _tagNames = copy;
}

- (NSPaperOrientation)orientation {
    return _orientation;
}

- (void)setOrientation:(NSPaperOrientation)orientation {
    _orientation = orientation;
}

- (CGSize)paperSize {
    return _paperSize;
}

- (void)setPaperSize:(CGSize)paperSize {
    _paperSize = paperSize;
}

- (NSMutableDictionary *)attributes {
    return _attributes;
}

- (id)copyWithZone:(NSZone *)zone {
    NSPDFInfo *copy = [[[self class] alloc] init];
    copy->_URL = [_URL copy];
    [copy->_tagNames release];
    copy->_tagNames = [_tagNames copy];
    copy->_orientation = _orientation;
    copy->_paperSize = _paperSize;
    copy->_fileExtensionHidden = _fileExtensionHidden;
    [copy->_attributes release];
    copy->_attributes = [_attributes mutableCopy];
    return copy;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_URL forKey:@"URL"];
    [coder encodeObject:_tagNames forKey:@"tagNames"];
    [coder encodeInteger:_orientation forKey:@"orientation"];
    [coder encodeDouble:_paperSize.width forKey:@"paperSize.width"];
    [coder encodeDouble:_paperSize.height forKey:@"paperSize.height"];
    [coder encodeBool:_fileExtensionHidden forKey:@"fileExtensionHidden"];
    [coder encodeObject:_attributes forKey:@"attributes"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        _URL = [[coder decodeObjectForKey:@"URL"] copy];
        NSArray *tagNames = [coder decodeObjectForKey:@"tagNames"];
        _tagNames = tagNames != nil ? [tagNames copy] : [[NSArray alloc] init];
        _orientation = [coder decodeIntegerForKey:@"orientation"];
        _paperSize = CGSizeMake([coder decodeDoubleForKey:@"paperSize.width"],
                                [coder decodeDoubleForKey:@"paperSize.height"]);
        _fileExtensionHidden = [coder decodeBoolForKey:@"fileExtensionHidden"];
        NSDictionary *attributes = [coder decodeObjectForKey:@"attributes"];
        _attributes = attributes != nil ? [attributes mutableCopy]
                                        : [[NSMutableDictionary alloc] init];
    }
    return self;
}

@end
