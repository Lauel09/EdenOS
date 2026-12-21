/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-NLP-3-modeld-fm-probe.m -- Guest verification probe for P8-NLP-3:
 *   --phase disabled : verifies strict opt-in default without spawning eden-modeld
 *   --phase enabled  : verifies streaming generation, GBNF JSON-Schema conformance,
 *                      FMTool callback round-trip, 2 GiB low-RAM graceful refusal,
 *                      and opt-in loopback HTTP (127.0.0.1:11435) gating.
 */

#import <Foundation/Foundation.h>
#import <FoundationModels/FoundationModels.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char *name, const char *detail) {
    if (cond) {
        g_pass++;
        printf("PASS: %s%s%s\n", name, detail ? " -- " : "", detail ? detail : "");
    } else {
        g_fail++;
        printf("FAIL: %s%s%s\n", name, detail ? " -- " : "", detail ? detail : "");
    }
    fflush(stdout);
}

static bool is_modeld_running(void) {
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL };
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0) return false;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs) return false;
    bool found = false;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) == 0) {
        size_t n = sz / sizeof(struct kinfo_proc);
        for (size_t i = 0; i < n; i++) {
            if (strcmp(procs[i].kp_proc.p_comm, "eden-modeld") == 0) {
                found = true;
                break;
            }
        }
    }
    free(procs);
    return found;
}

static int http_request_loopback(int port, const char *req, char *out_buf, size_t out_sz) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = { 30, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -2; /* connection refused / closed */
    }
    if (req) {
        size_t len = strlen(req);
        (void)send(fd, req, len, 0);
    }
    size_t total = 0;
    if (out_buf && out_sz > 1) {
        while (total + 1 < out_sz) {
            ssize_t n = recv(fd, out_buf + total, out_sz - 1 - total, 0);
            if (n <= 0) break;
            total += (size_t)n;
        }
        out_buf[total] = '\0';
    }
    close(fd);
    return (int)total;
}

static int run_disabled_phase(void) {
    @autoreleasepool {
        printf("=== P8-NLP-3 PROBE (phase=disabled) ===\n");
        check(!is_modeld_running(), "disabled.zero_idle_before", "eden-modeld not running at boot");

        FMSystemLanguageModel *mdl = [FMSystemLanguageModel defaultModel];
        check(mdl.isAvailable == NO, "disabled.model_unavailable", "isAvailable == NO");
        check(mdl.availability == FMModelAvailabilityUnavailable,
              "disabled.availability_enum", "FMModelAvailabilityUnavailable");
        check(mdl.availabilityReason == FMModelUnavailabilityReasonAppleIntelligenceNotEnabled,
              "disabled.availability_reason", "AppleIntelligenceNotEnabled");
        check(FMIsAvailable() == false, "disabled.c_abi_unavailable", "FMIsAvailable() == false");

        FMLanguageModelSession *sess = [[[FMLanguageModelSession alloc]
            initWithModel:mdl instructions:nil tools:nil] autorelease];
        NSError *err = nil;
        NSString *resp = [sess respondToPrompt:@"Hello" options:nil error:&err];
        check(resp == nil && err != nil &&
              [err.domain isEqualToString:FMErrorDomain] &&
              err.code == FMErrorNotEnabled,
              "disabled.respond_refused",
              err ? [[err localizedDescription] UTF8String] : "nil error");

        /* CRITICAL: verify calling availability + respondToPrompt did NOT spawn eden-modeld */
        check(!is_modeld_running(), "disabled.zero_idle_after",
              "eden-modeld still not running after disabled API calls");

        printf("FAILS=%d PASSES=%d\n", g_fail, g_pass);
        return g_fail == 0 ? 0 : 1;
    }
}

