/* SPDX-License-Identifier: MPL-2.0 */
/* Apple-compatible OSLog.framework backed by logd ELOG v2, SQLite WAL Bloom
 * index, and zstd-compressed .elog2 segments / .logarchive bundles.
 */

#import <OSLog/OSLog.h>
#include "elog_reader.h"
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static NSString *const OSLogErrorDomain = @"OSLogErrorDomain";

/* ---- OSLogMessageComponent ---- */

@interface OSLogMessageComponent ()
@property (nonatomic, copy, readwrite) NSString *formatSubstring;
@property (nonatomic, copy, readwrite) NSString *placeholder;
@property (nonatomic, assign, readwrite) OSLogMessageComponentArgumentCategory argumentCategory;
@property (nonatomic, copy, readwrite, nullable) NSData *argumentDataValue;
@property (nonatomic, assign, readwrite) double argumentDoubleValue;
@property (nonatomic, assign, readwrite) int64_t argumentInt64Value;
@property (nonatomic, strong, readwrite, nullable) NSNumber *argumentNumberValue;
@property (nonatomic, copy, readwrite, nullable) NSString *argumentStringValue;
@property (nonatomic, assign, readwrite) uint64_t argumentUInt64Value;
@end

@implementation OSLogMessageComponent
@end

/* ---- OSLogEntry ---- */

@interface OSLogEntry ()
@property (nonatomic, copy, readwrite) NSString *composedMessage;
@property (nonatomic, strong, readwrite) NSDate *date;
@property (nonatomic, assign, readwrite) OSLogEntryStoreCategory storeCategory;
@end

@implementation OSLogEntry
- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p date=%@ msg=%@>",
            NSStringFromClass([self class]), self, self.date, self.composedMessage];
}

/* KVC aliases commonly used in Apple log predicates */
- (id)valueForUndefinedKey:(NSString *)key {
    if ([key isEqualToString:@"eventMessage"])
        return self.composedMessage;
    return [super valueForUndefinedKey:key];
}
@end

/* ---- OSLogEntryLog ---- */

@interface OSLogEntryLog ()
@property (nonatomic, assign, readwrite) OSLogEntryLogLevel level;
@property (nonatomic, assign, readwrite) os_activity_id_t activityIdentifier;
@property (nonatomic, copy, readwrite) NSString *process;
@property (nonatomic, assign, readwrite) pid_t processIdentifier;
@property (nonatomic, copy, readwrite) NSString *sender;
@property (nonatomic, assign, readwrite) uint64_t threadIdentifier;
@property (nonatomic, copy, readwrite) NSString *category;
@property (nonatomic, copy, readwrite) NSArray *components;
@property (nonatomic, copy, readwrite) NSString *formatString;
@property (nonatomic, copy, readwrite) NSString *subsystem;
@end

@implementation OSLogEntryLog
- (id)valueForUndefinedKey:(NSString *)key {
    if ([key isEqualToString:@"processID"])
        return @(self.processIdentifier);
    if ([key isEqualToString:@"messageType"])
        return @(self.level);
    return [super valueForUndefinedKey:key];
}
@end

/* ---- OSLogEntrySignpost ---- */

@interface OSLogEntrySignpost ()
@property (nonatomic, assign, readwrite) os_signpost_id_t signpostIdentifier;
@property (nonatomic, copy, readwrite) NSString *signpostName;
@property (nonatomic, assign, readwrite) OSLogEntrySignpostType signpostType;
@property (nonatomic, assign, readwrite) os_activity_id_t activityIdentifier;
@property (nonatomic, copy, readwrite) NSString *process;
@property (nonatomic, assign, readwrite) pid_t processIdentifier;
@property (nonatomic, copy, readwrite) NSString *sender;
@property (nonatomic, assign, readwrite) uint64_t threadIdentifier;
@property (nonatomic, copy, readwrite) NSString *category;
@property (nonatomic, copy, readwrite) NSArray *components;
@property (nonatomic, copy, readwrite) NSString *formatString;
@property (nonatomic, copy, readwrite) NSString *subsystem;
@end

