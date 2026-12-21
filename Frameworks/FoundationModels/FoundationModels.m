/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * FoundationModels.m -- EdenOS Apple-compatible FoundationModels.framework
 * implementation backed by lazy-activated eden-modeld over XPC.
 */

#import "FoundationModels.h"
#include "eden_modeld_proto.h"

#include <dirent.h>
#include <dispatch/dispatch.h>
#include <sys/stat.h>
#include <xpc/xpc.h>

NSString * const FMErrorDomain = @"com.apple.FoundationModels.ErrorDomain";

static NSString *fm_string_from_cstr(const char *s) {
    if (!s) return @"";
    NSString *u = [NSString stringWithUTF8String:s];
    if (u) return u;
    NSString *l = [NSString stringWithCString:s encoding:NSISOLatin1StringEncoding];
    return l ?: @"";
}

static NSError *fm_make_error(FMErrorCode code, NSString *desc) {
    NSDictionary *info = @{ NSLocalizedDescriptionKey: desc ?: @"FoundationModels error" };
    return [NSError errorWithDomain:FMErrorDomain code:code userInfo:info];
}

static FMErrorCode fm_map_daemon_error(int64_t daemon_code) {
    switch (daemon_code) {
        case EDEN_AI_ERR_NOT_ENABLED:         return FMErrorNotEnabled;
        case EDEN_AI_ERR_INSUFFICIENT_MEMORY: return FMErrorInsufficientMemory;
        case EDEN_AI_ERR_MODEL_NOT_FOUND:     return FMErrorModelNotReady;
        case EDEN_AI_ERR_GRAMMAR_INVALID:     return FMErrorInvalidSchema;
        case EDEN_AI_ERR_DAEMON_UNAVAILABLE:  return FMErrorDaemonUnavailable;
        default:                              return FMErrorInferenceFailed;
    }
}

/* Pure in-process check for local GGUF models -- NEVER spawns eden-modeld */
static BOOL fm_dir_has_gguf(const char *dir) {
    DIR *dp = opendir(dir);
    if (!dp) return NO;
    struct dirent *de;
    BOOL found = NO;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        size_t len = strlen(de->d_name);
        if (len >= 5 && strcmp(de->d_name + len - 5, ".gguf") == 0) {
            char full[1024];
            snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
            struct stat st;
            if (stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
                found = YES;
                break;
            }
        }
    }
    closedir(dp);
    return found;
}

static BOOL fm_has_any_local_model(NSString *specificName) {
    if (specificName && [specificName length] > 0 && [specificName hasPrefix:@"/"]) {
        struct stat st;
        return (stat([specificName UTF8String], &st) == 0 && S_ISREG(st.st_mode)) ? YES : NO;
    }
    if (fm_dir_has_gguf(EDEN_AI_MODELS_SYSTEM_DIR)) return YES;
    const char *home = getenv("HOME");
    if (home && *home) {
        char udir[1024];
        snprintf(udir, sizeof(udir), "%s/Library/Application Support/EdenAI/models", home);
        if (fm_dir_has_gguf(udir)) return YES;
    }
    return NO;
}

static NSString *fm_json_escape(NSString *s) {
    if (!s) return @"";
    NSMutableString *out = [NSMutableString stringWithCapacity:[s length] + 8];
    NSUInteger n = [s length];
    for (NSUInteger i = 0; i < n; i++) {
        unichar c = [s characterAtIndex:i];
        switch (c) {
            case '"':  [out appendString:@"\\\""]; break;
            case '\\': [out appendString:@"\\\\"]; break;
            case '\n': [out appendString:@"\\n"]; break;
            case '\r': [out appendString:@"\\r"]; break;
            case '\t': [out appendString:@"\\t"]; break;
            default:   [out appendFormat:@"%C", c]; break;
        }
    }
    return out;
}

/* ==================== FMDynamicGenerationSchema ==================== */

@interface FMDynamicGenerationSchema () {
    NSString *_schemaType;
    NSArray *_enumValues;
    FMDynamicGenerationSchema *_itemSchema;
    NSArray *_orderedKeys;
    NSDictionary *_properties;
    NSArray *_required;
}
@end

@implementation FMDynamicGenerationSchema

@synthesize schemaType = _schemaType;

- (void)dealloc {
    [_schemaType release];
    [_enumValues release];
    [_itemSchema release];
    [_orderedKeys release];
    [_properties release];
    [_required release];
    [super dealloc];
}

