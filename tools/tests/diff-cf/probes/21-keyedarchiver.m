#import <Foundation/Foundation.h>
#import "probeutil.h"

@interface DiffBox : NSObject <NSSecureCoding> {
    NSString *_name;
    NSInteger _value;
}
- (NSString *)name;
- (void)setName:(NSString *)name;
- (NSInteger)value;
- (void)setValue:(NSInteger)value;
@end

@implementation DiffBox
+ (BOOL)supportsSecureCoding { return YES; }
- (NSString *)name { return _name; }
- (void)setName:(NSString *)name { if (_name != name) { [_name release]; _name = [name copy]; } }
- (NSInteger)value { return _value; }
- (void)setValue:(NSInteger)value { _value = value; }
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_name forKey:@"name"];
    [coder encodeInteger:_value forKey:@"value"];
}
- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _name = [[coder decodeObjectOfClass:[NSString class] forKey:@"name"] retain];
        _value = [coder decodeIntegerForKey:@"value"];
    }
    return self;
}
- (void)dealloc { [_name release]; [super dealloc]; }
@end

int main(void) {
    @autoreleasepool {
        DiffBox *box = [[DiffBox alloc] init];
        [box setName:@"box"];
        [box setValue:7];
        id graph = @[@"str", @(42), @(3.5), @YES, @{@"k": @(1)},
            [@"data" dataUsingEncoding:NSUTF8StringEncoding],
            [NSDate dateWithTimeIntervalSinceReferenceDate:0], box, [NSNull null]];

        NSError *err = nil;
        NSData *archive = [NSKeyedArchiver archivedDataWithRootObject:graph requiringSecureCoding:YES error:&err];
        printf("archive errNil=%d lenPos=%d magic=%d\n", err == nil, [archive length] > 0,
            [[[[NSString alloc] initWithData:[archive subdataWithRange:NSMakeRange(0, 6)] encoding:NSASCIIStringEncoding] autorelease] isEqualToString:@"bplist"]);

        NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSString class], [NSNumber class],
            [NSDictionary class], [NSData class], [NSDate class], [NSNull class], [DiffBox class], nil];
        err = nil;
        NSArray *back = [NSKeyedUnarchiver unarchivedObjectOfClasses:classes fromData:archive error:&err];
        printf("unarchive errNil=%d count=%lu\n", err == nil, (unsigned long)[back count]);
        printf("e0 %s\n", [[back objectAtIndex:0] UTF8String]);
        printf("e1 int=%d e2 dbl=%.1f e3 bool=%d\n", [[back objectAtIndex:1] intValue],
            [[back objectAtIndex:2] doubleValue], [[back objectAtIndex:3] boolValue]);
        printf("e4 %ld e5 len=%lu e6 t=%.1f\n",
            (long)[[[back objectAtIndex:4] objectForKey:@"k"] integerValue],
            (unsigned long)[[back objectAtIndex:5] length],
            [[back objectAtIndex:6] timeIntervalSinceReferenceDate]);
        DiffBox *bb = [back objectAtIndex:7];
        printf("e7 name=%s value=%ld classEq=%d\n", [[bb name] UTF8String], (long)[bb value],
            [bb isKindOfClass:[DiffBox class]]);
        printf("e8 null=%d\n", [[back objectAtIndex:8] isEqual:[NSNull null]]);

        err = nil;
        id corrupt = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSString class]
            fromData:[@"garbage" dataUsingEncoding:NSUTF8StringEncoding] error:&err];
        printf("corrupt nil=%d domain=%s code=%ld\n", corrupt == nil,
            err ? [[err domain] UTF8String] : "-", err ? (long)[err code] : -1);

        NSData *plain = [NSKeyedArchiver archivedDataWithRootObject:@[@"p", @(1)] requiringSecureCoding:NO error:NULL];
        id plainBack = plain ? [NSKeyedUnarchiver unarchiveObjectWithData:plain] : nil;
        printf("plain eq=%d\n", [plainBack isEqual:@[@"p", @(1)]]);

        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"diffcf-archive.plist"];
        BOOL wrote = [NSKeyedArchiver archiveRootObject:@{@"z": @(9)} toFile:path];
        id fromFile = wrote ? [NSKeyedUnarchiver unarchiveObjectWithFile:path] : nil;
        printf("file wrote=%d eq=%d\n", wrote, [[fromFile objectForKey:@"z"] isEqual:@(9)]);
        [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        [box release];
    }
    return 0;
}