@implementation OSLogEntrySignpost
- (id)valueForUndefinedKey:(NSString *)key {
    if ([key isEqualToString:@"processID"])
        return @(self.processIdentifier);
    return [super valueForUndefinedKey:key];
}
@end

/* ---- OSLogEntryActivity ---- */

@interface OSLogEntryActivity ()
@property (nonatomic, assign, readwrite) os_activity_id_t parentActivityIdentifier;
@property (nonatomic, assign, readwrite) os_activity_id_t activityIdentifier;
@property (nonatomic, copy, readwrite) NSString *process;
@property (nonatomic, assign, readwrite) pid_t processIdentifier;
@property (nonatomic, copy, readwrite) NSString *sender;
@property (nonatomic, assign, readwrite) uint64_t threadIdentifier;
@end

@implementation OSLogEntryActivity
- (id)valueForUndefinedKey:(NSString *)key {
    if ([key isEqualToString:@"processID"])
        return @(self.processIdentifier);
    return [super valueForUndefinedKey:key];
}
@end

/* ---- OSLogEntryBoundary ---- */

@implementation OSLogEntryBoundary
@end

/* ---- OSLogPosition ---- */

typedef NS_ENUM(NSInteger, OSLogPositionKind) {
    OSLogPositionKindDate = 0,
    OSLogPositionKindSinceEnd = 1,
    OSLogPositionKindSinceBoot = 2,
};

@interface OSLogPosition ()
@property (nonatomic, assign) OSLogPositionKind kind;
@property (nonatomic, strong, nullable) NSDate *date;
@property (nonatomic, assign) NSTimeInterval offset;
@end

@implementation OSLogPosition
@end

/* ---- OSLogEnumerator ---- */

@interface OSLogEnumerator ()
@property (nonatomic, copy) NSArray *entries;
@property (nonatomic, assign) NSUInteger cursor;
@end

@implementation OSLogEnumerator

- (instancetype)initWithEntries:(NSArray *)entries {
    self = [super init];
    if (self) {
        _entries = [entries copy] ?: @[];
        _cursor = 0;
    }
    return self;
}

- (nullable id)nextObject {
    if (self.cursor >= self.entries.count)
        return nil;
    return self.entries[self.cursor++];
}

- (NSArray *)allObjects {
    if (self.cursor >= self.entries.count)
        return @[];
    NSRange r = NSMakeRange(self.cursor, self.entries.count - self.cursor);
    self.cursor = self.entries.count;
    return [self.entries subarrayWithRange:r];
}

@end

/* ---- Helpers ---- */

static OSLogEntryLogLevel elog_level_to_oslog(uint8_t lvl) {
    switch (lvl) {
    case ELOG_LEVEL_DEBUG:   return OSLogEntryLogLevelDebug;
    case ELOG_LEVEL_INFO:    return OSLogEntryLogLevelInfo;
    case ELOG_LEVEL_DEFAULT: return OSLogEntryLogLevelNotice;
    case ELOG_LEVEL_ERROR:   return OSLogEntryLogLevelError;
    case ELOG_LEVEL_FAULT:   return OSLogEntryLogLevelFault;
    default:                 return OSLogEntryLogLevelNotice;
    }
}

static OSLogEntrySignpostType elog_sptype_to_oslog(uint8_t st) {
    switch (st) {
    case ELOG_SP_TYPE_BEGIN: return OSLogEntrySignpostTypeIntervalBegin;
    case ELOG_SP_TYPE_END:   return OSLogEntrySignpostTypeIntervalEnd;
    case ELOG_SP_TYPE_EVENT: return OSLogEntrySignpostTypeEvent;
    default:                 return OSLogEntrySignpostTypeUndefined;
    }
}

static NSString *nsstr_from_c(const char *s) {
    if (!s || !*s)
        return @"";
    NSString *r = [NSString stringWithUTF8String:s];
    return r ?: @"";
}