+ (instancetype)stringSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"string" copy];
    return s;
}

+ (instancetype)integerSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"integer" copy];
    return s;
}

+ (instancetype)numberSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"number" copy];
    return s;
}

+ (instancetype)booleanSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"boolean" copy];
    return s;
}

+ (instancetype)nullSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"null" copy];
    return s;
}

+ (instancetype)enumSchemaWithValues:(NSArray *)values {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"string" copy];
    s->_enumValues = [values copy];
    return s;
}

+ (instancetype)arraySchemaWithItems:(FMDynamicGenerationSchema *)itemSchema {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"array" copy];
    s->_itemSchema = [itemSchema retain];
    return s;
}

+ (instancetype)objectSchemaWithProperties:(NSDictionary *)properties
                                  required:(NSArray *)required {
    NSArray *keys = [[properties allKeys] sortedArrayUsingSelector:@selector(compare:)];
    return [self objectSchemaWithOrderedKeys:keys properties:properties required:required];
}

+ (instancetype)objectSchemaWithOrderedKeys:(NSArray *)keys
                                 properties:(NSDictionary *)properties
                                   required:(NSArray *)required {
    FMDynamicGenerationSchema *s = [[[self alloc] init] autorelease];
    s->_schemaType = [@"object" copy];
    s->_orderedKeys = [keys copy];
    s->_properties = [properties copy];
    s->_required = [required copy];
    return s;
}

- (NSString *)toJSONSchemaString {
    if (_enumValues && [_enumValues count] > 0) {
        NSMutableString *ms = [NSMutableString stringWithString:@"{\"type\":\"string\",\"enum\":["];
        for (NSUInteger i = 0; i < [_enumValues count]; i++) {
            if (i > 0) [ms appendString:@","];
            [ms appendFormat:@"\"%@\"", fm_json_escape([_enumValues objectAtIndex:i])];
        }
        [ms appendString:@"]}"];
        return ms;
    }
    if ([_schemaType isEqualToString:@"array"]) {
        NSString *item = _itemSchema ? [_itemSchema toJSONSchemaString] : @"{\"type\":\"string\"}";
        return [NSString stringWithFormat:@"{\"type\":\"array\",\"items\":%@}", item];
    }
    if ([_schemaType isEqualToString:@"object"]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"{\"type\":\"object\",\"properties\":{"];
        NSArray *keys = _orderedKeys ?: [_properties allKeys];
        for (NSUInteger i = 0; i < [keys count]; i++) {
            NSString *k = [keys objectAtIndex:i];
            FMDynamicGenerationSchema *ps = [_properties objectForKey:k];
            if (!ps) continue;
            if (i > 0) [ms appendString:@","];
            [ms appendFormat:@"\"%@\":%@", fm_json_escape(k), [ps toJSONSchemaString]];
        }
        [ms appendString:@"}"];
        if (_required && [_required count] > 0) {
            [ms appendString:@",\"required\":["];
            for (NSUInteger i = 0; i < [_required count]; i++) {
                if (i > 0) [ms appendString:@","];
                [ms appendFormat:@"\"%@\"", fm_json_escape([_required objectAtIndex:i])];
            }
            [ms appendString:@"]"];
        }
        [ms appendString:@"}"];
        return ms;
    }
    return [NSString stringWithFormat:@"{\"type\":\"%@\"}", _schemaType ?: @"string"];
}

@end

/* ==================== FMBlockTool ==================== */

@interface FMBlockTool () {
    NSString *_name;
    NSString *_toolDescription;
    FMDynamicGenerationSchema *_parametersSchema;
    FMToolCallBlock _handler;
}
@end

@implementation FMBlockTool

@synthesize name = _name;
@synthesize toolDescription = _toolDescription;
@synthesize parametersSchema = _parametersSchema;

- (instancetype)initWithName:(NSString *)name
                 description:(NSString *)toolDescription
            parametersSchema:(FMDynamicGenerationSchema *)parametersSchema
                     handler:(FMToolCallBlock)handler {
    self = [super init];
    if (self) {
        _name = [name copy];
        _toolDescription = [toolDescription copy];
        _parametersSchema = [parametersSchema retain];
        _handler = [handler copy];
    }
    return self;
}

- (void)dealloc {
    [_name release];
    [_toolDescription release];
    [_parametersSchema release];
    [_handler release];
    [super dealloc];
}

