/*
 * D12 Foundation check, run in the guest.  Each check prints one line; the
 * program prints FDN-OK only when all of them pass.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <sys/ucontext.h>
#include <dlfcn.h>
#include <stdint.h>
#include <mach/mach.h>

static int failures;

/*
 * Crash evidence: a segfault in the guest would otherwise print only the
 * kernel's "killed by signal 11" line.  Print the fault address, pc/lr and
 * the argument registers, each code address resolved to image+offset.
 */
static void
crash_sym(const char *tag, unsigned long addr)
{
	Dl_info di;

	if (addr != 0 && dladdr((void *)addr, &di) && di.dli_fbase != NULL)
		dprintf(2, "%s 0x%lx %s+0x%lx\n", tag, addr,
		    di.dli_fname ? di.dli_fname : "?",
		    addr - (unsigned long)di.dli_fbase);
	else
		dprintf(2, "%s 0x%lx ?\n", tag, addr);
}

static int
crash_read(unsigned long addr, void *buf, unsigned long len)
{
	vm_size_t got = 0;

	if (addr == 0)
		return 0;
	return vm_read_overwrite(mach_task_self(), (vm_address_t)addr,
	    (vm_size_t)len, (vm_address_t)(uintptr_t)buf, &got) == KERN_SUCCESS
	    && got == len;
}

static void
crash_handler(int sig, siginfo_t *info, void *ctx)
{
	ucontext_t *uc = (ucontext_t *)ctx;
	unsigned long pc = 0, lr = 0, sp = 0, fp = 0;
	unsigned long x0 = 0, x1 = 0, x2 = 0, x3 = 0;

#if defined(__arm64__)
	{
		_STRUCT_MCONTEXT *mc = uc->uc_mcontext;

		pc = (unsigned long)mc->__ss.__pc;
		lr = (unsigned long)mc->__ss.__lr;
		sp = (unsigned long)mc->__ss.__sp;
		fp = (unsigned long)mc->__ss.__fp;
		x0 = (unsigned long)mc->__ss.__x[0];
		x1 = (unsigned long)mc->__ss.__x[1];
		x2 = (unsigned long)mc->__ss.__x[2];
		x3 = (unsigned long)mc->__ss.__x[3];
	}
#elif defined(__x86_64__)
	pc = (unsigned long)uc->uc_mcontext->__ss.__rip;
	lr = (unsigned long)uc->uc_mcontext->__ss.__rbp;
	sp = (unsigned long)uc->uc_mcontext->__ss.__rsp;
	x0 = (unsigned long)uc->uc_mcontext->__ss.__rdi;
	x1 = (unsigned long)uc->uc_mcontext->__ss.__rsi;
	x2 = (unsigned long)uc->uc_mcontext->__ss.__rdx;
	x3 = (unsigned long)uc->uc_mcontext->__ss.__rcx;
#endif
	dprintf(2, "A12-CRASH sig=%d addr=%p pc=0x%lx lr=0x%lx sp=0x%lx\n",
	    sig, info ? info->si_addr : NULL, pc, lr, sp);
	dprintf(2, "A12-CRASH x0=0x%lx x1=0x%lx x2=0x%lx x3=0x%lx\n",
	    x0, x1, x2, x3);
	crash_sym("A12-CRASH pc", pc);
	crash_sym("A12-CRASH lr", lr);
	if (fp != 0 && (fp & 15) == 0) {
		unsigned long frame = fp;
		int i;

		for (i = 1; i < 16; i++) {
			unsigned long pair[2];
			char tag[24];

			if (!crash_read(frame, pair, sizeof(pair)) ||
			    pair[1] == 0)
				break;
			snprintf(tag, sizeof(tag), "A12-CRASH bt%-2d", i);
			crash_sym(tag, pair[1]);
			if (pair[0] <= frame)
				break;
			frame = pair[0];
		}
	}
	_exit(128 + sig);
}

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

static void
next(const char *name)
{
	printf("A12-NEXT %s\n", name);
	fflush(stdout);
}

int
main(int argc, char **argv)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = crash_handler;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);
	sigaction(SIGILL, &sa, NULL);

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

	next("date");
	NSDate *now = [NSDate date];
	time_t sysnow = time(NULL);
	long long delta = (long long)[now timeIntervalSince1970] - (long long)sysnow;
	check("date", delta >= -5 && delta <= 5, [now description]);

	next("exception");
	BOOL caught = NO;
	@try {
		[[NSArray array] objectAtIndex:3];
	} @catch (NSException *e) {
		caught = [[e name] isEqualToString:NSRangeException];
	}
	check("exception", caught, nil);

	next("process");
	NSProcessInfo *pi = [NSProcessInfo processInfo];
	check("process", [pi processIdentifier] > 1 && [[pi processName] length] > 0,
	    [pi processName]);

	next("bridging");
	test_toll_free_bridging();

	printf(failures ? "FDN-FAIL %d\n" : "FDN-OK\n", failures);
	[pool release];
	return failures ? 1 : 0;
}
