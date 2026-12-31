// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 ravynOS contributors
//
// NSAppleEventDescriptor: object wrapper around an AEDesc.
//
// The AE.framework C API is not implemented in ravynOS yet, so this class
// owns its descriptors itself: data handles are malloc'd blocks with a size
// header, and list/record/event contents are packed into the handle in a
// self-describing format so -data and initWithDescriptorType:data: round-trip.
// An AEDesc created outside this class (initWithAEDescNoCopy:) is accepted,
// but its handle size can only be recovered for handles this class allocated;
// see Docs/compat/F47.md.

#import <Foundation/NSAppleEventDescriptor.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSException.h>
#import <Foundation/NSRaise.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <signal.h>

/* ---- data handle ------------------------------------------------------ */

typedef struct {
    size_t size;
} F47HandleHeader;

static AEDataStorage F47HandleCreate(const void *bytes, size_t length)
{
    AEDataStorage handle = malloc(sizeof(char *));
    F47HandleHeader *header = malloc(sizeof(F47HandleHeader) + length);

    header->size = length;
    if (length > 0 && bytes != NULL)
        memcpy(header + 1, bytes, length);
    *handle = (char *)(header + 1);
    return handle;
}

static size_t F47HandleSize(AEDataStorage handle)
{
    if (handle == NULL || *handle == NULL)
        return 0;
    return ((F47HandleHeader *)*handle - 1)->size;
}

static void F47HandleFree(AEDataStorage handle)
{
    if (handle == NULL)
        return;
    if (*handle != NULL)
        free((F47HandleHeader *)*handle - 1);
    free(handle);
}

/* ---- packing ---------------------------------------------------------- */

#define F47_LIST_MAGIC 0x37344c53  /* "SL47" */
#define F47_RECORD_MAGIC 0x37345253 /* "SR47" */
#define F47_EVENT_MAGIC 0x37344553  /* "SE47" */

@interface F47AEItem : NSObject {
  @public
    AEKeyword _keyword;
    DescType _type;
    NSData *_data;
}
@end

@implementation F47AEItem
- (id)initWithKeyword:(AEKeyword)keyword type:(DescType)type data:(NSData *)data
{
    if ((self = [super init])) {
        _keyword = keyword;
        _type = type;
        _data = [data retain];
    }
    return self;
}
- (void)dealloc
{
    [_data release];
    [super dealloc];
}
@end

static void F47PutU32(uint8_t **cursor, uint32_t value)
{
    memcpy(*cursor, &value, 4);
    *cursor += 4;
}

static uint32_t F47GetU32(const uint8_t **cursor, const uint8_t *end)
{
    uint32_t value = 0;

    if (*cursor + 4 <= end) {
        memcpy(&value, *cursor, 4);
        *cursor += 4;
    } else {
        *cursor = end;
    }
    return value;
}

static NSMutableArray *F47UnpackEntries(const uint8_t **cursor, const uint8_t *end, uint32_t count)
{
    NSMutableArray *items = [NSMutableArray array];

    for (uint32_t i = 0; i < count; i++) {
        AEKeyword keyword = F47GetU32(cursor, end);
        DescType type = F47GetU32(cursor, end);
        uint32_t size = F47GetU32(cursor, end);

        if (*cursor + size > end)
            break;
        NSData *data = [NSData dataWithBytes:*cursor length:size];
        *cursor += size;
        [items addObject:[[[F47AEItem alloc] initWithKeyword:keyword type:type data:data] autorelease]];
    }
    return items;
}

static uint32_t F47PackedEntriesSize(NSArray *items)
{
    uint32_t total = 0;

    for (F47AEItem *item in items)
        total += 12 + (uint32_t)[item->_data length];
    return total;
}

static void F47PackEntries(uint8_t **cursor, NSArray *items)
{
    for (F47AEItem *item in items) {
        F47PutU32(cursor, item->_keyword);
        F47PutU32(cursor, item->_type);
        F47PutU32(cursor, (uint32_t)[item->_data length]);
        if ([item->_data length] > 0) {
            memcpy(*cursor, [item->_data bytes], [item->_data length]);
            *cursor += [item->_data length];
        }
    }
}

/* ---- small helpers ---------------------------------------------------- */

static NSString *F47Code4(OSType code)
{
    unsigned char b[4] = {(unsigned char)(code >> 24), (unsigned char)(code >> 16),
                         (unsigned char)(code >> 8), (unsigned char)code};

    return [NSString stringWithFormat:@"%c%c%c%c", b[0], b[1], b[2], b[3]];
}

static OSType F47RawU32(NSData *data)
{
    uint32_t value = 0;
    NSUInteger length = [data length];

    if (length > 4)
        length = 4;
    if (length > 0)
        memcpy(&value, [data bytes], length);
    return value;
}

static SInt64 F47ReadSInt64(NSData *data)
{
    SInt64 value = 0;

    memcpy(&value, [data bytes], [data length] < 8 ? [data length] : 8);
    return value;
}

