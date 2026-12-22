/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <ScriptingBridge/ScriptingBridge.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

@interface SBTestDelegate : NSObject <SBApplicationDelegate>
@property (nonatomic, assign) NSInteger failureCount;
@end

@implementation SBTestDelegate
- (nullable id)eventDidFail:(const AppleEvent *)event withError:(NSError *)error {
    (void)event;
    (void)error;
    self.failureCount++;
    return nil;
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Class hierarchy & protocol conformance */
        check_int("class.SBObject.exists", [SBObject class] != Nil ? 1 : 0, 1);
        check_int("class.SBElementArray.exists", [SBElementArray class] != Nil ? 1 : 0, 1);
        check_int("class.SBApplication.exists", [SBApplication class] != Nil ? 1 : 0, 1);
        check_int("class.SBApplication.subclassesSBObject",
                  [SBApplication isSubclassOfClass:[SBObject class]] ? 1 : 0, 1);
        check_int("class.SBElementArray.subclassesNSMutableArray",
                  [SBElementArray isSubclassOfClass:[NSMutableArray class]] ? 1 : 0, 1);

        Protocol *codingProto = objc_getProtocol("NSCoding");
        check_int("proto.SBObject.NSCoding",
                  (codingProto != NULL && [SBObject conformsToProtocol:codingProto]) ? 1 : 0, 1);
        check_int("proto.SBApplication.NSCoding",
                  (codingProto != NULL && [SBApplication conformsToProtocol:codingProto]) ? 1 : 0,
                  1);

        SBTestDelegate *testDel = [[SBTestDelegate alloc] init];
        check_int("proto.delegate.conforms",
                  [testDel conformsToProtocol:@protocol(SBApplicationDelegate)] ? 1 : 0, 1);

        /* 2. Required method/selector presence */
        check_int("sel.SBObject.init",
                  [SBObject instancesRespondToSelector:@selector(init)] ? 1 : 0, 1);
        check_int("sel.SBObject.initWithProperties",
                  [SBObject instancesRespondToSelector:@selector(initWithProperties:)] ? 1 : 0, 1);
        check_int("sel.SBObject.initWithData",
                  [SBObject instancesRespondToSelector:@selector(initWithData:)] ? 1 : 0, 1);
        check_int(
            "sel.SBObject.initWithElementCode",
            [SBObject instancesRespondToSelector:@selector(initWithElementCode:properties:data:)]
                ? 1
                : 0,
            1);
        check_int("sel.SBObject.get", [SBObject instancesRespondToSelector:@selector(get)] ? 1 : 0,
                  1);
        check_int("sel.SBObject.lastError",
                  [SBObject instancesRespondToSelector:@selector(lastError)] ? 1 : 0, 1);
        check_int("sel.SBObject.setTo",
                  [SBObject instancesRespondToSelector:@selector(setTo:)] ? 1 : 0, 1);
        check_int("sel.SBObject.propertyWithCode",
                  [SBObject instancesRespondToSelector:@selector(propertyWithCode:)] ? 1 : 0, 1);
        check_int("sel.SBObject.propertyWithClass",
                  [SBObject instancesRespondToSelector:@selector(propertyWithClass:code:)] ? 1 : 0,
                  1);
        check_int("sel.SBObject.elementArrayWithCode",
                  [SBObject instancesRespondToSelector:@selector(elementArrayWithCode:)] ? 1 : 0,
                  1);
        check_int("sel.SBObject.sendEvent",
                  [SBObject instancesRespondToSelector:@selector(sendEvent:id:parameters:)] ? 1 : 0,
                  1);

        check_int("sel.SBElementArray.objectWithName",
                  [SBElementArray instancesRespondToSelector:@selector(objectWithName:)] ? 1 : 0,
                  1);
        check_int("sel.SBElementArray.objectWithID",
                  [SBElementArray instancesRespondToSelector:@selector(objectWithID:)] ? 1 : 0, 1);
        check_int("sel.SBElementArray.objectAtLocation",
                  [SBElementArray instancesRespondToSelector:@selector(objectAtLocation:)] ? 1 : 0,
                  1);
        check_int(
            "sel.SBElementArray.arrayByApplyingSelector",
            [SBElementArray instancesRespondToSelector:@selector(arrayByApplyingSelector:)] ? 1 : 0,
            1);
        check_int("sel.SBElementArray.arrayByApplyingSelectorWithObject",
                  [SBElementArray
                      instancesRespondToSelector:@selector(arrayByApplyingSelector:withObject:)]
                      ? 1
                      : 0,
                  1);
        check_int("sel.SBElementArray.get",
                  [SBElementArray instancesRespondToSelector:@selector(get)] ? 1 : 0, 1);

        check_int(
            "sel.SBApplication.appWithBundleID",
            [SBApplication respondsToSelector:@selector(applicationWithBundleIdentifier:)] ? 1 : 0,
            1);
        check_int("sel.SBApplication.appWithURL",
                  [SBApplication respondsToSelector:@selector(applicationWithURL:)] ? 1 : 0, 1);
        check_int(
            "sel.SBApplication.appWithPID",
            [SBApplication respondsToSelector:@selector(applicationWithProcessIdentifier:)] ? 1 : 0,
            1);
        check_int("sel.SBApplication.classForScriptingClass",
                  [SBApplication instancesRespondToSelector:@selector(classForScriptingClass:)] ? 1
                                                                                                : 0,
                  1);
        check_int("sel.SBApplication.isRunning",
                  [SBApplication instancesRespondToSelector:@selector(isRunning)] ? 1 : 0, 1);
        check_int("sel.SBApplication.activate",
                  [SBApplication instancesRespondToSelector:@selector(activate)] ? 1 : 0, 1);

        /* 3. SBObject initializers */
        SBObject *o0 = [[SBObject alloc] init];
        SBObject *o1 = [[SBObject alloc] initWithProperties:@{@"name" : @"track"}];
        SBObject *o2 = [[SBObject alloc] initWithData:@"sample"];
        SBObject *o3 = [[SBObject alloc] initWithElementCode:'cobj'
                                                  properties:@{
                                                      @"a" : @1
                                                  }
                                                        data:@"d"];
        check_int("obj.init.nonnil", o0 != nil ? 1 : 0, 1);
        check_int("obj.initWithProperties.nonnil", o1 != nil ? 1 : 0, 1);
        check_int("obj.initWithData.nonnil", o2 != nil ? 1 : 0, 1);
        check_int("obj.initWithElementCode.nonnil", o3 != nil ? 1 : 0, 1);

        /* 4. SBApplication negative & PID construction */
        SBApplication *badBid =
            [SBApplication applicationWithBundleIdentifier:@"com.edenos.nonexistent.app.99999"];
        check_int("app.badBundleID.nil", badBid == nil ? 1 : 0, 1);

        NSURL *badUrl = [NSURL fileURLWithPath:@"/nonexistent/path/NoSuchApp.app"];
        SBApplication *appBadUrl = [SBApplication applicationWithURL:badUrl];
        check_int("app.badFileURL.nil", appBadUrl == nil ? 1 : 0, 1);

        SBApplication *appBadPid = [SBApplication applicationWithProcessIdentifier:999999];
        check_int("app.badPID.nonnil", appBadPid != nil ? 1 : 0, 1);
        check_int("app.badPID.notRunning", appBadPid.isRunning ? 1 : 0, 0);

        SBApplication *appSelfPid = [SBApplication applicationWithProcessIdentifier:getpid()];
        check_int("app.selfPID.nonnil", appSelfPid != nil ? 1 : 0, 1);
        check_int("app.selfPID.isRunning", appSelfPid.isRunning ? 1 : 0, 1);

        /* 5. SBApplication eppc URL defaults & property mutation */
        NSURL *eppcUrl = [NSURL URLWithString:@"eppc://127.0.0.1/NoSuchApp"];
        SBApplication *app = [SBApplication applicationWithURL:eppcUrl];
        check_int("app.eppc.nonnil", app != nil ? 1 : 0, 1);
        check_int("app.eppc.isSBApp", [app isKindOfClass:[SBApplication class]] ? 1 : 0, 1);
        check_int("app.eppc.isSBObject", [app isKindOfClass:[SBObject class]] ? 1 : 0, 1);
        check_int("app.eppc.notRunning", app.isRunning ? 1 : 0, 0);
        check_int("app.eppc.defaultLaunchFlags", (long)app.launchFlags, 0x00100300L);
        check_int("app.eppc.defaultSendMode", (long)app.sendMode, (long)kAEWaitReply);
        check_int("app.eppc.defaultTimeout", app.timeout, (long)kAEDefaultTimeout);
        check_int("app.eppc.defaultDelegateNil", app.delegate == nil ? 1 : 0, 1);
        check_int("app.eppc.defaultLastErrorNil", app.lastError == nil ? 1 : 0, 1);

        app.launchFlags = kLSLaunchDefaults;
        app.sendMode = kAENoReply;
        app.timeout = 120;
        app.delegate = testDel;
        check_int("app.eppc.setLaunchFlags", (long)app.launchFlags, (long)kLSLaunchDefaults);
        check_int("app.eppc.setSendMode", (long)app.sendMode, (long)kAENoReply);
        check_int("app.eppc.setTimeout", app.timeout, 120);
        check_int("app.eppc.setDelegate", app.delegate == testDel ? 1 : 0, 1);
        app.delegate = nil;
        check_int("app.eppc.clearDelegate", app.delegate == nil ? 1 : 0, 1);

        Class missingCls = [app classForScriptingClass:@"NonexistentScriptingClass999"];
        check_int("app.eppc.classForScriptingClassNil", missingCls == Nil ? 1 : 0, 1);

        /* 6. SBObject glue references & SBElementArray lookups */
        SBObject *prop1 = [app propertyWithCode:'pnam'];
        check_int("glue.propWithCode.nonnil", prop1 != nil ? 1 : 0, 1);
        check_int("glue.propWithCode.isSBObject", [prop1 isKindOfClass:[SBObject class]] ? 1 : 0,
                  1);

        SBObject *prop2 = [app propertyWithClass:[SBObject class] code:'pnam'];
        check_int("glue.propWithClass.nonnil", prop2 != nil ? 1 : 0, 1);
        check_int("glue.propWithClass.isSBObject", [prop2 isKindOfClass:[SBObject class]] ? 1 : 0,
                  1);

        SBElementArray *elems = [app elementArrayWithCode:'docu'];
        check_int("glue.elemArray.nonnil", elems != nil ? 1 : 0, 1);
        check_int("glue.elemArray.isSBElementArray",
                  [elems isKindOfClass:[SBElementArray class]] ? 1 : 0, 1);
        check_int("glue.elemArray.isNSMutableArray",
                  [elems isKindOfClass:[NSMutableArray class]] ? 1 : 0, 1);

        SBObject *byName = [elems objectWithName:@"Alpha"];
        SBObject *byID = [elems objectWithID:@42];
        SBObject *byLoc = [elems objectAtLocation:@0];
        check_int("elem.objectWithName.nonnil", byName != nil ? 1 : 0, 1);
        check_int("elem.objectWithName.isSBObject", [byName isKindOfClass:[SBObject class]] ? 1 : 0,
                  1);
        check_int("elem.objectWithID.nonnil", byID != nil ? 1 : 0, 1);
        check_int("elem.objectWithID.isSBObject", [byID isKindOfClass:[SBObject class]] ? 1 : 0, 1);
        check_int("elem.objectAtLocation.nonnil", byLoc != nil ? 1 : 0, 1);
        check_int("elem.objectAtLocation.isSBObject",
                  [byLoc isKindOfClass:[SBObject class]] ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VLC-SCRIPTINGBRIDGE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