- (NSString *)callWithArguments:(NSDictionary *)arguments error:(NSError **)error {
    if (!_handler) {
        if (error) *error = fm_make_error(FMErrorToolFailed, @"Tool has no handler");
        return nil;
    }
    return _handler(arguments ?: @{}, error);
}

@end

/* ==================== FMGenerationOptions ==================== */

@implementation FMGenerationOptions

- (instancetype)init {
    self = [super init];
    if (self) {
        _maxTokens = 64;
        _temperature = 0.0;
        _contextLength = 512;
        _memoryBudgetOverrideBytes = 0;
    }
    return self;
}

+ (instancetype)defaultOptions {
    return [[[self alloc] init] autorelease];
}

@end

/* ==================== FMTranscriptEntry ==================== */

@implementation FMTranscriptEntry

- (instancetype)initWithRole:(NSString *)role content:(NSString *)content {
    self = [super init];
    if (self) {
        _role = [role copy];
        _content = [content copy];
    }
    return self;
}

- (void)dealloc {
    [_role release];
    [_content release];
    [super dealloc];
}

@end

/* ==================== FMSystemLanguageModel ==================== */

@interface FMSystemLanguageModel () {
    NSString *_modelName;
}
@end

@implementation FMSystemLanguageModel

@synthesize modelName = _modelName;

- (instancetype)initWithModelName:(NSString *)modelName {
    self = [super init];
    if (self) {
        _modelName = [modelName copy];
    }
    return self;
}

- (void)dealloc {
    [_modelName release];
    [super dealloc];
}

+ (instancetype)defaultModel {
    return [[[self alloc] initWithModelName:nil] autorelease];
}

+ (instancetype)modelWithName:(NSString *)modelName {
    return [[[self alloc] initWithModelName:modelName] autorelease];
}

- (FMModelUnavailabilityReason)availabilityReason {
    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    if (!prefs.enabled) {
        return FMModelUnavailabilityReasonAppleIntelligenceNotEnabled;
    }
    if (!fm_has_any_local_model(_modelName)) {
        return FMModelUnavailabilityReasonModelNotReady;
    }
    return FMModelUnavailabilityReasonNone;
}

- (FMModelAvailability)availability {
    return ([self availabilityReason] == FMModelUnavailabilityReasonNone)
               ? FMModelAvailabilityAvailable
               : FMModelAvailabilityUnavailable;
}

- (BOOL)isAvailable {
    return [self availability] == FMModelAvailabilityAvailable;
}

- (BOOL)supportsLocale:(NSLocale *)locale {
    (void)locale;
    return [self isAvailable];
}

@end

/* ==================== FMLanguageModelSession ==================== */

@interface FMLanguageModelSession () {
    FMSystemLanguageModel *_model;
    NSString *_instructions;
    NSArray *_tools;
    NSMutableArray *_transcript;
}
@end

@implementation FMLanguageModelSession

@synthesize model = _model;
@synthesize instructions = _instructions;
@synthesize tools = _tools;

- (instancetype)init {
    return [self initWithModel:[FMSystemLanguageModel defaultModel] instructions:nil tools:nil];
}

- (instancetype)initWithModel:(FMSystemLanguageModel *)model
                 instructions:(NSString *)instructions
                        tools:(NSArray *)tools {
    self = [super init];
    if (self) {
        _model = [(model ?: [FMSystemLanguageModel defaultModel]) retain];
        _instructions = [instructions copy];
        _tools = [(tools ?: @[]) copy];
        _transcript = [[NSMutableArray alloc] init];
        if (_instructions && [_instructions length] > 0) {
            FMTranscriptEntry *e = [[FMTranscriptEntry alloc] initWithRole:@"instructions" content:_instructions];
            [_transcript addObject:e];
            [e release];
        }
    }
    return self;
}

- (void)dealloc {
    [_model release];
    [_instructions release];
    [_tools release];
    [_transcript release];
    [super dealloc];
}

- (NSArray *)transcript {
    return [[_transcript copy] autorelease];
}