static OSLogEntry *entry_from_record(const elog_owned_record_t *rec) {
    NSDate *dt = [NSDate dateWithTimeIntervalSince1970:((double)rec->wall_ns / 1e9)];
    NSString *msg = nsstr_from_c(rec->message);
    NSString *sub = nsstr_from_c(rec->subsystem);
    NSString *cat = nsstr_from_c(rec->category);
    NSString *proc = nsstr_from_c(rec->process);
    OSLogEntryStoreCategory sc = (rec->level >= ELOG_LEVEL_DEFAULT)
        ? OSLogEntryStoreCategoryLongTermAuto
        : OSLogEntryStoreCategoryShortTerm;

    if (rec->source == ELOG_SOURCE_SIGNPOST) {
        OSLogEntrySignpost *e = [[OSLogEntrySignpost alloc] init];
        e.date = dt;
        e.composedMessage = msg;
        e.storeCategory = sc;
        e.activityIdentifier = (os_activity_id_t)rec->activity_id;
        e.process = proc;
        e.processIdentifier = (pid_t)rec->pid;
        e.sender = proc;
        e.threadIdentifier = rec->tid;
        e.subsystem = sub;
        e.category = cat;
        e.formatString = msg;
        e.components = @[];
        e.signpostIdentifier = (os_signpost_id_t)rec->signpost_id;
        e.signpostName = nsstr_from_c(rec->signpost_name);
        e.signpostType = elog_sptype_to_oslog(rec->signpost_type);
        return e;
    }

    if (rec->source == ELOG_SOURCE_ACTIVITY) {
        OSLogEntryActivity *e = [[OSLogEntryActivity alloc] init];
        e.date = dt;
        e.composedMessage = msg;
        e.storeCategory = sc;
        e.activityIdentifier = (os_activity_id_t)rec->activity_id;
        e.parentActivityIdentifier = (os_activity_id_t)rec->parent_activity_id;
        e.process = proc;
        e.processIdentifier = (pid_t)rec->pid;
        e.sender = proc;
        e.threadIdentifier = rec->tid;
        return e;
    }

    OSLogEntryLog *e = [[OSLogEntryLog alloc] init];
    e.date = dt;
    e.composedMessage = msg;
    e.storeCategory = sc;
    e.level = elog_level_to_oslog(rec->level);
    e.activityIdentifier = (os_activity_id_t)rec->activity_id;
    e.process = proc;
    e.processIdentifier = (pid_t)rec->pid;
    e.sender = proc;
    e.threadIdentifier = rec->tid;
    e.subsystem = sub;
    e.category = cat;
    e.formatString = msg;
    e.components = @[];
    return e;
}

/* Extract safe AND-conjuncts from NSPredicate for SQLite Bloom-filter pushdown.
 * Full [predicate evaluateWithObject:entry] always runs afterwards for exactness. */
