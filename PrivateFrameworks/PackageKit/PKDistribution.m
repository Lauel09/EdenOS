/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKDistribution.m -- Distribution XML / PackageInfo parser (libxml2) &
 * sandboxed Distribution JS evaluator (JavaScriptCore.framework).
 */

#import "PKDistribution.h"
#import "PKArchive.h"
#import "PKReceipt.h"

#import <CoreServices/CoreServices.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "LaunchServices.h"

#include <ctype.h>
#include <errno.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

static NSError *pk_dist_error(NSInteger code, NSString *msg) {
    return [NSError errorWithDomain:@"com.apple.PackageKit.Distribution"
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: msg ?: @"Distribution error" }];
}

static NSString *xml_attr_str(xmlNodePtr node, const char *name) {
    xmlChar *v = xmlGetProp(node, (const xmlChar *)name);
    if (!v) return nil;
    NSString *s = [NSString stringWithUTF8String:(const char *)v];
    xmlFree(v);
    return s;
}

static NSString *xml_content_str(xmlNodePtr node) {
    xmlChar *v = xmlNodeGetContent(node);
    if (!v) return @"";
    NSString *s = [NSString stringWithUTF8String:(const char *)v] ?: @"";
    xmlFree(v);
    return s;
}

static BOOL xml_bool_default(NSString *val, BOOL def) {
    if (!val || val.length == 0) return def;
    NSString *low = [val.lowercaseString stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([low isEqualToString:@"true"] || [low isEqualToString:@"yes"] || [low isEqualToString:@"1"]) return YES;
    if ([low isEqualToString:@"false"] || [low isEqualToString:@"no"] || [low isEqualToString:@"0"]) return NO;
    return def;
}

@implementation PKPackageReference
- (instancetype)init {
    self = [super init];
    if (self) {
        _identifier = @"";
        _version = @"1.0";
        _auth = @"root";
        _onConclusion = @"None";
        _subpath = @"";
        _installLocation = @"/";
    }
    return self;
}
@end

@implementation PKDistributionChoice
- (instancetype)init {
    self = [super init];
    if (self) {
        _identifier = @"";
        _title = @"";
        _choiceDescription = @"";
        _selected = YES;
        _enabled = YES;
        _visible = YES;
        _pkgRefIDs = [NSMutableArray array];
    }
    return self;
}
@end

@implementation PKDistribution

- (instancetype)init {
    self = [super init];
    if (self) {
        _title = @"Installer Package";
        _customizeOption = @"allow";
        _hostArchitectures = @"arm64,x86_64";
        _rootVolumeOnly = NO;
        _enableAnywhere = NO;
        _enableCurrentUserHome = NO;
        _enableLocalSystem = YES;
        _inlineScripts = @"";
        _choicesOutline = [NSMutableArray array];
        _choices = [NSMutableArray array];
        _choicesByID = [NSMutableDictionary dictionary];
        _pkgRefsByID = [NSMutableDictionary dictionary];
        _orderedPkgRefs = [NSMutableArray array];
    }
    return self;
}

static void parse_package_info_data(NSData *data, PKPackageReference *ref) {
    if (!data || data.length == 0) return;
    xmlDocPtr doc = xmlReadMemory((const char *)data.bytes, (int)data.length,
                                  "PackageInfo", NULL, XML_PARSE_NONET | XML_PARSE_RECOVER);
    if (!doc) return;
    xmlNodePtr root = xmlDocGetRootElement(doc);
    if (root && xmlStrcasecmp(root->name, (const xmlChar *)"pkg-info") == 0) {
        NSString *ident = xml_attr_str(root, "identifier");
        NSString *ver = xml_attr_str(root, "version");
        NSString *loc = xml_attr_str(root, "install-location");
        NSString *auth = xml_attr_str(root, "auth");
        NSString *post = xml_attr_str(root, "postinstall-action");
        if (ident.length > 0) ref.identifier = ident;
        if (ver.length > 0) ref.version = ver;
        if (loc.length > 0) ref.installLocation = loc;
        if (auth.length > 0) ref.auth = auth;
        if (post.length > 0) ref.onConclusion = post;

        for (xmlNodePtr cur = root->children; cur; cur = cur->next) {
            if (cur->type != XML_ELEMENT_NODE) continue;
            if (xmlStrcasecmp(cur->name, (const xmlChar *)"payload") == 0) {
                NSString *kb = xml_attr_str(cur, "installKBytes");
                if (kb) ref.installKBytes = (uint64_t)[kb longLongValue];
            } else if (xmlStrcasecmp(cur->name, (const xmlChar *)"scripts") == 0) {
                for (xmlNodePtr sc = cur->children; sc; sc = sc->next) {
                    if (sc->type != XML_ELEMENT_NODE) continue;
                    if (xmlStrcasecmp(sc->name, (const xmlChar *)"preinstall") == 0) {
                        NSString *f = xml_attr_str(sc, "file");
                        if (f.length > 0) ref.preinstallScript = f;
                    } else if (xmlStrcasecmp(sc->name, (const xmlChar *)"postinstall") == 0) {
                        NSString *f = xml_attr_str(sc, "file");
                        if (f.length > 0) ref.postinstallScript = f;
                    }
                }
            }
        }
    }
    xmlFreeDoc(doc);
}

static void parse_choices_outline_node(xmlNodePtr node, NSMutableArray *outline) {
    for (xmlNodePtr cur = node->children; cur; cur = cur->next) {
        if (cur->type != XML_ELEMENT_NODE) continue;
        if (xmlStrcasecmp(cur->name, (const xmlChar *)"line") == 0) {
            NSString *cid = xml_attr_str(cur, "choice");
            if (cid.length > 0 && ![outline containsObject:cid]) {
                [outline addObject:cid];
            }
            parse_choices_outline_node(cur, outline);
        }
    }
}

+ (nullable instancetype)distributionFromArchive:(PKArchive *)archive error:(NSError **)error {
    if (!archive) {
        if (error) *error = pk_dist_error(EINVAL, @"Nil archive");
        return nil;
    }

    PKDistribution *dist = [[PKDistribution alloc] init];
    dist.title = [[archive.archivePath lastPathComponent] stringByDeletingPathExtension] ?: @"Package";

    if ([archive hasEntry:@"Distribution"]) {
        NSData *distData = [archive dataForEntry:@"Distribution" error:error];
        if (!distData) return nil;

        xmlDocPtr doc = xmlReadMemory((const char *)distData.bytes, (int)distData.length,
                                      "Distribution", NULL, XML_PARSE_NONET | XML_PARSE_RECOVER);
        if (!doc) {
            if (error) *error = pk_dist_error(EINVAL, @"Failed to parse Distribution XML");
            return nil;
        }

        NSMutableString *scripts = [NSMutableString string];
        xmlNodePtr root = xmlDocGetRootElement(doc);
        for (xmlNodePtr cur = root ? root->children : NULL; cur; cur = cur->next) {
            if (cur->type != XML_ELEMENT_NODE) continue;
            const char *name = (const char *)cur->name;

            if (strcasecmp(name, "title") == 0) {
                NSString *t = [xml_content_str(cur) stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                if (t.length > 0) dist.title = t;
            } else if (strcasecmp(name, "welcome") == 0) {
                dist.welcomeFile = xml_attr_str(cur, "file");
            } else if (strcasecmp(name, "readme") == 0) {
                dist.readmeFile = xml_attr_str(cur, "file");
            } else if (strcasecmp(name, "license") == 0) {
                dist.licenseFile = xml_attr_str(cur, "file");
            } else if (strcasecmp(name, "conclusion") == 0) {
                dist.conclusionFile = xml_attr_str(cur, "file");
            } else if (strcasecmp(name, "options") == 0) {
                NSString *cust = xml_attr_str(cur, "customize");
                if (cust) dist.customizeOption = cust;
                NSString *arch = xml_attr_str(cur, "hostArchitectures");
                if (arch) dist.hostArchitectures = arch;
                dist.rootVolumeOnly = xml_bool_default(xml_attr_str(cur, "rootVolumeOnly"), NO);
            } else if (strcasecmp(name, "domains") == 0) {
                dist.enableAnywhere = xml_bool_default(xml_attr_str(cur, "enable_anywhere"), NO);
                dist.enableCurrentUserHome = xml_bool_default(xml_attr_str(cur, "enable_currentUserHome"), NO);
                dist.enableLocalSystem = xml_bool_default(xml_attr_str(cur, "enable_localSystem"), YES);
            } else if (strcasecmp(name, "installation-check") == 0) {
                dist.installationCheckScript = xml_attr_str(cur, "script");
            } else if (strcasecmp(name, "volume-check") == 0) {
                dist.volumeCheckScript = xml_attr_str(cur, "script");
            } else if (strcasecmp(name, "script") == 0) {
                NSString *sc = xml_content_str(cur);
                if (sc.length > 0) {
                    [scripts appendString:sc];
                    [scripts appendString:@"\n"];
                }
            } else if (strcasecmp(name, "choices-outline") == 0) {
                parse_choices_outline_node(cur, dist.choicesOutline);
            } else if (strcasecmp(name, "choice") == 0) {
                NSString *cid = xml_attr_str(cur, "id");
                if (cid.length == 0) continue;
                PKDistributionChoice *ch = dist.choicesByID[cid];
                if (!ch) {
                    ch = [[PKDistributionChoice alloc] init];
                    ch.identifier = cid;
                    dist.choicesByID[cid] = ch;
                    [dist.choices addObject:ch];
                }
                NSString *t = xml_attr_str(cur, "title");
                if (t) ch.title = t;
                NSString *d = xml_attr_str(cur, "description");
                if (d) ch.choiceDescription = d;
                NSString *ss = xml_attr_str(cur, "start_selected");
                if (ss) ch.startSelectedExpr = ss;
                NSString *se = xml_attr_str(cur, "start_enabled");
                if (se) ch.startEnabledExpr = se;
                NSString *sv = xml_attr_str(cur, "start_visible");
                if (sv) ch.startVisibleExpr = sv;
                NSString *sel = xml_attr_str(cur, "selected");
                if (sel) ch.selectedExpr = sel;
                NSString *en = xml_attr_str(cur, "enabled");
                if (en) ch.enabledExpr = en;
                NSString *vis = xml_attr_str(cur, "visible");
                if (vis) ch.visibleExpr = vis;
                NSString *cloc = xml_attr_str(cur, "customLocation");
                if (cloc) ch.customLocation = cloc;

                for (xmlNodePtr pr = cur->children; pr; pr = pr->next) {
                    if (pr->type != XML_ELEMENT_NODE) continue;
                    if (xmlStrcasecmp(pr->name, (const xmlChar *)"pkg-ref") == 0) {
                        NSString *pid = xml_attr_str(pr, "id");
                        if (pid.length > 0 && ![ch.pkgRefIDs containsObject:pid]) {
                            [ch.pkgRefIDs addObject:pid];
                        }
                    }
                }
            } else if (strcasecmp(name, "pkg-ref") == 0) {
                NSString *pid = xml_attr_str(cur, "id");
                if (pid.length == 0) continue;
                PKPackageReference *ref = dist.pkgRefsByID[pid];
                if (!ref) {
                    ref = [[PKPackageReference alloc] init];
                    ref.identifier = pid;
                    dist.pkgRefsByID[pid] = ref;
                    [dist.orderedPkgRefs addObject:ref];
                }
                NSString *ver = xml_attr_str(cur, "version");
                if (ver.length > 0) ref.version = ver;
                NSString *kb = xml_attr_str(cur, "installKBytes");
                if (kb.length > 0) ref.installKBytes = (uint64_t)[kb longLongValue];
                NSString *auth = xml_attr_str(cur, "auth");
                if (auth.length > 0) ref.auth = auth;
                NSString *conc = xml_attr_str(cur, "onConclusion");
                if (conc.length > 0) ref.onConclusion = conc;
                NSString *text = [xml_content_str(cur) stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                if (text.length > 0) {
                    if ([text hasPrefix:@"#"]) text = [text substringFromIndex:1];
                    ref.subpath = text;
                }
            }
        }
        dist.inlineScripts = [scripts copy];
        xmlFreeDoc(doc);

        /* Enrich each pkg-ref from its component PackageInfo XML */
        for (PKPackageReference *ref in dist.orderedPkgRefs) {
            if (ref.subpath.length > 0) {
                NSString *piEntry = [ref.subpath stringByAppendingPathComponent:@"PackageInfo"];
                NSData *piData = [archive dataForEntry:piEntry error:nil];
                if (piData) parse_package_info_data(piData, ref);
            }
        }
        return dist;
    }

    /* Single-component .pkg fallback (PackageInfo at archive root) */
    if ([archive hasEntry:@"PackageInfo"]) {
        NSData *piData = [archive dataForEntry:@"PackageInfo" error:error];
        if (!piData) return nil;
        PKPackageReference *ref = [[PKPackageReference alloc] init];
        ref.subpath = @"";
        parse_package_info_data(piData, ref);
        if (ref.identifier.length == 0) ref.identifier = @"org.edenos.package";

        PKDistributionChoice *ch = [[PKDistributionChoice alloc] init];
        ch.identifier = ref.identifier;
        ch.title = ref.identifier;
        ch.selected = YES;
        ch.enabled = YES;
        ch.visible = YES;
        [ch.pkgRefIDs addObject:ref.identifier];

        dist.title = ref.identifier;
        [dist.choicesOutline addObject:ch.identifier];
        [dist.choices addObject:ch];
        dist.choicesByID[ch.identifier] = ch;
        dist.pkgRefsByID[ref.identifier] = ref;
        [dist.orderedPkgRefs addObject:ref];
        return dist;
    }

    if (error) *error = pk_dist_error(ENOENT, @"Archive contains neither Distribution nor PackageInfo");
    return nil;
}

@end

/* ============================================================================
 * PKDistributionController -- Sandboxed JavaScriptCore Host Bridge
 * ========================================================================== */

static NSString *js_value_to_nsstring(JSContextRef ctx, JSValueRef val) {
    if (!val || JSValueIsUndefined(ctx, val) || JSValueIsNull(ctx, val)) return nil;
    JSStringRef jstr = JSValueToStringCopy(ctx, val, NULL);
    if (!jstr) return nil;
    size_t maxSz = JSStringGetMaximumUTF8CStringSize(jstr);
    char *buf = (char *)malloc(maxSz);
    if (!buf) { JSStringRelease(jstr); return nil; }
    JSStringGetUTF8CString(jstr, buf, maxSz);
    JSStringRelease(jstr);
    NSString *s = [NSString stringWithUTF8String:buf];
    free(buf);
    return s;
}

static JSValueRef nsstring_to_js_value(JSContextRef ctx, NSString *s) {
    if (!s) return JSValueMakeNull(ctx);
    JSStringRef jstr = JSStringCreateWithUTF8CString(s.UTF8String);
    JSValueRef v = JSValueMakeString(ctx, jstr);
    JSStringRelease(jstr);
    return v;
}

static void js_set_prop(JSContextRef ctx, JSObjectRef obj, const char *name, JSValueRef val) {
    JSStringRef k = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(ctx, obj, k, val, kJSPropertyAttributeNone, NULL);
    JSStringRelease(k);
}

static JSValueRef js_get_prop(JSContextRef ctx, JSObjectRef obj, const char *name) {
    JSStringRef k = JSStringCreateWithUTF8CString(name);
    JSValueRef v = JSObjectGetProperty(ctx, obj, k, NULL);
    JSStringRelease(k);
    return v;
}

static JSValueRef objc_plist_to_js(JSContextRef ctx, id obj) {
    if (!obj || obj == [NSNull null]) return JSValueMakeNull(ctx);
    if ([obj isKindOfClass:[NSString class]]) {
        return nsstring_to_js_value(ctx, (NSString *)obj);
    }
    if ([obj isKindOfClass:[NSNumber class]]) {
        NSNumber *num = (NSNumber *)obj;
        if (strcmp([num objCType], @encode(BOOL)) == 0) {
            return JSValueMakeBoolean(ctx, [num boolValue]);
        }
        return JSValueMakeNumber(ctx, [num doubleValue]);
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *arr = (NSArray *)obj;
        JSObjectRef jarr = JSObjectMakeArray(ctx, 0, NULL, NULL);
        for (NSUInteger i = 0; i < arr.count; i++) {
            JSObjectSetPropertyAtIndex(ctx, jarr, (unsigned)i, objc_plist_to_js(ctx, arr[i]), NULL);
        }
        return jarr;
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)obj;
        JSObjectRef jobj = JSObjectMake(ctx, NULL, NULL);
        for (id key in dict) {
            if ([key isKindOfClass:[NSString class]]) {
                js_set_prop(ctx, jobj, [(NSString *)key UTF8String], objc_plist_to_js(ctx, dict[key]));
            }
        }
        return jobj;
    }
    if ([obj isKindOfClass:[NSDate class]]) {
        return JSValueMakeNumber(ctx, [(NSDate *)obj timeIntervalSince1970]);
    }
    return nsstring_to_js_value(ctx, [obj description]);
}

/* Apple semantic version comparison: -1, 0, 1 */
static int compare_apple_versions(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    const char *pa = a, *pb = b;
    while (*pa || *pb) {
        while (*pa == '.') pa++;
        while (*pb == '.') pb++;
        if (!*pa && !*pb) break;
        if (isdigit((unsigned char)*pa) || isdigit((unsigned char)*pb)) {
            char *ea = NULL, *eb = NULL;
            long va = isdigit((unsigned char)*pa) ? strtol(pa, &ea, 10) : 0;
            long vb = isdigit((unsigned char)*pb) ? strtol(pb, &eb, 10) : 0;
            if (va < vb) return -1;
            if (va > vb) return 1;
            if (ea && ea > pa) pa = ea;
            if (eb && eb > pb) pb = eb;
        } else {
            unsigned char ca = (unsigned char)*pa;
            unsigned char cb = (unsigned char)*pb;
            if (ca < cb) return -1;
            if (ca > cb) return 1;
            if (*pa) pa++;
            if (*pb) pb++;
        }
    }
    return 0;
}

static JSValueRef js_fn_compareVersions(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                        size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    NSString *v1 = (argc >= 1) ? js_value_to_nsstring(ctx, argv[0]) : @"";
    NSString *v2 = (argc >= 2) ? js_value_to_nsstring(ctx, argv[1]) : @"";
    int cmp = compare_apple_versions(v1.UTF8String, v2.UTF8String);
    return JSValueMakeNumber(ctx, (double)cmp);
}

static JSValueRef js_fn_sysctl(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                               size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return JSValueMakeUndefined(ctx);
    NSString *name = js_value_to_nsstring(ctx, argv[0]);
    if (!name || name.length == 0) return JSValueMakeUndefined(ctx);

    const char *cname = name.UTF8String;
    /* Check if known string sysctl */
    bool is_str = (strcmp(cname, "hw.machine") == 0 ||
                   strcmp(cname, "hw.model") == 0 ||
                   strcmp(cname, "kern.ostype") == 0 ||
                   strcmp(cname, "kern.osrelease") == 0 ||
                   strcmp(cname, "kern.osversion") == 0 ||
                   strcmp(cname, "kern.version") == 0 ||
                   strcmp(cname, "machdep.cpu.brand_string") == 0);
    if (is_str) {
        char buf[256] = {0};
        size_t sz = sizeof(buf) - 1;
        if (sysctlbyname(cname, buf, &sz, NULL, 0) == 0) {
            return nsstring_to_js_value(ctx, [NSString stringWithUTF8String:buf]);
        }
        return JSValueMakeUndefined(ctx);
    }
    /* Try 64-bit integer, then 32-bit integer, then string fallback */
    size_t sz = 0;
    if (sysctlbyname(cname, NULL, &sz, NULL, 0) != 0 || sz == 0) {
        return JSValueMakeUndefined(ctx);
    }
    if (sz == sizeof(int64_t)) {
        int64_t v = 0;
        if (sysctlbyname(cname, &v, &sz, NULL, 0) == 0)
            return JSValueMakeNumber(ctx, (double)v);
    } else if (sz == sizeof(int32_t)) {
        int32_t v = 0;
        if (sysctlbyname(cname, &v, &sz, NULL, 0) == 0)
            return JSValueMakeNumber(ctx, (double)v);
    } else if (sz < 512) {
        char *buf = (char *)calloc(1, sz + 1);
        if (buf && sysctlbyname(cname, buf, &sz, NULL, 0) == 0) {
            JSValueRef res = nsstring_to_js_value(ctx, [NSString stringWithUTF8String:buf]);
            free(buf);
            return res;
        }
        free(buf);
    }
    return JSValueMakeUndefined(ctx);
}

static JSValueRef js_fn_fileExistsAtPath(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                         size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return JSValueMakeBoolean(ctx, false);
    NSString *p = js_value_to_nsstring(ctx, argv[0]);
    if (!p || p.length == 0) return JSValueMakeBoolean(ctx, false);
    return JSValueMakeBoolean(ctx, access(p.fileSystemRepresentation, F_OK) == 0);
}

static JSValueRef js_fn_plistAtPath(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                    size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return JSValueMakeNull(ctx);
    NSString *p = js_value_to_nsstring(ctx, argv[0]);
    if (!p || p.length == 0) return JSValueMakeNull(ctx);
    NSData *data = [NSData dataWithContentsOfFile:p];
    if (!data) return JSValueMakeNull(ctx);
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:NULL
                                                           error:nil];
    if (!plist) return JSValueMakeNull(ctx);
    return objc_plist_to_js(ctx, plist);
}

static JSValueRef js_fn_bundleAtPath(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                     size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return JSValueMakeNull(ctx);
    NSString *p = js_value_to_nsstring(ctx, argv[0]);
    if (!p || p.length == 0) return JSValueMakeNull(ctx);
    NSString *infoPath = [p stringByAppendingPathComponent:@"Contents/Info.plist"];
    if (access(infoPath.fileSystemRepresentation, R_OK) != 0)
        infoPath = [p stringByAppendingPathComponent:@"Info.plist"];
    NSData *data = [NSData dataWithContentsOfFile:infoPath];
    if (!data) return JSValueMakeNull(ctx);
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:NULL
                                                           error:nil];
    return plist ? objc_plist_to_js(ctx, plist) : JSValueMakeNull(ctx);
}