- (NSString *)_invokeDaemonPrompt:(NSString *)prompt
                       jsonSchema:(NSString *)jsonSchema
                          options:(FMGenerationOptions *)options
                          onToken:(FMTokenStreamBlock)onToken
                            error:(NSError **)error {
    /* STRICT OPT-IN GATE: check locally BEFORE touching XPC so disabled mode
     * never spawns eden-modeld or allocates model RAM. */
    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    if (!prefs.enabled) {
        if (error) {
            *error = fm_make_error(FMErrorNotEnabled,
                                   @"Local AI is disabled by default. Enable with 'eden-ai-ctl enable'.");
        }
        return nil;
    }

    FMGenerationOptions *opts = options ?: [FMGenerationOptions defaultOptions];

    dispatch_queue_t q = dispatch_queue_create("org.edenos.fm.xpc", DISPATCH_QUEUE_SERIAL);
    xpc_connection_t conn = xpc_connection_create_mach_service(EDEN_MODELD_MACH_SERVICE, q, 0);
    if (!conn) {
        dispatch_release(q);
        if (error) {
            *error = fm_make_error(FMErrorDaemonUnavailable, @"Failed to connect to org.edenos.modeld");
        }
        return nil;
    }

    FMTokenStreamBlock cb_copy = onToken ? [onToken copy] : nil;
    __block NSString *streamResult = nil;
    __block NSError *streamErr = nil;
    dispatch_semaphore_t doneSem = cb_copy ? dispatch_semaphore_create(0) : NULL;

    xpc_connection_set_event_handler(conn, ^(xpc_object_t event) {
        xpc_type_t et = xpc_get_type(event);
        if (et == XPC_TYPE_DICTIONARY) {
            const char *etype = xpc_dictionary_get_string(event, "type");
            if (etype && strcmp(etype, "token") == 0 && cb_copy) {
                const char *tok = xpc_dictionary_get_string(event, "token");
                int64_t idx = xpc_dictionary_get_int64(event, "index");
                if (tok && *tok) {
                    NSString *nsTok = fm_string_from_cstr(tok);
                    if ([nsTok length] > 0) cb_copy(nsTok, (NSInteger)idx);
                }
            } else if (etype && strcmp(etype, "done") == 0 && doneSem) {
                bool ok = xpc_dictionary_get_bool(event, "ok");
                if (!ok) {
                    int64_t ecode = xpc_dictionary_get_int64(event, "error_code");
                    const char *emsg = xpc_dictionary_get_string(event, "error");
                    NSString *nsErr = emsg ? fm_string_from_cstr(emsg) : @"Inference failed";
                    streamErr = [fm_make_error(fm_map_daemon_error(ecode), nsErr) retain];
                } else {
                    const char *txt = xpc_dictionary_get_string(event, "text");
                    streamResult = [fm_string_from_cstr(txt) copy];
                }
                dispatch_semaphore_signal(doneSem);
            }
        } else if (et == XPC_TYPE_ERROR && doneSem) {
            if (!streamResult && !streamErr) {
                streamErr = [fm_make_error(FMErrorDaemonUnavailable, @"XPC stream interrupted") retain];
            }
            dispatch_semaphore_signal(doneSem);
        }
    });
    xpc_connection_resume(conn);

    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "generate");
    if (_model.modelName && [_model.modelName length] > 0) {
        xpc_dictionary_set_string(msg, "model", [_model.modelName UTF8String]);
    }
    xpc_dictionary_set_string(msg, "prompt", [prompt UTF8String]);
    if (_instructions && [_instructions length] > 0) {
        xpc_dictionary_set_string(msg, "system_prompt", [_instructions UTF8String]);
    }
    if (jsonSchema && [jsonSchema length] > 0) {
        xpc_dictionary_set_string(msg, "json_schema", [jsonSchema UTF8String]);
    }
    xpc_dictionary_set_int64(msg, "max_tokens", (int64_t)opts.maxTokens);
    xpc_dictionary_set_double(msg, "temperature", opts.temperature);
    xpc_dictionary_set_uint64(msg, "n_ctx", (uint64_t)opts.contextLength);
    if (opts.memoryBudgetOverrideBytes > 0) {
        xpc_dictionary_set_uint64(msg, "budget_override_bytes", opts.memoryBudgetOverrideBytes);
    }
    xpc_dictionary_set_bool(msg, "stream", cb_copy != nil);

    NSString *result = nil;
    if (cb_copy != nil) {
        xpc_connection_send_message(conn, msg);
        xpc_release(msg);
        long waited = dispatch_semaphore_wait(doneSem, dispatch_time(DISPATCH_TIME_NOW, 60LL * NSEC_PER_SEC));
        if (waited != 0) {
            if (error) *error = fm_make_error(FMErrorDaemonUnavailable, @"Timed out waiting for stream");
        } else if (streamErr) {
            if (error) *error = [streamErr autorelease];
            else [streamErr release];
        } else {
            result = [streamResult autorelease];
        }
        dispatch_release(doneSem);
    } else {
        xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, msg);
        xpc_release(msg);

        if (!reply || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
            if (error) {
                *error = fm_make_error(FMErrorDaemonUnavailable, @"No reply from eden-modeld");
            }
        } else {
            bool ok = xpc_dictionary_get_bool(reply, "ok");
            if (!ok) {
                int64_t ecode = xpc_dictionary_get_int64(reply, "error_code");
                const char *emsg = xpc_dictionary_get_string(reply, "error");
                NSString *nsErr = emsg ? fm_string_from_cstr(emsg) : @"Inference failed";
                if (error) *error = fm_make_error(fm_map_daemon_error(ecode), nsErr);
            } else {
                const char *txt = xpc_dictionary_get_string(reply, "text");
                result = fm_string_from_cstr(txt);
            }
            xpc_release(reply);
        }
    }

    xpc_connection_cancel(conn);
    xpc_release(conn);
    dispatch_release(q);
    [cb_copy release];
    return result;
}