static void extract_predicate_pushdown(NSPredicate *pred,
                                       elog_query_filter_t *flt,
                                       NSMutableArray *pinned) {
    if (!pred)
        return;
    if ([pred isKindOfClass:[NSCompoundPredicate class]]) {
        NSCompoundPredicate *cp = (NSCompoundPredicate *)pred;
        if (cp.compoundPredicateType == NSAndPredicateType) {
            for (NSPredicate *sub in cp.subpredicates) {
                extract_predicate_pushdown(sub, flt, pinned);
            }
        }
        return;
    }
    if (![pred isKindOfClass:[NSComparisonPredicate class]])
        return;

    NSComparisonPredicate *cmp = (NSComparisonPredicate *)pred;
    NSExpression *lhs = cmp.leftExpression;
    NSExpression *rhs = cmp.rightExpression;
    if (lhs.expressionType != NSKeyPathExpressionType ||
        rhs.expressionType != NSConstantValueExpressionType)
        return;

    NSString *key = lhs.keyPath;
    id val = rhs.constantValue;

    if (cmp.predicateOperatorType == NSEqualToPredicateOperatorType) {
        if ([key isEqualToString:@"subsystem"] && [val isKindOfClass:[NSString class]]) {
            NSString *s = (NSString *)val;
            [pinned addObject:s];
            flt->subsystem = [s UTF8String];
        } else if ([key isEqualToString:@"category"] && [val isKindOfClass:[NSString class]]) {
            NSString *s = (NSString *)val;
            [pinned addObject:s];
            flt->category = [s UTF8String];
        } else if ([key isEqualToString:@"process"] && [val isKindOfClass:[NSString class]]) {
            NSString *s = (NSString *)val;
            [pinned addObject:s];
            flt->process = [s UTF8String];
        } else if (([key isEqualToString:@"processIdentifier"] || [key isEqualToString:@"processID"]) &&
                   [val isKindOfClass:[NSNumber class]]) {
            flt->has_pid = true;
            flt->pid = (uint32_t)[(NSNumber *)val unsignedIntValue];
        } else if ([key isEqualToString:@"signpostName"] && [val isKindOfClass:[NSString class]]) {
            NSString *s = (NSString *)val;
            [pinned addObject:s];
            flt->signpost_name = [s UTF8String];
            flt->source_mask = (1u << ELOG_SOURCE_SIGNPOST);
        }
    } else if (cmp.predicateOperatorType == NSContainsPredicateOperatorType) {
        if (([key isEqualToString:@"composedMessage"] || [key isEqualToString:@"eventMessage"]) &&
            [val isKindOfClass:[NSString class]]) {
            NSString *s = (NSString *)val;
            [pinned addObject:s];
            flt->message_contains = [s UTF8String];
        }
    }
}

/* ---- OSLogStore ---- */

@interface OSLogStore ()
@property (nonatomic, copy, nullable) NSString *archivePath;
@property (nonatomic, assign) BOOL liveStore;
@property (nonatomic, assign) BOOL currentProcessOnly;
@end

@implementation OSLogStore

+ (nullable instancetype)localStoreAndReturnError:(NSError * _Nullable * _Nullable)error {
    return [self storeWithScope:OSLogStoreSystem error:error];
}

+ (nullable instancetype)storeWithScope:(OSLogStoreScope)scope
                                  error:(NSError * _Nullable * _Nullable)error {
    (void)error;
    OSLogStore *store = [[OSLogStore alloc] init];
    store.liveStore = YES;
    store.archivePath = nil;
    store.currentProcessOnly = (scope == OSLogStoreCurrentProcessIdentifier);
    return store;
}

+ (nullable instancetype)storeWithURL:(NSURL *)url
                                error:(NSError * _Nullable * _Nullable)error {
    if (!url || !url.isFileURL) {
        if (error) {
            *error = [NSError errorWithDomain:OSLogErrorDomain code:EINVAL
                                     userInfo:@{NSLocalizedDescriptionKey: @"Invalid log archive URL"}];
        }
        return nil;
    }
    NSString *path = url.path;
    struct stat st;
    if (stat([path UTF8String], &st) != 0 || !S_ISDIR(st.st_mode)) {
        if (error) {
            *error = [NSError errorWithDomain:OSLogErrorDomain code:ENOENT
                                     userInfo:@{NSLocalizedDescriptionKey: @"Log archive directory not found"}];
        }
        return nil;
    }
    OSLogStore *store = [[OSLogStore alloc] init];
    store.liveStore = NO;
    store.archivePath = path;
    store.currentProcessOnly = NO;
    return store;
}

- (OSLogPosition *)positionWithDate:(NSDate *)date {
    OSLogPosition *p = [[OSLogPosition alloc] init];
    p.kind = OSLogPositionKindDate;
    p.date = date;
    return p;
}

- (OSLogPosition *)positionWithTimeIntervalSinceEnd:(NSTimeInterval)seconds {
    OSLogPosition *p = [[OSLogPosition alloc] init];
    p.kind = OSLogPositionKindSinceEnd;
    p.offset = seconds;
    return p;
}