static JSValueRef js_fn_appFromIdentifier(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                          size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return JSValueMakeNull(ctx);
    NSString *bid = js_value_to_nsstring(ctx, argv[0]);
    if (!bid || bid.length == 0) return JSValueMakeNull(ctx);
    CFArrayRef urls = LSCopyApplicationURLsForBundleIdentifier((__bridge CFStringRef)bid, NULL);
    if (!urls || CFArrayGetCount(urls) == 0) {
        if (urls) CFRelease(urls);
        return JSValueMakeNull(ctx);
    }
    CFURLRef u = (CFURLRef)CFArrayGetValueAtIndex(urls, 0);
    char path[PATH_MAX] = {0};
    BOOL ok = CFURLGetFileSystemRepresentation(u, true, (UInt8 *)path, sizeof(path));
    CFRelease(urls);
    return ok ? nsstring_to_js_value(ctx, [NSString stringWithUTF8String:path]) : JSValueMakeNull(ctx);
}

static JSValueRef js_fn_ioreg_null(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                   size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)argc; (void)argv; (void)exc;
    return JSValueMakeNull(ctx);
}

static JSValueRef js_fn_ioreg_empty_arr(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                        size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)argc; (void)argv; (void)exc;
    return JSObjectMakeArray(ctx, 0, NULL, NULL);
}