- (NSString *)_runWithToolsIfNeeded:(NSString *)prompt
                         jsonSchema:(NSString *)jsonSchema
                            options:(FMGenerationOptions *)options
                            onToken:(FMTokenStreamBlock)onToken
                              error:(NSError **)error {
    FMTranscriptEntry *pe = [[FMTranscriptEntry alloc] initWithRole:@"prompt" content:prompt ?: @""];
    [_transcript addObject:pe];
    [pe release];

    NSString *effectivePrompt = prompt ?: @"";

    /* If tools are registered and caller did not override with a custom JSON schema,
     * execute a GBNF-constrained tool-call round-trip first. */
    if ([_tools count] > 0 && (!jsonSchema || [jsonSchema length] == 0)) {
        NSMutableArray *toolNames = [NSMutableArray arrayWithCapacity:[_tools count]];
        for (id<FMTool> t in _tools) {
            if (t.name) [toolNames addObject:t.name];
        }
        id<FMTool> primaryTool = [_tools objectAtIndex:0];
        FMDynamicGenerationSchema *argsSchema =
            primaryTool.parametersSchema ?: [FMDynamicGenerationSchema objectSchemaWithProperties:@{} required:nil];
        FMDynamicGenerationSchema *toolCallSchema = [FMDynamicGenerationSchema
            objectSchemaWithOrderedKeys:@[@"tool", @"arguments"]
                             properties:@{
                                 @"tool": [FMDynamicGenerationSchema enumSchemaWithValues:toolNames],
                                 @"arguments": argsSchema,
                             }
                               required:@[@"tool", @"arguments"]];

        FMGenerationOptions *tcOpts = [FMGenerationOptions defaultOptions];
        if (options) {
            tcOpts.maxTokens = options.maxTokens < 128 ? 128 : options.maxTokens;
            tcOpts.temperature = options.temperature;
            tcOpts.contextLength = options.contextLength;
            tcOpts.memoryBudgetOverrideBytes = options.memoryBudgetOverrideBytes;
        } else {
            tcOpts.maxTokens = 128;
        }

        NSError *tcErr = nil;
        NSString *tcJSON = [self _invokeDaemonPrompt:effectivePrompt
                                          jsonSchema:[toolCallSchema toJSONSchemaString]
                                             options:tcOpts
                                             onToken:nil
                                               error:&tcErr];
        if (!tcJSON) {
            if (error) *error = tcErr;
            return nil;
        }

        FMTranscriptEntry *tce = [[FMTranscriptEntry alloc] initWithRole:@"tool_call" content:tcJSON];
        [_transcript addObject:tce];
        [tce release];

        NSData *jdata = [tcJSON dataUsingEncoding:NSUTF8StringEncoding];
        id parsed = jdata ? [NSJSONSerialization JSONObjectWithData:jdata options:0 error:nil] : nil;
        if ([parsed isKindOfClass:[NSDictionary class]]) {
            NSString *chosenName = [parsed objectForKey:@"tool"];
            NSDictionary *args = [parsed objectForKey:@"arguments"];
            if (![args isKindOfClass:[NSDictionary class]]) args = @{};

            id<FMTool> targetTool = primaryTool;
            for (id<FMTool> t in _tools) {
                if ([t.name isEqualToString:chosenName]) {
                    targetTool = t;
                    break;
                }
            }
            NSError *callErr = nil;
            NSString *toolOutput = [targetTool callWithArguments:args error:&callErr];
            if (!toolOutput) {
                if (error) *error = callErr ?: fm_make_error(FMErrorToolFailed, @"Tool execution failed");
                return nil;
            }
            FMTranscriptEntry *toe = [[FMTranscriptEntry alloc] initWithRole:@"tool_output" content:toolOutput];
            [_transcript addObject:toe];
            [toe release];

            effectivePrompt = [NSString stringWithFormat:@"%@\nTool(%@) result: %@",
                               effectivePrompt, targetTool.name, toolOutput];
        }
    }

    NSString *reply = [self _invokeDaemonPrompt:effectivePrompt
                                     jsonSchema:jsonSchema
                                        options:options
                                        onToken:onToken
                                          error:error];
    if (reply) {
        FMTranscriptEntry *re = [[FMTranscriptEntry alloc] initWithRole:@"response" content:reply];
        [_transcript addObject:re];
        [re release];
    }
    return reply;
}