- (OSLogPosition *)positionWithTimeIntervalSinceLatestBoot:(NSTimeInterval)seconds {
    OSLogPosition *p = [[OSLogPosition alloc] init];
    p.kind = OSLogPositionKindSinceBoot;
    p.offset = seconds;
    return p;
}

- (nullable OSLogEnumerator *)entriesEnumeratorAndReturnError:(NSError * _Nullable * _Nullable)error {
    return [self entriesEnumeratorWithOptions:0 position:nil predicate:nil error:error];
}

- (nullable OSLogEnumerator *)entriesEnumeratorWithOptions:(OSLogEnumeratorOptions)options
                                                  position:(nullable OSLogPosition *)position
                                                 predicate:(nullable NSPredicate *)predicate
                                                     error:(NSError * _Nullable * _Nullable)error {
    elog_query_filter_t flt;
    memset(&flt, 0, sizeof(flt));
    flt.reverse = ((options & OSLogEnumeratorReverse) != 0);

    if (self.currentProcessOnly) {
        flt.has_pid = true;
        flt.pid = (uint32_t)getpid();
    }

    if (position) {
        if (position.kind == OSLogPositionKindDate && position.date) {
            NSTimeInterval t = [position.date timeIntervalSince1970];
            if (t > 0) {
                uint64_t ns = (uint64_t)(t * 1e9);
                if (flt.reverse)
                    flt.end_wall_ns = ns;
                else
                    flt.start_wall_ns = ns;
            }
        } else if (position.kind == OSLogPositionKindSinceEnd) {
            NSTimeInterval now = [[NSDate date] timeIntervalSince1970];
            NSTimeInterval t = now + position.offset;
            if (t > 0)
                flt.start_wall_ns = (uint64_t)(t * 1e9);
        } else if (position.kind == OSLogPositionKindSinceBoot) {
            struct timespec mono, wall;
            if (clock_gettime(CLOCK_MONOTONIC, &mono) == 0 &&
                clock_gettime(CLOCK_REALTIME, &wall) == 0) {
                double boot_sec = ((double)wall.tv_sec + (double)wall.tv_nsec / 1e9) -
                                  ((double)mono.tv_sec + (double)mono.tv_nsec / 1e9);
                double t = boot_sec + position.offset;
                if (t > 0)
                    flt.start_wall_ns = (uint64_t)(t * 1e9);
            }
        }
    }

    NSMutableArray *pinned = [NSMutableArray array];
    if (predicate) {
        extract_predicate_pushdown(predicate, &flt, pinned);
    }

    elog_record_list_t list;
    elog_record_list_init(&list);
    char errbuf[256];
    errbuf[0] = '\0';

    const char *dir = self.archivePath ? [self.archivePath UTF8String] : NULL;
    if (!elog_query_store(dir, self.liveStore ? true : false, &flt, &list, errbuf, sizeof(errbuf))) {
        elog_record_list_free(&list);
        if (error) {
            NSString *msg = errbuf[0] ? [NSString stringWithUTF8String:errbuf] : @"Failed to query log store";
            *error = [NSError errorWithDomain:OSLogErrorDomain code:EIO
                                     userInfo:@{NSLocalizedDescriptionKey: msg ?: @"Failed to query log store"}];
        }
        return nil;
    }

    NSMutableArray *entries = [NSMutableArray arrayWithCapacity:list.count];
    for (size_t i = 0; i < list.count; i++) {
        OSLogEntry *e = entry_from_record(&list.items[i]);
        if (!e)
            continue;
        if (predicate) {
            BOOL matched = NO;
            @try {
                matched = [predicate evaluateWithObject:e];
            } @catch (NSException *ex) {
                (void)ex;
                matched = NO;
            }
            if (!matched)
                continue;
        }
        [entries addObject:e];
    }

    elog_record_list_free(&list);
    return [[OSLogEnumerator alloc] initWithEntries:entries];
}

@end