static JSValueRef js_fn_log(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                            size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc >= 1) {
        NSString *msg = js_value_to_nsstring(ctx, argv[0]);
        if (msg) fprintf(stderr, "installer[JS]: %s\n", msg.UTF8String);
    }
    return JSValueMakeUndefined(ctx);
}

static JSValueRef js_fn_localizedString(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                        size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)thisObj; (void)exc;
    if (argc < 1) return nsstring_to_js_value(ctx, @"");
    return argv[0];
}

static JSValueRef js_fn_receiptForIdentifier(JSContextRef ctx, JSObjectRef fn, JSObjectRef thisObj,
                                             size_t argc, const JSValueRef argv[], JSValueRef *exc) {
    (void)fn; (void)exc;
    if (argc < 1) return JSValueMakeNull(ctx);
    NSString *rid = js_value_to_nsstring(ctx, argv[0]);
    if (!rid || rid.length == 0) return JSValueMakeNull(ctx);
    NSString *mp = js_value_to_nsstring(ctx, js_get_prop(ctx, thisObj, "mountpoint")) ?: @"/";
    PKReceipt *r = [PKReceipt receiptWithIdentifier:rid onVolume:mp];
    if (!r) return JSValueMakeNull(ctx);
    JSObjectRef obj = JSObjectMake(ctx, NULL, NULL);
    js_set_prop(ctx, obj, "identifier", nsstring_to_js_value(ctx, r.packageIdentifier));
    js_set_prop(ctx, obj, "version", nsstring_to_js_value(ctx, r.packageVersion));
    js_set_prop(ctx, obj, "packageIdentifier", nsstring_to_js_value(ctx, r.packageIdentifier));
    js_set_prop(ctx, obj, "packageVersion", nsstring_to_js_value(ctx, r.packageVersion));
    return obj;
}