static int run_enabled_phase(void) {
    @autoreleasepool {
        printf("=== P8-NLP-3 PROBE (phase=enabled) ===\n");

        FMSystemLanguageModel *mdl = [FMSystemLanguageModel defaultModel];
        check(mdl.isAvailable == YES, "enabled.model_available", "isAvailable == YES");
        check(FMIsAvailable() == true, "enabled.c_abi_available", "FMIsAvailable() == true");

        /* 1. Streaming token generation */
        FMLanguageModelSession *streamSess = [[[FMLanguageModelSession alloc]
            initWithModel:mdl instructions:@"Be concise." tools:nil] autorelease];
        FMGenerationOptions *opts = [FMGenerationOptions defaultOptions];
        opts.maxTokens = 16;
        opts.temperature = 0.0;

        __block NSInteger streamedCount = 0;
        __block NSMutableString *streamedAccum = [[NSMutableString alloc] init];
        NSError *err = nil;
        NSString *streamResp = [streamSess streamResponseToPrompt:@"Once upon a time"
                                                          options:opts
                                                          onToken:^(NSString *token, NSInteger index) {
                                                              (void)index;
                                                              streamedCount++;
                                                              [streamedAccum appendString:token];
                                                          }
                                                            error:&err];
        char sbuf[128];
        snprintf(sbuf, sizeof(sbuf), "streamed=%ld len=%lu",
                 (long)streamedCount, (unsigned long)[streamResp length]);
        check(streamResp != nil && [streamResp length] > 0 && streamedCount > 0,
              "enabled.streaming_generation", sbuf);
        [streamedAccum release];

        /* 2. GBNF JSON-Schema constrained generation */
        FMDynamicGenerationSchema *schema = [FMDynamicGenerationSchema
            objectSchemaWithOrderedKeys:@[@"name", @"count"]
                             properties:@{
                                 @"name": [FMDynamicGenerationSchema stringSchema],
                                 @"count": [FMDynamicGenerationSchema integerSchema],
                             }
                               required:@[@"name", @"count"]];

        FMGenerationOptions *jsonOpts = [FMGenerationOptions defaultOptions];
        jsonOpts.maxTokens = 64;
        jsonOpts.temperature = 0.0;
        err = nil;
        NSString *jsonResp = [streamSess respondToPrompt:@"Return a name and count."
                                                  schema:schema
                                                 options:jsonOpts
                                                   error:&err];
        printf("INFO: GBNF JSON output: %s\n", jsonResp ? [jsonResp UTF8String] : "(nil)");
        BOOL jsonValid = NO;
        if (jsonResp && [jsonResp length] > 0) {
            NSData *jdata = [jsonResp dataUsingEncoding:NSUTF8StringEncoding];
            NSError *jerr = nil;
            id parsed = [NSJSONSerialization JSONObjectWithData:jdata options:0 error:&jerr];
            if ([parsed isKindOfClass:[NSDictionary class]]) {
                id nameVal = [parsed objectForKey:@"name"];
                id countVal = [parsed objectForKey:@"count"];
                if ([nameVal isKindOfClass:[NSString class]] &&
                    [(NSString *)nameVal length] > 0 &&
                    [countVal isKindOfClass:[NSNumber class]]) {
                    jsonValid = YES;
                }
            }
        }
        check(jsonValid, "enabled.gbnf_json_schema_conformance",
              jsonResp ? [jsonResp UTF8String] : "nil");

        /* 3. FMTool callback round-trip */
        __block BOOL toolCalled = NO;
        __block NSString *capturedComponent = nil;
        FMDynamicGenerationSchema *toolParams = [FMDynamicGenerationSchema
            objectSchemaWithOrderedKeys:@[@"component"]
                             properties:@{ @"component": [FMDynamicGenerationSchema stringSchema] }
                               required:@[@"component"]];
        FMBlockTool *verTool = [[[FMBlockTool alloc]
            initWithName:@"get_version"
             description:@"Returns EdenOS component version"
        parametersSchema:toolParams
                 handler:^NSString *(NSDictionary *arguments, NSError **terr) {
                     (void)terr;
                     toolCalled = YES;
                     id c = [arguments objectForKey:@"component"];
                     capturedComponent = [c isKindOfClass:[NSString class]] ? [c copy] : [@"unknown" copy];
                     return @"EdenOS-1.0-P8-NLP-3";
                 }] autorelease];

        FMLanguageModelSession *toolSess = [[[FMLanguageModelSession alloc]
            initWithModel:mdl instructions:@"Use tools when helpful." tools:@[verTool]] autorelease];
        FMGenerationOptions *toolOpts = [FMGenerationOptions defaultOptions];
        toolOpts.maxTokens = 128;
        err = nil;
        NSString *toolResp = [toolSess respondToPrompt:@"Check the version."
                                               options:toolOpts
                                                 error:&err];
        BOOL hasToolCall = NO, hasToolOutput = NO;
        for (FMTranscriptEntry *e in toolSess.transcript) {
            if ([e.role isEqualToString:@"tool_call"]) hasToolCall = YES;
            if ([e.role isEqualToString:@"tool_output"]) hasToolOutput = YES;
        }
        check(toolCalled && hasToolCall && hasToolOutput && toolResp != nil && [toolResp length] > 0,
              "enabled.fmtool_roundtrip",
              capturedComponent ? [capturedComponent UTF8String] : "not called");
        [capturedComponent release];

        /* 4. 2 GiB Low-RAM Graceful Refusal */
        FMGenerationOptions *oomOpts = [FMGenerationOptions defaultOptions];
        oomOpts.maxTokens = 8;
        oomOpts.memoryBudgetOverrideBytes = 3ULL * 1024ULL * 1024ULL * 1024ULL; /* 3 GiB > 2 GiB guest */
        err = nil;
        NSString *oomResp = [streamSess respondToPrompt:@"Oversized budget test"
                                                options:oomOpts
                                                  error:&err];
        check(oomResp == nil && err != nil &&
              [err.domain isEqualToString:FMErrorDomain] &&
              err.code == FMErrorInsufficientMemory,
              "enabled.low_ram_graceful_refusal",
              err ? [[err localizedDescription] UTF8String] : "nil error");

        /* Confirm daemon is STILL healthy after refusal */
        err = nil;
        NSString *afterOom = [streamSess respondToPrompt:@"Still alive?" options:opts error:&err];
        check(afterOom != nil && [afterOom length] > 0,
              "enabled.daemon_healthy_after_refusal", "subsequent inference succeeded");

        /* 5. Opt-in Loopback HTTP API gating (127.0.0.1:11435) */
        char hbuf[4096];
        int rcClosed = http_request_loopback(11435, "GET /v1/models HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
                                             hbuf, sizeof(hbuf));
        check(rcClosed == -2, "enabled.http_closed_by_default", "127.0.0.1:11435 refused while http=false");

        int sysRc = system("/usr/bin/eden-ai-ctl http enable");
        check(sysRc == 0, "enabled.http_enable_cmd", "eden-ai-ctl http enable rc=0");
        usleep(150000);

        memset(hbuf, 0, sizeof(hbuf));
        int rcModels = http_request_loopback(11435, "GET /v1/models HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
                                             hbuf, sizeof(hbuf));
        check(rcModels > 0 && strstr(hbuf, "200 OK") != NULL && strstr(hbuf, "stories260K.gguf") != NULL,
              "enabled.http_v1_models", rcModels > 0 ? "200 OK + stories260K.gguf" : "connect failed");

        const char *chatBody = "{\"model\":\"stories260K.gguf\",\"prompt\":\"Hi\",\"max_tokens\":8}";
        char chatReq[512];
        snprintf(chatReq, sizeof(chatReq),
                 "POST /v1/chat/completions HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                 "Content-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
                 strlen(chatBody), chatBody);
        memset(hbuf, 0, sizeof(hbuf));
        int rcChat = http_request_loopback(11435, chatReq, hbuf, sizeof(hbuf));
        check(rcChat > 0 && strstr(hbuf, "200 OK") != NULL && strstr(hbuf, "chat.completion") != NULL,
              "enabled.http_v1_chat_completions", rcChat > 0 ? "200 OK + chat.completion" : "failed");

        sysRc = system("/usr/bin/eden-ai-ctl http disable");
        check(sysRc == 0, "enabled.http_disable_cmd", "eden-ai-ctl http disable rc=0");
        usleep(150000);

        int rcClosedAfter = http_request_loopback(11435, "GET /v1/models HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
                                                  hbuf, sizeof(hbuf));
        check(rcClosedAfter == -2, "enabled.http_closed_after_disable", "127.0.0.1:11435 refused again");

        printf("FAILS=%d PASSES=%d\n", g_fail, g_pass);
        return g_fail == 0 ? 0 : 1;
    }
}

int main(int argc, char **argv) {
    const char *phase = "enabled";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--phase") == 0 && i + 1 < argc) {
            phase = argv[++i];
        }
    }
    if (strcmp(phase, "disabled") == 0) {
        return run_disabled_phase();
    }
    return run_enabled_phase();
}
