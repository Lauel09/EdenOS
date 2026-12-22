/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 *
 * Host-first differential parity probe for FND-FOUNDATION-1:
 *   - NSStringFromProtocol
 *   - NSURLAuthenticationMethodClientCertificate / NTLM / Negotiate
 *   - NSURLErrorFailingURLStringErrorKey
 *   - NSScriptCommand
 *   - NSURLFileTypeMappings
 *   - NSExtensionMain
 */

#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>

@interface FndCompatTestScriptCommand : NSScriptCommand
@end

@implementation FndCompatTestScriptCommand
- (id)performDefaultImplementation {
    return @"default_ok";
}
@end

@interface NSURLFileTypeMappings : NSObject
+ (NSURLFileTypeMappings *)sharedMappings;
- (NSString *)MIMETypeForExtension:(NSString *)extension;
- (NSString *)preferredExtensionForMIMEType:(NSString *)mimeType;
- (NSArray *)extensionsForMIMEType:(NSString *)mimeType;
@end

static int gChecks = 0;
static int gFails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    gChecks++;
    const char *act = actual ? [actual UTF8String] : "(nil)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    if (!ok) {
        gFails++;
    }
    printf("CHECK %s: %s\n", key, act);
}

static void check_int(const char *key, long actual, long expected) {
    gChecks++;
    if (actual != expected) {
        gFails++;
    }
    printf("CHECK %s: %ld\n", key, actual);
}

int main(void) {
    @autoreleasepool {
        /* 1. NSStringFromProtocol */
        NSString *protoName = NSStringFromProtocol(@protocol(NSObject));
        check_str("proto_nsobject", protoName, "NSObject");

        Protocol *nullProto = NULL;
        NSString *nullProtoName = NSStringFromProtocol(nullProto);
        check_str("proto_null", nullProtoName, "nil");

        /* 2. URL authentication & error constants */
        check_str("auth_client_cert", NSURLAuthenticationMethodClientCertificate,
                  "NSURLAuthenticationMethodClientCertificate");
        check_str("auth_ntlm", NSURLAuthenticationMethodNTLM, "NSURLAuthenticationMethodNTLM");
        check_str("auth_negotiate", NSURLAuthenticationMethodNegotiate,
                  "NSURLAuthenticationMethodNegotiate");
        check_str("url_err_failing_str", NSURLErrorFailingURLStringErrorKey,
                  "NSErrorFailingURLStringKey");

        /* 3. NSScriptCommand */
        NSScriptCommand *cmd = [[NSScriptCommand alloc] init];
        check_int("script_cmd_alloc", cmd != nil ? 1 : 0, 1);
        check_int("script_cmd_desc_nil", cmd.commandDescription == nil ? 1 : 0, 1);
        check_int("script_cmd_well_formed", cmd.isWellFormed ? 1 : 0, 1);
        check_int("script_cmd_err_default", (long)cmd.scriptErrorNumber, 0);
        check_int("script_cmd_err_str_nil", cmd.scriptErrorString == nil ? 1 : 0, 1);
        check_int("script_cmd_current_nil", [NSScriptCommand currentCommand] == nil ? 1 : 0, 1);

        cmd.scriptErrorNumber = -1708;
        cmd.scriptErrorString = @"test err";
        cmd.directParameter = @"direct_val";
        cmd.arguments = @{@"arg1" : @"val1"};
        check_int("script_cmd_err_set", (long)cmd.scriptErrorNumber, -1708);
        check_str("script_cmd_err_str_set", cmd.scriptErrorString, "test err");
        check_str("script_cmd_direct_param", cmd.directParameter, "direct_val");
        check_str("script_cmd_eval_arg1", [[cmd evaluatedArguments] objectForKey:@"arg1"], "val1");

        [cmd suspendExecution];
        [cmd resumeExecutionWithResult:@"resumed"];

        FndCompatTestScriptCommand *subCmd =
            [[FndCompatTestScriptCommand alloc] initWithCommandDescription:nil];
        id execRes = [subCmd executeCommand];
        check_str("script_cmd_exec_res", execRes, "default_ok");
        check_int("script_cmd_current_after_nil", [NSScriptCommand currentCommand] == nil ? 1 : 0,
                  1);

        /* 4. NSURLFileTypeMappings */
        Class mapCls = NSClassFromString(@"NSURLFileTypeMappings");
        check_int("ftm_class_exists", mapCls != Nil ? 1 : 0, 1);
        id mappings = [mapCls sharedMappings];
        check_int("ftm_shared_nonnull", mappings != nil ? 1 : 0, 1);
        check_int("ftm_singleton", mappings == [mapCls sharedMappings] ? 1 : 0, 1);

        check_str("ftm_mime_html", [mappings MIMETypeForExtension:@"html"], "text/html");
        check_str("ftm_mime_HTML", [mappings MIMETypeForExtension:@"HTML"], "text/html");
        check_str("ftm_mime_png", [mappings MIMETypeForExtension:@"png"], "image/png");
        check_str("ftm_mime_pdf", [mappings MIMETypeForExtension:@"pdf"], "application/pdf");

        NSString *mp4Mime = [mappings MIMETypeForExtension:@"mp4"];
        check_int("ftm_mime_mp4_valid",
                  (mp4Mime == nil || [mp4Mime isEqualToString:@"video/mp4"]) ? 1 : 0, 1);
        NSString *jsonMime = [mappings MIMETypeForExtension:@"json"];
        check_int("ftm_mime_json_valid",
                  (jsonMime == nil || [jsonMime isEqualToString:@"application/json"]) ? 1 : 0, 1);

        check_str("ftm_ext_pdf", [mappings preferredExtensionForMIMEType:@"application/pdf"],
                  "pdf");
        check_str("ftm_ext_html", [mappings preferredExtensionForMIMEType:@"text/html"], "html");
        NSArray *htmlExts = [mappings extensionsForMIMEType:@"text/html"];
        NSArray *pdfExts = [mappings extensionsForMIMEType:@"application/pdf"];
        check_int("ftm_exts_html_has_html", [htmlExts containsObject:@"html"] ? 1 : 0, 1);
        check_int("ftm_exts_pdf_has_pdf", [pdfExts containsObject:@"pdf"] ? 1 : 0, 1);

        /* 5. NSExtensionMain */
        void *extMain = dlsym(RTLD_DEFAULT, "NSExtensionMain");
        check_int("extension_main_dlsym", extMain != NULL ? 1 : 0, 1);
    }

    printf("CHECKS=%d\n", gChecks);
    printf("FAILS=%d\n", gFails);
    printf("HB-FND-FOUNDATION-COMPAT-PROBE-DONE\n");
    return gFails == 0 ? 0 : 1;
}