static NSDictionary *load_system_version_dict(void) {
    NSData *d = [NSData dataWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
    if (d) {
        id p = [NSPropertyListSerialization propertyListWithData:d options:NSPropertyListImmutable format:NULL error:nil];
        if ([p isKindOfClass:[NSDictionary class]]) return (NSDictionary *)p;
    }
    return @{
        @"ProductName": @"macOS",
        @"ProductVersion": @"15.0",
        @"ProductBuildVersion": @"24A335",
        @"ProductUserVisibleVersion": @"15.0"
    };
}

@interface PKDistributionController () {
    JSGlobalContextRef _jsCtx;
    JSObjectRef _jsChoicesObj;
    JSObjectRef _jsMyObj;
    JSObjectRef _jsResultObj;
}
@property (nonatomic, strong, readwrite) PKDistribution *distribution;
@property (nonatomic, copy, readwrite) NSString *targetVolume;
@property (nonatomic, copy, readwrite, nullable) NSString *resultType;
@property (nonatomic, copy, readwrite, nullable) NSString *resultTitle;
@property (nonatomic, copy, readwrite, nullable) NSString *resultMessage;
@end

@implementation PKDistributionController

- (nullable instancetype)initWithDistribution:(PKDistribution *)distribution
                                 targetVolume:(NSString *)targetVolume
                                        error:(NSError **)error {
    self = [super init];
    if (!self) return nil;
    _distribution = distribution;
    _targetVolume = targetVolume.length > 0 ? [targetVolume copy] : @"/";

    _jsCtx = JSGlobalContextCreate(NULL);
    if (!_jsCtx) {
        if (error) *error = pk_dist_error(ENOMEM, @"Failed to create JavaScriptCore context");
        return nil;
    }

    [self setupJSGlobals];

    /* Load inline <script> blocks */
    if (_distribution.inlineScripts.length > 0) {
        if (![self evalScript:_distribution.inlineScripts error:error]) {
            return nil;
        }
    }

    [self evaluateChoices];
    return self;
}

- (void)dealloc {
    if (_jsCtx) {
        JSGlobalContextRelease(_jsCtx);
        _jsCtx = NULL;
    }
}

- (void)setupJSGlobals {
    JSObjectRef global = JSContextGetGlobalObject(_jsCtx);

    /* system object */
    JSObjectRef sysObj = JSObjectMake(_jsCtx, NULL, NULL);
    NSDictionary *sv = load_system_version_dict();
    JSObjectRef verObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, verObj, "ProductName", nsstring_to_js_value(_jsCtx, sv[@"ProductName"] ?: @"macOS"));
    js_set_prop(_jsCtx, verObj, "ProductVersion", nsstring_to_js_value(_jsCtx, sv[@"ProductVersion"] ?: @"15.0"));
    js_set_prop(_jsCtx, verObj, "ProductBuildVersion", nsstring_to_js_value(_jsCtx, sv[@"ProductBuildVersion"] ?: @"24A335"));
    js_set_prop(_jsCtx, verObj, "ProductUserVisibleVersion", nsstring_to_js_value(_jsCtx, sv[@"ProductUserVisibleVersion"] ?: (sv[@"ProductVersion"] ?: @"15.0")));
    js_set_prop(_jsCtx, sysObj, "version", verObj);

    js_set_prop(_jsCtx, sysObj, "compareVersions",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_compareVersions));
    js_set_prop(_jsCtx, sysObj, "sysctl",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_sysctl));
    js_set_prop(_jsCtx, sysObj, "log",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_log));
    js_set_prop(_jsCtx, sysObj, "localizedString",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_localizedString));
    js_set_prop(_jsCtx, sysObj, "localizedStandardString",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_localizedString));
    js_set_prop(_jsCtx, sysObj, "localizedStringWithFormat",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_localizedString));

    /* system.files */
    JSObjectRef filesObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, filesObj, "fileExistsAtPath",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_fileExistsAtPath));
    js_set_prop(_jsCtx, filesObj, "plistAtPath",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_plistAtPath));
    js_set_prop(_jsCtx, filesObj, "bundleAtPath",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_bundleAtPath));
    js_set_prop(_jsCtx, sysObj, "files", filesObj);

    /* system.applications */
    JSObjectRef appsObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, appsObj, "fromIdentifier",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_appFromIdentifier));
    js_set_prop(_jsCtx, sysObj, "applications", appsObj);

    /* system.ioregistry */
    JSObjectRef ioregObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, ioregObj, "fromPath",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_ioreg_null));
    js_set_prop(_jsCtx, ioregObj, "matchingClass",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_ioreg_empty_arr));
    js_set_prop(_jsCtx, sysObj, "ioregistry", ioregObj);

    js_set_prop(_jsCtx, global, "system", sysObj);

    /* choices object */
    _jsChoicesObj = JSObjectMake(_jsCtx, NULL, NULL);
    for (PKDistributionChoice *ch in _distribution.choices) {
        JSObjectRef cobj = JSObjectMake(_jsCtx, NULL, NULL);
        js_set_prop(_jsCtx, cobj, "id", nsstring_to_js_value(_jsCtx, ch.identifier));
        js_set_prop(_jsCtx, cobj, "title", nsstring_to_js_value(_jsCtx, ch.title));
        js_set_prop(_jsCtx, cobj, "description", nsstring_to_js_value(_jsCtx, ch.choiceDescription));
        js_set_prop(_jsCtx, cobj, "selected", JSValueMakeBoolean(_jsCtx, ch.selected));
        js_set_prop(_jsCtx, cobj, "enabled", JSValueMakeBoolean(_jsCtx, ch.enabled));
        js_set_prop(_jsCtx, cobj, "visible", JSValueMakeBoolean(_jsCtx, ch.visible));
        js_set_prop(_jsCtx, cobj, "packageUpgradeAction", nsstring_to_js_value(_jsCtx, @"clean"));
        js_set_prop(_jsCtx, _jsChoicesObj, ch.identifier.UTF8String, cobj);
    }
    js_set_prop(_jsCtx, global, "choices", _jsChoicesObj);

    /* my object */
    _jsMyObj = JSObjectMake(_jsCtx, NULL, NULL);
    JSObjectRef targetObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, targetObj, "mountpoint", nsstring_to_js_value(_jsCtx, _targetVolume));
    uint64_t availKB = 1024ULL * 1024ULL; /* 1 GiB safe fallback */
    struct statvfs svfs;
    if (statvfs(_targetVolume.fileSystemRepresentation, &svfs) == 0) {
        uint64_t bsize = svfs.f_frsize ? (uint64_t)svfs.f_frsize : (uint64_t)svfs.f_bsize;
        availKB = ((uint64_t)svfs.f_bavail * bsize) / 1024ULL;
    }
    js_set_prop(_jsCtx, targetObj, "availableKilobytes", JSValueMakeNumber(_jsCtx, (double)availKB));
    js_set_prop(_jsCtx, targetObj, "systemVersion", verObj);
    js_set_prop(_jsCtx, targetObj, "receiptForIdentifier",
                JSObjectMakeFunctionWithCallback(_jsCtx, NULL, js_fn_receiptForIdentifier));
    js_set_prop(_jsCtx, _jsMyObj, "target", targetObj);

    _jsResultObj = JSObjectMake(_jsCtx, NULL, NULL);
    js_set_prop(_jsCtx, _jsResultObj, "type", nsstring_to_js_value(_jsCtx, @""));
    js_set_prop(_jsCtx, _jsResultObj, "title", nsstring_to_js_value(_jsCtx, @""));
    js_set_prop(_jsCtx, _jsResultObj, "message", nsstring_to_js_value(_jsCtx, @""));
    js_set_prop(_jsCtx, _jsMyObj, "result", _jsResultObj);

    js_set_prop(_jsCtx, global, "my", _jsMyObj);
}

