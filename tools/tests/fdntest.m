/*
 * D12 Foundation check, run in the guest.  Each check prints one line; the
 * program prints FDN-OK only when all of them pass.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static int failures;

static void check(const char *name, BOOL ok, NSString *detail);

/*
 * D15: a Foundation-only NSString (not the toll-free bridged NSCFString)
 * whose storage is not a CF object.  CF accessors called on it must dispatch
 * to the ObjC primitives and return their results, not read the object as a
 * CF struct.
 */
@interface RVDirectString : NSString {
	NSString *_backing;
}
- (id)initWithBacking:(NSString *)s;
@end

@implementation RVDirectString
- (id)initWithBacking:(NSString *)s
{
	self = [super init];
	if (self)
		_backing = [s retain];
	return self;
}
- (void)dealloc
{
	[_backing release];
	[super dealloc];
}
- (NSUInteger)length
{
	return [_backing length];
}
- (unichar)characterAtIndex:(NSUInteger)idx
{
	return [_backing characterAtIndex:idx];
}
@end

static void
test_toll_free_bridging(void)
{
	NSString *backing = @"toll-free-bridging";
	RVDirectString *direct = [[RVDirectString alloc] initWithBacking:backing];
	CFStringRef cf = (CFStringRef)direct;

	check("cf-length", CFStringGetLength(cf) == (CFIndex)[backing length], nil);
	check("cf-char", CFStringGetCharacterAtIndex(cf, 0) == (UniChar)'t', nil);
	check("cf-char-tail", CFStringGetCharacterAtIndex(cf, [backing length] - 1) == (UniChar)'g', nil);

	[direct release];
}

static void
check(const char *name, BOOL ok, NSString *detail)
{
	printf("fdn: %-12s %s %s\n", name, ok ? "ok  " : "FAIL",
	    detail ? [detail UTF8String] : "");
	if (!ok)
		failures++;
}

int
main(int argc, char **argv)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

	NSString *s = [NSString stringWithFormat:@"%@-%d-%.2f", @"ravyn", 42, 3.5];
	check("string", [s isEqualToString:@"ravyn-42-3.50"], s);

	NSString *u = [s uppercaseString];
	check("case", [u isEqualToString:@"RAVYN-42-3.50"], u);

	NSArray *parts = [s componentsSeparatedByString:@"-"];
	check("split", [parts count] == 3 && [[parts objectAtIndex:1] intValue] == 42,
	    [parts description]);

	NSMutableDictionary *d = [NSMutableDictionary dictionary];
	[d setObject:[NSNumber numberWithInt:7] forKey:@"seven"];
	[d setObject:@"value" forKey:@"key"];
	check("dict", [[d objectForKey:@"seven"] intValue] == 7 && [d count] == 2, nil);

	NSArray *sorted = [[NSArray arrayWithObjects:@"pear", @"apple", @"fig", nil]
	    sortedArrayUsingSelector:@selector(compare:)];
	check("sort", [[sorted componentsJoinedByString:@","] isEqualToString:@"apple,fig,pear"],
	    [sorted componentsJoinedByString:@","]);

	NSData *data = [@"hello" dataUsingEncoding:NSUTF8StringEncoding];
	check("data", [data length] == 5, nil);

	NSString *path = @"/tmp/fdntest.txt";
	BOOL wrote = [s writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:NULL];
	NSString *back = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
	check("file", wrote && [back isEqualToString:s], back);

	NSDictionary *plist = [NSDictionary dictionaryWithObjectsAndKeys:
	    @"ravynOS", @"name", [NSNumber numberWithInt:12], @"milestone",
	    [NSArray arrayWithObjects:@"a", @"b", nil], @"list", nil];
	NSData *xml = [NSPropertyListSerialization dataFromPropertyList:plist
	    format:NSPropertyListXMLFormat_v1_0 errorDescription:NULL];
	id round = xml ? [NSPropertyListSerialization propertyListFromData:xml
	    mutabilityOption:NSPropertyListImmutable format:NULL errorDescription:NULL] : nil;
	check("plist", [round isEqual:plist], nil);

	NSDate *now = [NSDate date];
	check("date", [now timeIntervalSince1970] > 1.0e9, [now description]);

	BOOL caught = NO;
	@try {
		[[NSArray array] objectAtIndex:3];
	} @catch (NSException *e) {
		caught = [[e name] isEqualToString:NSRangeException];
	}
	check("exception", caught, nil);

	NSProcessInfo *pi = [NSProcessInfo processInfo];
	check("process", [pi processIdentifier] > 1 && [[pi processName] length] > 0,
	    [pi processName]);

	test_toll_free_bridging();

	printf(failures ? "FDN-FAIL %d\n" : "FDN-OK\n", failures);
	[pool release];
	return failures ? 1 : 0;
}
