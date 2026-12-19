/* SPDX-License-Identifier: MPL-2.0
 * NSAppleScript.m -- Foundation NSAppleScript implementation.
 */
#import <Foundation/NSAppleScript.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSError.h>

/* NSAppleScriptError* keys are defined in NSConstantKeys.m */

static NSDictionary *appleScriptErrorDict(NSInteger errNum, NSString *brief, NSString *msg)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:
        msg ? msg : @"AppleScript error", NSAppleScriptErrorMessage,
        [NSNumber numberWithInteger:errNum], NSAppleScriptErrorNumber,
        brief ? brief : @"AppleScript error", NSAppleScriptErrorBriefMessage,
        @"EdenOS", NSAppleScriptErrorAppName,
        [NSValue valueWithRange:NSMakeRange(0, 0)], NSAppleScriptErrorRange,
        nil];
}

@implementation NSAppleScript

- (instancetype)initWithSource:(NSString *)source
{
    self = [super init];
    if (self != nil) {
        _source = [source copy];
        _compiled = NO;
    }
    return self;
}

- (instancetype)initWithContentsOfURL:(NSURL *)url error:(NSDictionary **)errorInfo
{
    if (url == nil) {
        if (errorInfo != NULL) {
            *errorInfo = appleScriptErrorDict(-50, @"Invalid URL", @"URL cannot be nil.");
        }
        [self release];
        return nil;
    }
    NSError *readErr = nil;
    NSString *text = [NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:&readErr];
    if (text == nil) {
        if (errorInfo != NULL) {
            NSString *desc = readErr ? [readErr localizedDescription] : @"Could not read script file.";
            *errorInfo = appleScriptErrorDict(-43, @"File not found", desc);
        }
        [self release];
        return nil;
    }
    return [self initWithSource:text];
}

- (void)dealloc
{
    [_source release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone
{
    return [[[self class] allocWithZone:zone] initWithSource:_source];
}

- (NSString *)source
{
    return _source;
}

- (BOOL)isCompiled
{
    return _compiled;
}

- (BOOL)compileAndReturnError:(NSDictionary **)errorInfo
{
    if (_source == nil || [_source length] == 0) {
        if (errorInfo != NULL) {
            *errorInfo = appleScriptErrorDict(-2741, @"Empty script", @"Cannot compile an empty AppleScript.");
        }
        return NO;
    }
    if (errorInfo != NULL) {
        *errorInfo = appleScriptErrorDict(-1750,
                                          @"OSA component unavailable",
                                          @"The AppleScript OSA scripting component is not available on this system.");
    }
    return NO;
}

- (NSAppleEventDescriptor *)executeAndReturnError:(NSDictionary **)errorInfo
{
    if (!_compiled && ![self compileAndReturnError:errorInfo]) {
        return nil;
    }
    if (errorInfo != NULL) {
        *errorInfo = appleScriptErrorDict(-1750,
                                          @"OSA component unavailable",
                                          @"The AppleScript OSA scripting component is not available on this system.");
    }
    return nil;
}

- (NSAppleEventDescriptor *)executeAppleEvent:(NSAppleEventDescriptor *)event error:(NSDictionary **)errorInfo
{
    (void)event;
    if (errorInfo != NULL) {
        *errorInfo = appleScriptErrorDict(-1750,
                                          @"OSA component unavailable",
                                          @"The AppleScript OSA scripting component is not available on this system.");
    }
    return nil;
}

@end