static NSString *F47StringFromUTF16(NSData *data)
{
    NSUInteger count = [data length] / 2;
    unichar *chars = malloc(count * sizeof(unichar));

    memcpy(chars, [data bytes], count * sizeof(unichar));
    NSString *string = [[[NSString alloc] initWithCharacters:chars length:count] autorelease];
    free(chars);
    return string;
}

static NSData *F47UTF16FromString(NSString *string)
{
    NSUInteger length = [string length];

    if (length == 0)
        return [NSData data];
    unichar *chars = malloc(length * sizeof(unichar));
    [string getCharacters:chars];
    NSData *data = [NSData dataWithBytes:chars length:length * sizeof(unichar)];
    free(chars);
    return data;
}

/* The host's -description formats strings with a default C string encoding
 * of MacRoman over their UTF-8 bytes; reproduce that byte-for-byte. */
static NSString *F47Display(NSString *string)
{
    if (string == nil)
        return nil;
    NSData *utf8 = [string dataUsingEncoding:NSUTF8StringEncoding];
    const char *bytes = [utf8 bytes];
    NSUInteger length = 0;
    while (length < [utf8 length] && bytes[length] != 0)
        length++;
    return [[[NSString alloc] initWithBytes:bytes length:length
                                  encoding:NSMacOSRomanStringEncoding] autorelease];
}

static NSString *F47HexUpper(NSData *data)
{
    const unsigned char *bytes = [data bytes];
    NSMutableString *string = [NSMutableString string];

    for (NSUInteger i = 0; i < [data length]; i++)
        [string appendFormat:@"%02X", bytes[i]];
    return string;
}

/* LongDateTime is seconds since 1904-01-01; NSDate counts from 2001-01-01. */
#define F47_LONG_DATE_TIME_OFFSET 0xB675C658LL

/* Text-to-number coercions only succeed when the whole text is a number. */
static BOOL F47TextToLong(NSData *data, SInt32 *result)
{
    char *buffer = malloc([data length] + 1);
    char *end = NULL;
    long value;

    memcpy(buffer, [data bytes], [data length]);
    buffer[[data length]] = 0;
    value = strtol(buffer, &end, 10);
    while (end != NULL && (*end == ' ' || *end == '\t' || *end == '\n'))
        end++;
    BOOL ok = end != NULL && end != buffer && *end == 0;
    if (ok)
        *result = (SInt32)value;
    free(buffer);
    return ok;
}

static BOOL F47TextToDouble(NSData *data, double *result)
{
    char *buffer = malloc([data length] + 1);
    char *end = NULL;
    double value;

    memcpy(buffer, [data bytes], [data length]);
    buffer[[data length]] = 0;
    value = strtod(buffer, &end);
    while (end != NULL && (*end == ' ' || *end == '\t' || *end == '\n'))
        end++;
    BOOL ok = end != NULL && end != buffer && *end == 0;
    if (ok)
        *result = value;
    free(buffer);
    return ok;
}

@interface NSAppleEventDescriptor (F47Private)
- (NSString *)bodyDescription;
@end

@implementation NSAppleEventDescriptor