- (NSString *)respondToPrompt:(NSString *)prompt
                      options:(FMGenerationOptions *)options
                        error:(NSError **)error {
    return [self _runWithToolsIfNeeded:prompt jsonSchema:nil options:options onToken:nil error:error];
}

- (NSString *)streamResponseToPrompt:(NSString *)prompt
                             options:(FMGenerationOptions *)options
                             onToken:(FMTokenStreamBlock)onToken
                               error:(NSError **)error {
    return [self _runWithToolsIfNeeded:prompt jsonSchema:nil options:options onToken:onToken error:error];
}

- (NSString *)respondToPrompt:(NSString *)prompt
                   jsonSchema:(NSString *)jsonSchema
                      options:(FMGenerationOptions *)options
                        error:(NSError **)error {
    return [self _runWithToolsIfNeeded:prompt jsonSchema:jsonSchema options:options onToken:nil error:error];
}

- (NSString *)respondToPrompt:(NSString *)prompt
                       schema:(FMDynamicGenerationSchema *)schema
                      options:(FMGenerationOptions *)options
                        error:(NSError **)error {
    NSString *js = schema ? [schema toJSONSchemaString] : nil;
    return [self _runWithToolsIfNeeded:prompt jsonSchema:js options:options onToken:nil error:error];
}

@end

/* ==================== C ABI ==================== */

bool FMIsAvailable(void) {
    @autoreleasepool {
        return [[FMSystemLanguageModel defaultModel] isAvailable] ? true : false;
    }
}

int32_t FMGetAvailabilityReason(void) {
    @autoreleasepool {
        return (int32_t)[[FMSystemLanguageModel defaultModel] availabilityReason];
    }
}

int32_t FMGenerateSimple(const char *model_name,
                         const char *prompt,
                         const char *json_schema,
                         int32_t max_tokens,
                         char **out_text) {
    if (out_text) *out_text = NULL;
    if (!prompt) return EDEN_AI_ERR_INVALID_REQUEST;
    @autoreleasepool {
        FMSystemLanguageModel *mdl = model_name
            ? [FMSystemLanguageModel modelWithName:[NSString stringWithUTF8String:model_name]]
            : [FMSystemLanguageModel defaultModel];
        FMLanguageModelSession *sess = [[[FMLanguageModelSession alloc]
            initWithModel:mdl instructions:nil tools:nil] autorelease];
        FMGenerationOptions *opts = [FMGenerationOptions defaultOptions];
        if (max_tokens > 0) opts.maxTokens = max_tokens;
        NSError *err = nil;
        NSString *pstr = [NSString stringWithUTF8String:prompt];
        NSString *res = NULL;
        if (json_schema && *json_schema) {
            res = [sess respondToPrompt:pstr
                             jsonSchema:[NSString stringWithUTF8String:json_schema]
                                options:opts
                                  error:&err];
        } else {
            res = [sess respondToPrompt:pstr options:opts error:&err];
        }
        if (!res) {
            return err ? (int32_t)err.code : EDEN_AI_ERR_INFERENCE_FAILED;
        }
        if (out_text) {
            *out_text = strdup([res UTF8String]);
        }
        return EDEN_AI_OK;
    }
}