- (nullable JSValueRef)evalExpression:(NSString *)expr error:(NSError **)error {
    if (!expr || expr.length == 0) return NULL;
    JSStringRef script = JSStringCreateWithUTF8CString(expr.UTF8String);
    JSValueRef exc = NULL;
    /* 5-second watchdog guard via alarm() */
    unsigned int prev_alarm = alarm(5);
    JSValueRef res = JSEvaluateScript(_jsCtx, script, NULL, NULL, 1, &exc);
    alarm(prev_alarm);
    JSStringRelease(script);
    if (exc) {
        NSString *emsg = js_value_to_nsstring(_jsCtx, exc) ?: @"JavaScript evaluation error";
        if (error) *error = pk_dist_error(1, emsg);
        return NULL;
    }
    return res;
}

- (BOOL)evalScript:(NSString *)script error:(NSError **)error {
    NSError *err = nil;
    JSValueRef res = [self evalExpression:script error:&err];
    if (!res && err) {
        if (error) *error = err;
        return NO;
    }
    return YES;
}

- (BOOL)evalBoolExpr:(nullable NSString *)expr defaultValue:(BOOL)def {
    if (!expr || expr.length == 0) return def;
    NSString *trimmed = [expr stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([trimmed caseInsensitiveCompare:@"true"] == NSOrderedSame) return YES;
    if ([trimmed caseInsensitiveCompare:@"false"] == NSOrderedSame) return NO;
    JSValueRef v = [self evalExpression:trimmed error:nil];
    if (!v || JSValueIsUndefined(_jsCtx, v)) return def;
    return JSValueToBoolean(_jsCtx, v) ? YES : NO;
}

- (void)syncChoiceToJS:(PKDistributionChoice *)ch {
    JSValueRef cv = js_get_prop(_jsCtx, _jsChoicesObj, ch.identifier.UTF8String);
    if (cv && JSValueIsObject(_jsCtx, cv)) {
        JSObjectRef cobj = JSValueToObject(_jsCtx, cv, NULL);
        if (cobj) {
            js_set_prop(_jsCtx, cobj, "selected", JSValueMakeBoolean(_jsCtx, ch.selected));
            js_set_prop(_jsCtx, cobj, "enabled", JSValueMakeBoolean(_jsCtx, ch.enabled));
            js_set_prop(_jsCtx, cobj, "visible", JSValueMakeBoolean(_jsCtx, ch.visible));
        }
    }
}

- (void)evaluateChoices {
    for (PKDistributionChoice *ch in _distribution.choices) {
        JSValueRef cv = js_get_prop(_jsCtx, _jsChoicesObj, ch.identifier.UTF8String);
        if (cv) js_set_prop(_jsCtx, _jsMyObj, "choice", cv);

        if (ch.startSelectedExpr) ch.selected = [self evalBoolExpr:ch.startSelectedExpr defaultValue:YES];
        if (ch.startEnabledExpr)  ch.enabled  = [self evalBoolExpr:ch.startEnabledExpr defaultValue:YES];
        if (ch.startVisibleExpr)  ch.visible  = [self evalBoolExpr:ch.startVisibleExpr defaultValue:YES];
        if (ch.selectedExpr)      ch.selected = [self evalBoolExpr:ch.selectedExpr defaultValue:ch.selected];
        if (ch.enabledExpr)       ch.enabled  = [self evalBoolExpr:ch.enabledExpr defaultValue:ch.enabled];
        if (ch.visibleExpr)       ch.visible  = [self evalBoolExpr:ch.visibleExpr defaultValue:ch.visible];
        [self syncChoiceToJS:ch];
    }
}

- (BOOL)runCheckScript:(nullable NSString *)scriptExpr label:(NSString *)label error:(NSError **)error {
    if (!scriptExpr || scriptExpr.length == 0) return YES;
    js_set_prop(_jsCtx, _jsResultObj, "type", nsstring_to_js_value(_jsCtx, @""));
    js_set_prop(_jsCtx, _jsResultObj, "title", nsstring_to_js_value(_jsCtx, @""));
    js_set_prop(_jsCtx, _jsResultObj, "message", nsstring_to_js_value(_jsCtx, @""));

    NSError *jsErr = nil;
    JSValueRef res = [self evalExpression:scriptExpr error:&jsErr];
    if (!res && jsErr) {
        if (error) *error = jsErr;
        return NO;
    }

    self.resultType = js_value_to_nsstring(_jsCtx, js_get_prop(_jsCtx, _jsResultObj, "type"));
    self.resultTitle = js_value_to_nsstring(_jsCtx, js_get_prop(_jsCtx, _jsResultObj, "title"));
    self.resultMessage = js_value_to_nsstring(_jsCtx, js_get_prop(_jsCtx, _jsResultObj, "message"));

    BOOL passed = JSValueToBoolean(_jsCtx, res) ? YES : NO;
    if (!passed) {
        if (self.resultType && ([self.resultType caseInsensitiveCompare:@"Warning"] == NSOrderedSame ||
                                [self.resultType caseInsensitiveCompare:@"Notice"] == NSOrderedSame)) {
            return YES;
        }
        NSString *msg = self.resultMessage.length > 0 ? self.resultMessage :
                        (self.resultTitle.length > 0 ? self.resultTitle :
                        [NSString stringWithFormat:@"%@ check returned false", label]);
        if (error) *error = pk_dist_error(2, msg);
        return NO;
    }
    if (self.resultType && [self.resultType caseInsensitiveCompare:@"Fatal"] == NSOrderedSame) {
        NSString *msg = self.resultMessage.length > 0 ? self.resultMessage : @"Fatal installation check error";
        if (error) *error = pk_dist_error(2, msg);
        return NO;
    }
    return YES;
}

- (BOOL)runInstallationCheck:(NSError **)error {
    return [self runCheckScript:_distribution.installationCheckScript label:@"installation-check" error:error];
}

- (BOOL)runVolumeCheck:(NSError **)error {
    return [self runCheckScript:_distribution.volumeCheckScript label:@"volume-check" error:error];
}

- (BOOL)applyChoiceChangesXMLAtPath:(NSString *)plistPath error:(NSError **)error {
    NSData *data = [NSData dataWithContentsOfFile:plistPath];
    if (!data) {
        if (error) *error = pk_dist_error(ENOENT, [NSString stringWithFormat:@"Cannot read ChoiceChangesXML: %@", plistPath]);
        return NO;
    }
    NSError *perr = nil;
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:NULL
                                                           error:&perr];
    if (![plist isKindOfClass:[NSArray class]]) {
        if (error) *error = perr ?: pk_dist_error(EINVAL, @"ChoiceChangesXML root must be an array");
        return NO;
    }
    for (id item in (NSArray *)plist) {
        if (![item isKindOfClass:[NSDictionary class]]) continue;
        NSDictionary *d = (NSDictionary *)item;
        NSString *cid = d[@"choiceIdentifier"];
        NSString *attr = d[@"choiceAttribute"];
        id setting = d[@"attributeSetting"];
        if (!cid || !attr || !setting) continue;
        PKDistributionChoice *ch = _distribution.choicesByID[cid];
        if (!ch) continue;
        if ([attr isEqualToString:@"selected"]) {
            ch.selected = [setting boolValue];
            [self syncChoiceToJS:ch];
        } else if ([attr isEqualToString:@"customLocation"] && [setting isKindOfClass:[NSString class]]) {
            ch.customLocation = (NSString *)setting;
        }
    }
    return YES;
}