+ (NSAppleEventDescriptor *)nullDescriptor
{
    return [[[self alloc] initWithDescriptorType:'null' bytes:NULL length:0] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithDescriptorType:(DescType)descriptorType bytes:(const void *)bytes length:(NSUInteger)byteCount
{
    return [[[self alloc] initWithDescriptorType:descriptorType bytes:bytes length:byteCount] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithDescriptorType:(DescType)descriptorType data:(NSData *)data
{
    return [[[self alloc] initWithDescriptorType:descriptorType data:data] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithBoolean:(Boolean)boolean
{
    unsigned char value = boolean ? 1 : 0;

    return [[[self alloc] initWithDescriptorType:'bool' bytes:&value length:1] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithEnumCode:(OSType)enumerator
{
    return [[[self alloc] initWithDescriptorType:'enum' bytes:&enumerator length:4] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithInt32:(SInt32)signedInt
{
    return [[[self alloc] initWithDescriptorType:'long' bytes:&signedInt length:4] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithDouble:(double)doubleValue
{
    return [[[self alloc] initWithDescriptorType:'doub' bytes:&doubleValue length:8] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithTypeCode:(OSType)typeCode
{
    return [[[self alloc] initWithDescriptorType:'type' bytes:&typeCode length:4] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithString:(NSString *)string
{
    return [[[self alloc] initWithDescriptorType:'utxt' data:F47UTF16FromString(string)] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithDate:(NSDate *)date
{
    SInt64 value = (SInt64)llround([date timeIntervalSinceReferenceDate]) + F47_LONG_DATE_TIME_OFFSET;

    return [[[self alloc] initWithDescriptorType:'ldt ' bytes:&value length:8] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithFileURL:(NSURL *)fileURL
{
    NSData *data = [[fileURL absoluteString] dataUsingEncoding:NSUTF8StringEncoding];

    return [[[self alloc] initWithDescriptorType:'furl' data:data] autorelease];
}

+ (NSAppleEventDescriptor *)appleEventWithEventClass:(AEEventClass)eventClass eventID:(AEEventID)eventID targetDescriptor:(NSAppleEventDescriptor *)targetDescriptor returnID:(AEReturnID)returnID transactionID:(AETransactionID)transactionID
{
    return [[[self alloc] initWithEventClass:eventClass eventID:eventID targetDescriptor:targetDescriptor returnID:returnID transactionID:transactionID] autorelease];
}

+ (NSAppleEventDescriptor *)listDescriptor
{
    return [[[self alloc] initListDescriptor] autorelease];
}

+ (NSAppleEventDescriptor *)recordDescriptor
{
    return [[[self alloc] initRecordDescriptor] autorelease];
}

+ (NSAppleEventDescriptor *)currentProcessDescriptor
{
    SInt32 psn[2];

    psn[0] = 0;
    psn[1] = (SInt32)getpid();
    return [[[self alloc] initWithDescriptorType:'psn ' bytes:psn length:8] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithProcessIdentifier:(pid_t)processIdentifier
{
    SInt32 pid = (SInt32)processIdentifier;

    return [[[self alloc] initWithDescriptorType:'kpid' bytes:&pid length:4] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithBundleIdentifier:(NSString *)bundleIdentifier
{
    return [[[self alloc] initWithDescriptorType:'bund' data:[bundleIdentifier dataUsingEncoding:NSUTF8StringEncoding]] autorelease];
}

+ (NSAppleEventDescriptor *)descriptorWithApplicationURL:(NSURL *)applicationURL
{
    return [[[self alloc] initWithDescriptorType:'aprl' data:[[applicationURL absoluteString] dataUsingEncoding:NSUTF8StringEncoding]] autorelease];
}

/* ---- initialization --------------------------------------------------- */

- (instancetype)initWithAEDescNoCopy:(const AEDesc *)aeDesc
{
    self = [self _initWithAEDescNoCopyNoOwn:aeDesc];
    if (self)
        _ownsHandle = YES;
    return self;
}

- (instancetype)_initWithAEDescNoCopyNoOwn:(const AEDesc *)aeDesc
{
    if ((self = [super init])) {
        if (aeDesc != NULL) {
            _desc = *aeDesc;
            _hasValidDesc = YES;
        }
    }
    return self;
}

- (instancetype)initWithDescriptorType:(DescType)descriptorType bytes:(const void *)bytes length:(NSUInteger)byteCount
{
    if ((self = [super init])) {
        _desc.descriptorType = descriptorType;
        _desc.dataHandle = F47HandleCreate(bytes, byteCount);
        _hasValidDesc = YES;
        _ownsHandle = YES;
    }
    return self;
}

- (instancetype)initWithDescriptorType:(DescType)descriptorType data:(NSData *)data
{
    return [self initWithDescriptorType:descriptorType bytes:[data bytes] length:[data length]];
}

- (instancetype)initWithEventClass:(AEEventClass)eventClass eventID:(AEEventID)eventID targetDescriptor:(NSAppleEventDescriptor *)targetDescriptor returnID:(AEReturnID)returnID transactionID:(AETransactionID)transactionID
{
    if ((self = [self initRecordDescriptor])) {
        _desc.descriptorType = 'aevt';

        NSAppleEventDescriptor *evcl = [NSAppleEventDescriptor descriptorWithDescriptorType:'type' bytes:&eventClass length:4];
        NSAppleEventDescriptor *evid = [NSAppleEventDescriptor descriptorWithDescriptorType:'type' bytes:&eventID length:4];
        NSAppleEventDescriptor *rcid = [NSAppleEventDescriptor descriptorWithDescriptorType:'shor' bytes:&returnID length:2];
        NSAppleEventDescriptor *tran = [NSAppleEventDescriptor descriptorWithDescriptorType:'long' bytes:&transactionID length:4];

        [self setAttributeDescriptor:evcl forKeyword:'evcl'];
        [self setAttributeDescriptor:evid forKeyword:'evid'];
        [self setAttributeDescriptor:rcid forKeyword:'rcid'];
        [self setAttributeDescriptor:tran forKeyword:'tran'];
        if (targetDescriptor != nil)
            [self setAttributeDescriptor:targetDescriptor forKeyword:'addr'];
    }
    return self;
}

- (instancetype)initListDescriptor
{
    uint8_t header[8];
    uint8_t *cursor = header;

    F47PutU32(&cursor, F47_LIST_MAGIC);
    F47PutU32(&cursor, 0);
    return [self initWithDescriptorType:'list' bytes:header length:sizeof(header)];
}

- (instancetype)initRecordDescriptor
{
    uint8_t header[8];
    uint8_t *cursor = header;

    F47PutU32(&cursor, F47_RECORD_MAGIC);
    F47PutU32(&cursor, 0);
    return [self initWithDescriptorType:'reco' bytes:header length:sizeof(header)];
}

- (void)dealloc
{
    if (_hasValidDesc && _ownsHandle)
        F47HandleFree(_desc.dataHandle);
    [super dealloc];
}

/* ---- packed contents -------------------------------------------------- */

- (BOOL)isListLike
{
    return _desc.descriptorType == 'list' || _desc.descriptorType == 'reco';
}

- (BOOL)isEvent
{
    return _desc.descriptorType == 'aevt';
}

- (uint8_t *)packedBytes
{
    return (uint8_t *)*_desc.dataHandle;
}

- (NSUInteger)packedLength
{
    return F47HandleSize(_desc.dataHandle);
}

/* Entries of a list/record, or the parameters of an event. */
- (NSMutableArray *)entryItems
{
    NSMutableArray *items = [NSMutableArray array];
    NSUInteger length = [self packedLength];

    if (length < 8)
        return items;

    const uint8_t *cursor = [self packedBytes];
    const uint8_t *end = cursor + length;
    uint32_t magic = F47GetU32(&cursor, end);

    if ([self isEvent]) {
        uint32_t attributeCount = F47GetU32(&cursor, end);
        uint32_t parameterCount = F47GetU32(&cursor, end);

        if (magic != F47_EVENT_MAGIC)
            return items;
        NSMutableArray *attributes = F47UnpackEntries(&cursor, end, attributeCount);
        (void)attributes;
        return F47UnpackEntries(&cursor, end, parameterCount);
    } else {
        uint32_t count = F47GetU32(&cursor, end);

        if (magic != ([self isListLike] && _desc.descriptorType == 'list' ? F47_LIST_MAGIC : F47_RECORD_MAGIC))
            return items;
        return F47UnpackEntries(&cursor, end, count);
    }
}

- (NSMutableArray *)attributeItems
{
    NSMutableArray *items = [NSMutableArray array];
    NSUInteger length = [self packedLength];

    if (![self isEvent] || length < 12)
        return items;

    const uint8_t *cursor = [self packedBytes];
    const uint8_t *end = cursor + length;
    uint32_t magic = F47GetU32(&cursor, end);
    uint32_t attributeCount = F47GetU32(&cursor, end);
    F47GetU32(&cursor, end);

    if (magic != F47_EVENT_MAGIC)
        return items;
    return F47UnpackEntries(&cursor, end, attributeCount);
}

- (void)replaceEntries:(NSArray *)entries attributes:(NSArray *)attributes
{
    NSUInteger length;
    NSData *packed;

    if ([self isEvent]) {
        length = 12 + F47PackedEntriesSize(attributes) + F47PackedEntriesSize(entries);
        NSMutableData *data = [NSMutableData dataWithLength:length];
        uint8_t *cursor = [data mutableBytes];

        F47PutU32(&cursor, F47_EVENT_MAGIC);
        F47PutU32(&cursor, (uint32_t)[attributes count]);
        F47PutU32(&cursor, (uint32_t)[entries count]);
        F47PackEntries(&cursor, attributes);
        F47PackEntries(&cursor, entries);
        packed = data;
    } else {
        length = 8 + F47PackedEntriesSize(entries);
        NSMutableData *data = [NSMutableData dataWithLength:length];
        uint8_t *cursor = [data mutableBytes];

        F47PutU32(&cursor, _desc.descriptorType == 'list' ? F47_LIST_MAGIC : F47_RECORD_MAGIC);
        F47PutU32(&cursor, (uint32_t)[entries count]);
        F47PackEntries(&cursor, entries);
        packed = data;
    }

    F47HandleFree(_desc.dataHandle);
    _desc.dataHandle = F47HandleCreate([packed bytes], [packed length]);
}

/* ---- descriptor accessors --------------------------------------------- */

- (const AEDesc *)aeDesc
{
    return _hasValidDesc ? &_desc : NULL;
}

- (DescType)descriptorType
{
    return _hasValidDesc ? _desc.descriptorType : 0;
}

- (NSData *)data
{
    size_t length = _hasValidDesc ? F47HandleSize(_desc.dataHandle) : 0;

    if (length == 0)
        return [NSData data];
    return [NSData dataWithBytes:*_desc.dataHandle length:length];
}

- (Boolean)booleanValue
{
    DescType type = [self descriptorType];

    if (type == 'bool') {
        NSData *data = [self data];
        return [data length] > 0 && ((const unsigned char *)[data bytes])[0] != 0;
    }
    if (type == 'TEXT' || type == 'utf8' || type == 'utxt' || type == 'cstr') {
        NSString *string = [self stringValue];
        return [string caseInsensitiveCompare:@"true"] == NSOrderedSame ||
               [string caseInsensitiveCompare:@"yes"] == NSOrderedSame;
    }
    return [self enumCodeValue] == 'true';
}

- (SInt32)int32Value
{
    DescType type = [self descriptorType];
    NSData *data = [self data];

    switch (type) {
    case 'long': {
        SInt32 value = 0;
        memcpy(&value, [data bytes], [data length] < 4 ? [data length] : 4);
        return value;
    }
    case 'shor': {
        SInt16 value = 0;
        memcpy(&value, [data bytes], [data length] < 2 ? [data length] : 2);
        return value;
    }
    case 'comp':
        return (SInt32)F47ReadSInt64(data);
    case 'doub': {
        double value = 0;
        memcpy(&value, [data bytes], [data length] < 8 ? [data length] : 8);
        return (SInt32)lrint(value);
    }
    case 'bool':
        return [self booleanValue];
    case 'TEXT': {
        char *buffer = malloc([data length] + 1);
        memcpy(buffer, [data bytes], [data length]);
        buffer[[data length]] = 0;
        SInt32 value = (SInt32)lrint(strtod(buffer, NULL));
        free(buffer);
        return value;
    }
    default:
        return 0;
    }
}

- (double)doubleValue
{
    DescType type = [self descriptorType];
    NSData *data = [self data];

    switch (type) {
    case 'doub': {
        double value = 0;
        memcpy(&value, [data bytes], [data length] < 8 ? [data length] : 8);
        return value;
    }
    case 'long': {
        SInt32 value = 0;
        memcpy(&value, [data bytes], [data length] < 4 ? [data length] : 4);
        return (double)value;
    }
    case 'shor': {
        SInt16 value = 0;
        memcpy(&value, [data bytes], [data length] < 2 ? [data length] : 2);
        return (double)value;
    }
    case 'comp':
        return (double)F47ReadSInt64(data);
    case 'TEXT': {
        char *buffer = malloc([data length] + 1);
        memcpy(buffer, [data bytes], [data length]);
        buffer[[data length]] = 0;
        double value = strtod(buffer, NULL);
        free(buffer);
        return value;
    }
    default:
        return 0;
    }
}

- (OSType)rawOrTextCode
{
    if ([self descriptorType] == 'TEXT') {
        NSString *string = [self stringValue];
        if ([string length] == 4) {
            unichar chars[4];
            [string getCharacters:chars];
            return ((OSType)chars[0] << 24) | ((OSType)chars[1] << 16) | ((OSType)chars[2] << 8) | (OSType)chars[3];
        }
    }
    return F47RawU32([self data]);
}

- (OSType)enumCodeValue
{
    DescType type = [self descriptorType];

    if (type == 'bool') {
        NSData *data = [self data];
        return [data length] > 0 && ((const unsigned char *)[data bytes])[0] != 0 ? 'true' : 'fals';
    } else if (type == 'long') {
        SInt32 value = 0;
        NSData *data = [self data];
        memcpy(&value, [data bytes], [data length] < 4 ? [data length] : 4);
        if (value == 0)
            return 'fals';
        if (value == 1)
            return 'true';
    }
    return [self rawOrTextCode];
}

- (OSType)typeCodeValue
{
    return [self rawOrTextCode];
}

- (NSString *)stringValue
{
    DescType type = [self descriptorType];
    NSData *data = [self data];

    switch (type) {
    case 'utxt':
        return F47StringFromUTF16(data);
    case 'utf8':
        return [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSUTF8StringEncoding] autorelease];
    case 'TEXT':
        return [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSMacOSRomanStringEncoding] autorelease];
    case 'cstr': {
        const char *bytes = [data bytes];
        NSUInteger length = 0;
        while (length < [data length] && bytes[length] != 0)
            length++;
        return [[[NSString alloc] initWithBytes:bytes length:length encoding:NSMacOSRomanStringEncoding] autorelease];
    }
    case 'aprl':
        return [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSUTF8StringEncoding] autorelease];
    case 'long':
        return [NSString stringWithFormat:@"%d", (int)[self int32Value]];
    case 'shor':
        return [NSString stringWithFormat:@"%d", (int)[self int32Value]];
    case 'comp':
        return [NSString stringWithFormat:@"%lld", (long long)F47ReadSInt64(data)];
    case 'doub':
        return [NSString stringWithFormat:@"%g", [self doubleValue]];
    case 'bool':
        return [self booleanValue] ? @"true" : @"false";
    case 'enum':
        return F47Code4([self enumCodeValue]);
    default:
        return nil;
    }
}

- (NSDate *)dateValue
{
    if ([self descriptorType] != 'ldt ')
        return nil;
    SInt64 value = F47ReadSInt64([self data]);
    return [NSDate dateWithTimeIntervalSinceReferenceDate:(NSTimeInterval)(value - F47_LONG_DATE_TIME_OFFSET)];
}

- (NSURL *)fileURLValue
{
    if ([self descriptorType] != 'furl')
        return nil;
    NSData *data = [self data];
    NSString *string = [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSUTF8StringEncoding] autorelease];
    return [NSURL URLWithString:string];
}

- (AEEventClass)eventClass
{
    if (![self isEvent])
        return 0;
    return [[self attributeDescriptorForKeyword:'evcl'] enumCodeValue];
}

- (AEEventID)eventID
{
    if (![self isEvent])
        return 0;
    return [[self attributeDescriptorForKeyword:'evid'] enumCodeValue];
}

- (AEReturnID)returnID
{
    if (![self isEvent])
        return 0;
    return (AEReturnID)[[self attributeDescriptorForKeyword:'rcid'] int32Value];
}

- (AETransactionID)transactionID
{
    if (![self isEvent])
        return 0;
    return (AETransactionID)[[self attributeDescriptorForKeyword:'tran'] int32Value];
}

- (BOOL)isRecordDescriptor
{
    DescType type = [self descriptorType];

    return type == 'reco' || type == 'aevt';
}

- (NSInteger)numberOfItems
{
    if ([self isEvent])
        return (NSInteger)[[self entryItems] count];
    if (![self isListLike])
        return 0;
    return (NSInteger)[[self entryItems] count];
}

- (NSAppleEventDescriptor *)descriptorAtIndex:(NSInteger)index
{
    if (index < 1)
        return nil;
    if (![self isListLike] && ![self isEvent])
        return nil;
    NSArray *items = [self entryItems];
    if ((NSUInteger)index > [items count])
        return nil;
    F47AEItem *item = [items objectAtIndex:index - 1];
    return [NSAppleEventDescriptor descriptorWithDescriptorType:item->_type data:item->_data];
}

- (AEKeyword)keywordForDescriptorAtIndex:(NSInteger)index
{
    if (index < 1 || (![self isListLike] && ![self isEvent]))
        return 0;
    NSArray *items = [self entryItems];
    if ((NSUInteger)index > [items count])
        return 0;
    F47AEItem *item = [items objectAtIndex:index - 1];
    if ([self isListLike] && _desc.descriptorType == 'list')
        return '****';
    return item->_keyword;
}

- (void)setEntry:(NSAppleEventDescriptor *)descriptor forKeyword:(AEKeyword)keyword attributes:(BOOL)attributes
{
    if (descriptor == nil)
        return;
    if (attributes && ![self isEvent])
        return;
    if (![self isEvent] && _desc.descriptorType != 'reco')
        return;

    NSMutableArray *entries = attributes ? [self attributeItems] : [self entryItems];
    F47AEItem *replacement = [[[F47AEItem alloc] initWithKeyword:keyword
                                                            type:[descriptor descriptorType]
                                                            data:[descriptor data]] autorelease];
    BOOL replaced = NO;

    for (NSUInteger i = 0; i < [entries count]; i++) {
        if (((F47AEItem *)[entries objectAtIndex:i])->_keyword == keyword) {
            [entries replaceObjectAtIndex:i withObject:replacement];
            replaced = YES;
            break;
        }
    }
    if (!replaced)
        [entries addObject:replacement];
    [self replaceEntries:(attributes ? [self entryItems] : entries)
              attributes:(attributes ? entries : [self attributeItems])];
}

- (NSAppleEventDescriptor *)entryForKeyword:(AEKeyword)keyword attributes:(BOOL)attributes
{
    if (attributes && ![self isEvent])
        return nil;
    if (![self isEvent] && _desc.descriptorType != 'reco')
        return nil;

    NSArray *entries = attributes ? [self attributeItems] : [self entryItems];
    for (F47AEItem *item in entries)
        if (item->_keyword == keyword)
            return [NSAppleEventDescriptor descriptorWithDescriptorType:item->_type data:item->_data];
    return nil;
}

- (void)removeEntryWithKeyword:(AEKeyword)keyword attributes:(BOOL)attributes
{
    if (attributes && ![self isEvent])
        return;
    if (![self isEvent] && _desc.descriptorType != 'reco')
        return;

    NSMutableArray *entries = attributes ? [self attributeItems] : [self entryItems];
    for (NSUInteger i = 0; i < [entries count]; i++) {
        if (((F47AEItem *)[entries objectAtIndex:i])->_keyword == keyword) {
            [entries removeObjectAtIndex:i];
            break;
        }
    }
    [self replaceEntries:(attributes ? [self entryItems] : entries)
              attributes:(attributes ? entries : [self attributeItems])];
}

- (void)setParamDescriptor:(NSAppleEventDescriptor *)descriptor forKeyword:(AEKeyword)keyword
{
    [self setEntry:descriptor forKeyword:keyword attributes:NO];
}

- (NSAppleEventDescriptor *)paramDescriptorForKeyword:(AEKeyword)keyword
{
    return [self entryForKeyword:keyword attributes:NO];
}

- (void)removeParamDescriptorWithKeyword:(AEKeyword)keyword
{
    [self removeEntryWithKeyword:keyword attributes:NO];
}

- (void)setAttributeDescriptor:(NSAppleEventDescriptor *)descriptor forKeyword:(AEKeyword)keyword
{
    [self setEntry:descriptor forKeyword:keyword attributes:YES];
}

- (NSAppleEventDescriptor *)attributeDescriptorForKeyword:(AEKeyword)keyword
{
    return [self entryForKeyword:keyword attributes:YES];
}

- (NSAppleEventDescriptor *)sendEventWithOptions:(NSAppleEventSendOptions)sendOptions timeout:(NSTimeInterval)timeoutInSeconds error:(NSError **)error
{
    NSLog(@"NSAppleEventDescriptor: cannot send Apple events: AE.framework is not implemented");
    return nil;
}

- (void)insertDescriptor:(NSAppleEventDescriptor *)descriptor atIndex:(NSInteger)index
{
    if (descriptor == nil || ![self isListLike] || [self isEvent])
        return;

    NSMutableArray *items = [self entryItems];
    NSInteger count = (NSInteger)[items count];
    F47AEItem *item = [[[F47AEItem alloc] initWithKeyword:'****'
                                                      type:[descriptor descriptorType]
                                                      data:[descriptor data]] autorelease];

    if (index <= 0 || index == count + 1) {
        [items addObject:item];
    } else if (index >= 1 && index <= count) {
        [items replaceObjectAtIndex:index - 1 withObject:item];
    } else {
        [NSException raise:NSRangeException format:@"-[NSAppleEventDescriptor insertDescriptor:atIndex:] index %ld beyond list end", (long)index];
    }
    [self replaceEntries:items attributes:nil];
}

- (void)removeDescriptorAtIndex:(NSInteger)index
{
    if (index < 1)
        return;
    if (![self isListLike] && ![self isEvent])
        return;
    NSMutableArray *items = [self entryItems];
    if ((NSUInteger)index > [items count])
        return;
    [items removeObjectAtIndex:index - 1];
    [self replaceEntries:items attributes:[self attributeItems]];
}

- (void)setDescriptor:(NSAppleEventDescriptor *)descriptor forKeyword:(AEKeyword)keyword
{
    [self setEntry:descriptor forKeyword:keyword attributes:NO];
}

- (NSAppleEventDescriptor *)descriptorForKeyword:(AEKeyword)keyword
{
    return [self entryForKeyword:keyword attributes:NO];
}

- (void)removeDescriptorWithKeyword:(AEKeyword)keyword
{
    [self removeEntryWithKeyword:keyword attributes:NO];
}

/* ---- coercion --------------------------------------------------------- */

- (NSString *)coercibleString
{
    DescType type = [self descriptorType];

    switch (type) {
    case 'utxt':
    case 'TEXT':
    case 'utf8':
        return [self stringValue];
    case 'enum':
        return F47Code4([self enumCodeValue]);
    case 'type':
        return F47Code4(F47RawU32([self data]));
    case 'long':
    case 'shor':
    case 'comp':
    case 'doub':
    case 'bool':
        return [self stringValue];
    default:
        return nil;
    }
}

- (NSAppleEventDescriptor *)coerceToDescriptorType:(DescType)target
{
    DescType source = [self descriptorType];

    if (target == 'null')
        return nil;
    if (target == source) {
        if (source == 'null')
            return nil;
        return [[self copy] autorelease];
    }

    switch (target) {
    case 'utxt': {
        NSString *string = [self coercibleString];
        if (string == nil)
            return nil;
        return [NSAppleEventDescriptor descriptorWithString:string];
    }
    case 'TEXT': {
        NSString *string = [self coercibleString];
        if (string == nil)
            return nil;
        NSData *data = [string dataUsingEncoding:NSMacOSRomanStringEncoding];
        if (data == nil)
            return nil;
        return [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:data];
    }
    case 'long': {
        SInt32 value;
        if (source == 'TEXT') {
            if (!F47TextToLong([self data], &value))
                return nil;
        } else if (source == 'doub' || source == 'bool' || source == 'shor' || source == 'comp') {
            value = [self int32Value];
        } else {
            return nil;
        }
        return [NSAppleEventDescriptor descriptorWithInt32:value];
    }
    case 'doub': {
        double value;
        if (source == 'TEXT') {
            if (!F47TextToDouble([self data], &value))
                return nil;
        } else if (source == 'long' || source == 'shor' || source == 'comp') {
            value = [self doubleValue];
        } else {
            return nil;
        }
        return [NSAppleEventDescriptor descriptorWithDouble:value];
    }
    case 'enum': {
        if (source != 'bool')
            return nil;
        const char *text = [self booleanValue] ? "true" : "false";
        OSType value = ((OSType)(unsigned char)text[0] << 24) | ((OSType)(unsigned char)text[1] << 16) |
                       ((OSType)(unsigned char)text[2] << 8) | (OSType)(unsigned char)text[3];
        return [NSAppleEventDescriptor descriptorWithDescriptorType:'enum' bytes:&value length:4];
    }
    default:
        return nil;
    }
}

/* ---- equality, copying, coding ---------------------------------------- */

- (BOOL)isEqual:(id)other
{
    if (self == other)
        return YES;
    if (![other isKindOfClass:[NSAppleEventDescriptor class]])
        return NO;
    return [self descriptorType] == [other descriptorType] && [[self data] isEqual:[other data]];
}

- (id)copyWithZone:(NSZone *)zone
{
    return [[NSAppleEventDescriptor allocWithZone:zone] initWithDescriptorType:[self descriptorType] data:[self data]];
}

+ (BOOL)supportsSecureCoding
{
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    OSType type = [self descriptorType];
    [coder encodeInt32:(SInt32)type forKey:@"descriptorType"];
    [coder encodeObject:[self data] forKey:@"data"];
}

- (id)initWithCoder:(NSCoder *)coder
{
    OSType type = (OSType)[coder decodeInt32ForKey:@"descriptorType"];
    NSData *data = [coder decodeObjectForKey:@"data"];
    return [self initWithDescriptorType:type data:data];
}

/* ---- description ------------------------------------------------------ */

- (NSString *)bodyDescription
{
    DescType type = [self descriptorType];
    NSData *data = [self data];
    NSString *body;

    switch (type) {
    case 'null':
        body = @"null()";
        break;
    case 'utxt':
        body = [NSString stringWithFormat:@"'utxt'(\"%@\")", F47Display([self stringValue])];
        break;
    case 'utf8':
        body = [NSString stringWithFormat:@"'utf8'\"%@\"", F47Display([self stringValue])];
        break;
    case 'cstr':
        body = [NSString stringWithFormat:@"'cstr'(\"%@\")", F47Display([self stringValue])];
        break;
    case 'TEXT':
        body = [NSString stringWithFormat:@"\"%@\"", F47Display([self stringValue])];
        break;
    case 'long':
    case 'shor':
    case 'comp':
        body = [self stringValue];
        break;
    case 'bool':
        body = [NSString stringWithFormat:@"%d", (int)[self booleanValue]];
        break;
    case 'doub':
        body = [NSString stringWithFormat:@"%g", [self doubleValue]];
        break;
    case 'enum':
        body = [NSString stringWithFormat:@"'%@'", F47Code4([self enumCodeValue])];
        break;
    case 'type':
        body = [NSString stringWithFormat:@"'%@'", F47Code4(F47RawU32(data))];
        break;
    case 'ldt ':
        body = [NSString stringWithFormat:@"'ldt '($%@$)", F47HexUpper(data)];
        break;
    case 'furl':
        body = [NSString stringWithFormat:@"\"%@\"", [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSUTF8StringEncoding] autorelease]];
        break;
    case 'aprl':
        body = [NSString stringWithFormat:@"'aprl'(\"%@\")", [[[NSString alloc] initWithBytes:[data bytes] length:[data length] encoding:NSUTF8StringEncoding] autorelease]];
        break;
    case 'bund':
        body = [NSString stringWithFormat:@"'bund'($%@$)", F47HexUpper(data)];
        break;
    case 'obj ':
        body = [NSString stringWithFormat:@"'obj '($%@$)", F47HexUpper(data)];
        break;
    case 'kpid': {
        SInt32 pid = 0;
        memcpy(&pid, [data bytes], [data length] < 4 ? [data length] : 4);
        body = [NSString stringWithFormat:@"'kpid'[pid=%d]", pid];
        break;
    }
    case 'psn ': {
        SInt32 low = 0;
        if ([data length] >= 8)
            memcpy(&low, (const char *)[data bytes] + 4, 4);
        if ([data length] == 8 && kill(low, 0) == 0)
            body = [NSString stringWithFormat:@"[%p,%lu]", (void *)*_desc.dataHandle, (unsigned long)([data length] / 4)];
        else
            body = @"no valid AEDesc";
        break;
    }
    case 'list': {
        NSMutableString *string = [NSMutableString stringWithString:@"[ "];
        NSInteger count = [self numberOfItems];
        for (NSInteger i = 1; i <= count; i++) {
            if (i > 1)
                [string appendString:@", "];
            [string appendString:[[self descriptorAtIndex:i] bodyDescription]];
        }
        [string appendString:@" ]"];
        body = string;
        break;
    }
    case 'reco': {
        NSMutableString *string = [NSMutableString stringWithString:@"{ "];
        NSInteger count = [self numberOfItems];
        for (NSInteger i = 1; i <= count; i++) {
            if (i > 1)
                [string appendString:@", "];
            [string appendFormat:@"'%@':%@", F47Code4([self keywordForDescriptorAtIndex:i]),
                [[self descriptorAtIndex:i] bodyDescription]];
        }
        [string appendString:@" }"];
        body = string;
        break;
    }
    case 'aevt': {
        NSMutableString *string = [NSMutableString string];
        [string appendFormat:@"'%@'\\'%@'{ ", F47Code4([self eventClass]), F47Code4([self eventID])];
        NSInteger count = [self numberOfItems];
        for (NSInteger i = 1; i <= count; i++) {
            if (i > 1)
                [string appendString:@", "];
            [string appendFormat:@"'%@':%@", F47Code4([self keywordForDescriptorAtIndex:i]),
                [[self descriptorAtIndex:i] bodyDescription]];
        }
        [string appendString:@" }"];
        body = string;
        break;
    }
    default:
        body = [NSString stringWithFormat:@"'%@'($%@$)", F47Code4(type), F47HexUpper(data)];
        break;
    }
    return body;
}

- (NSString *)description
{
    return [NSString stringWithFormat:@"<NSAppleEventDescriptor: %@>", [self bodyDescription]];
}

@end