- (nullable NSData *)choiceChangesXMLData:(NSError **)error {
    NSMutableArray *arr = [NSMutableArray array];
    NSArray *order = _distribution.choicesOutline.count > 0 ? _distribution.choicesOutline : nil;
    NSMutableArray *orderedChoices = [NSMutableArray array];
    if (order) {
        for (NSString *cid in order) {
            PKDistributionChoice *ch = _distribution.choicesByID[cid];
            if (ch) [orderedChoices addObject:ch];
        }
    }
    for (PKDistributionChoice *ch in _distribution.choices) {
        if (![orderedChoices containsObject:ch]) [orderedChoices addObject:ch];
    }

    for (PKDistributionChoice *ch in orderedChoices) {
        [arr addObject:@{
            @"choiceIdentifier": ch.identifier ?: @"",
            @"choiceAttribute": @"selected",
            @"attributeSetting": ch.selected ? @1 : @0
        }];
    }
    return [NSPropertyListSerialization dataWithPropertyList:arr
                                                      format:NSPropertyListXMLFormat_v1_0
                                                     options:0
                                                       error:error];
}

- (NSArray *)selectedPackageReferences {
    NSMutableArray *selected = [NSMutableArray array];
    NSMutableSet *seen = [NSMutableSet set];

    if (_distribution.choices.count == 0) {
        return [_distribution.orderedPkgRefs copy];
    }

    for (PKDistributionChoice *ch in _distribution.choices) {
        if (!ch.selected) continue;
        for (NSString *pid in ch.pkgRefIDs) {
            if ([seen containsObject:pid]) continue;
            PKPackageReference *ref = _distribution.pkgRefsByID[pid];
            if (ref) {
                [seen addObject:pid];
                [selected addObject:ref];
            }
        }
    }
    return selected;
}

@end
