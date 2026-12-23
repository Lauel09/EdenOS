/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * UserNotifications.m -- EdenOS UserNotifications.framework implementation
 * backed by /System/Library/CoreServices/usernoted (com.apple.usernoted.client).
 */

#import "UserNotifications.h"
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <string.h>
#include <xpc/xpc.h>

NSString *const UNErrorDomain = @"UNErrorDomain";
NSString *const UNNotificationDefaultActionIdentifier = @"com.apple.UNNotificationDefaultActionIdentifier";
NSString *const UNNotificationDismissActionIdentifier = @"com.apple.UNNotificationDismissActionIdentifier";

NSString *const UNNotificationAttachmentOptionsTypeHintKey = @"typeHint";
NSString *const UNNotificationAttachmentOptionsThumbnailHiddenKey = @"thumbnailHidden";
NSString *const UNNotificationAttachmentOptionsThumbnailClippingRectKey = @"thumbnailClippingRect";
NSString *const UNNotificationAttachmentOptionsThumbnailTimeKey = @"thumbnailTime";

static const char *const kUserNotedService = "com.apple.usernoted.client";

/* -------------------------------------------------------------------------- */
/* UNNotificationAttachment                                                   */
/* -------------------------------------------------------------------------- */

static unsigned long long unAttachmentMaxSizeForType(NSString *uti) {
    /* Apple UNNotificationAttachment documented size limits:
     * Audio: 5 MB, Image: 10 MB, Movie: 50 MB. */
    static const unsigned long long kAudioMax = 5ULL * 1024ULL * 1024ULL;
    static const unsigned long long kImageMax = 10ULL * 1024ULL * 1024ULL;
    static const unsigned long long kMovieMax = 50ULL * 1024ULL * 1024ULL;

    if ([uti isEqualToString:@"public.aiff-audio"] ||
        [uti isEqualToString:@"public.aifc-audio"] ||
        [uti isEqualToString:@"com.microsoft.waveform-audio"] ||
        [uti isEqualToString:@"public.mp3"] ||
        [uti isEqualToString:@"public.mpeg-4-audio"] ||
        [uti isEqualToString:@"public.audio"]) {
        return kAudioMax;
    }
    if ([uti isEqualToString:@"public.mpeg"] ||
        [uti isEqualToString:@"public.mpeg-2-video"] ||
        [uti isEqualToString:@"public.mpeg-4"] ||
        [uti isEqualToString:@"public.avi"] ||
        [uti isEqualToString:@"com.apple.quicktime-movie"] ||
        [uti isEqualToString:@"com.apple.m4v-video"] ||
        [uti isEqualToString:@"public.3gpp"] ||
        [uti isEqualToString:@"public.3gpp2"] ||
        [uti isEqualToString:@"public.movie"] ||
        [uti isEqualToString:@"public.audiovisual-content"]) {
        return kMovieMax;
    }
    return kImageMax;
}

static BOOL unIsSupportedAttachmentUTI(NSString *uti) {
    if (!uti || [uti length] == 0) return NO;
    static NSSet *supported = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        supported = [[NSSet alloc] initWithObjects:
            /* Images */
            @"public.png",
            @"public.jpeg",
            @"public.jpeg-2000",
            @"com.compuserve.gif",
            @"public.tiff",
            @"public.heic",
            @"public.heif",
            @"org.webmproject.webp",
            @"com.microsoft.bmp",
            @"com.apple.icns",
            @"public.image",
            /* Audio */
            @"public.aiff-audio",
            @"public.aifc-audio",
            @"com.microsoft.waveform-audio",
            @"public.mp3",
            @"public.mpeg-4-audio",
            @"public.audio",
            /* Video / Movie */
            @"public.mpeg",
            @"public.mpeg-2-video",
            @"public.mpeg-4",
            @"public.avi",
            @"com.apple.quicktime-movie",
            @"com.apple.m4v-video",
            @"public.3gpp",
            @"public.3gpp2",
            @"public.movie",
            @"public.audiovisual-content",
            nil];
    });
    return [supported containsObject:uti];
}

static NSString *unAttachmentUTIForExtension(NSString *ext) {
    if (!ext || [ext length] == 0) return nil;
    NSString *lower = [ext lowercaseString];
    static NSDictionary *extMap = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        extMap = [[NSDictionary alloc] initWithObjectsAndKeys:
            /* Images */
            @"public.png", @"png",
            @"public.jpeg", @"jpg",
            @"public.jpeg", @"jpeg",
            @"public.jpeg-2000", @"jp2",
            @"com.compuserve.gif", @"gif",
            @"public.tiff", @"tif",
            @"public.tiff", @"tiff",
            @"public.heic", @"heic",
            @"public.heif", @"heif",
            @"org.webmproject.webp", @"webp",
            @"com.microsoft.bmp", @"bmp",
            @"com.apple.icns", @"icns",
            /* Audio */
            @"public.aiff-audio", @"aif",
            @"public.aiff-audio", @"aiff",
            @"public.aifc-audio", @"aifc",
            @"com.microsoft.waveform-audio", @"wav",
            @"com.microsoft.waveform-audio", @"wave",
            @"public.mp3", @"mp3",
            @"public.mpeg-4-audio", @"m4a",
            /* Video */
            @"public.mpeg", @"mpg",
            @"public.mpeg", @"mpeg",
            @"public.mpeg", @"mp2",
            @"public.mpeg-2-video", @"m2v",
            @"public.mpeg-4", @"mp4",
            @"com.apple.m4v-video", @"m4v",
            @"com.apple.quicktime-movie", @"mov",
            @"com.apple.quicktime-movie", @"qt",
            @"public.avi", @"avi",
            @"public.3gpp", @"3gp",
            @"public.3gpp2", @"3g2",
            nil];
    });
    return [extMap objectForKey:lower];
}

static NSError *unAttachmentError(UNErrorCode code, NSString *description) {
    NSDictionary *info = description
        ? [NSDictionary dictionaryWithObject:description forKey:NSLocalizedDescriptionKey]
        : nil;
    return [NSError errorWithDomain:UNErrorDomain code:code userInfo:info];
}

@implementation UNNotificationAttachment
@synthesize identifier = _identifier;
@synthesize URL = _URL;
@synthesize type = _type;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithIdentifier:(NSString *)identifier
                                URL:(NSURL *)URL
                               type:(NSString *)type
                            options:(NSDictionary *)options {
    self = [super init];
    if (self) {
        _identifier = [identifier copy];
        _URL = [URL copy];
        _type = [type copy];
        _options = [options copy];
    }
    return self;
}

+ (nullable instancetype)attachmentWithIdentifier:(NSString *)identifier
                                              URL:(NSURL *)URL
                                          options:(nullable NSDictionary *)options
                                            error:(NSError * _Nullable * _Nullable)error {
    if (!URL || ![URL isFileURL]) {
        if (error) {
            *error = unAttachmentError(UNErrorCodeAttachmentInvalidURL,
                                       @"Invalid attachment file URL");
        }
        return nil;
    }

    NSString *path = [URL path];
    BOOL isDir = NO;
    if (!path || [path length] == 0 ||
        ![[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir] || isDir) {
        if (error) {
            *error = unAttachmentError(UNErrorCodeAttachmentInvalidURL,
                                       @"Attachment file does not exist");
        }
        return nil;
    }

    NSString *resolvedType = nil;
    id hintObj = options ? [options objectForKey:UNNotificationAttachmentOptionsTypeHintKey] : nil;
    if (hintObj != nil) {
        if ([hintObj isKindOfClass:[NSString class]] && unIsSupportedAttachmentUTI((NSString *)hintObj)) {
            resolvedType = (NSString *)hintObj;
        } else {
            if (error) {
                *error = unAttachmentError(UNErrorCodeAttachmentUnrecognizedType,
                                           @"Unrecognized attachment file type");
            }
            return nil;
        }
    } else {
        resolvedType = unAttachmentUTIForExtension([URL pathExtension]);
        if (!resolvedType) {
            if (error) {
                *error = unAttachmentError(UNErrorCodeAttachmentUnrecognizedType,
                                           @"Unrecognized attachment file type");
            }
            return nil;
        }
    }

    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:NULL];
    if (attrs) {
        unsigned long long fileSize = [attrs fileSize];
        unsigned long long maxSize = unAttachmentMaxSizeForType(resolvedType);
        if (fileSize > maxSize) {
            if (error) {
                *error = unAttachmentError(UNErrorCodeAttachmentInvalidFileSize,
                                           @"Invalid attachment file size");
            }
            return nil;
        }
    }

    NSString *resolvedID = (identifier && [identifier length] > 0)
        ? identifier
        : [[NSUUID UUID] UUIDString];

    UNNotificationAttachment *att = [[self alloc] _initWithIdentifier:resolvedID
                                                                  URL:URL
                                                                 type:resolvedType
                                                              options:options];
    return [att autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] _initWithIdentifier:_identifier
                                                              URL:_URL
                                                             type:_type
                                                          options:_options];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_identifier forKey:@"identifier"];
    if ([_URL isFileURL] && [_URL path]) {
        [coder encodeObject:[_URL path] forKey:@"URLPath"];
    } else {
        [coder encodeObject:[_URL absoluteString] forKey:@"URLString"];
    }
    [coder encodeObject:_type forKey:@"type"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSString *ident = [coder decodeObjectOfClass:[NSString class] forKey:@"identifier"];
    NSString *urlPath = [coder decodeObjectOfClass:[NSString class] forKey:@"URLPath"];
    NSURL *url = nil;
    if (urlPath) {
        url = [NSURL fileURLWithPath:urlPath];
    } else {
        NSString *urlStr = [coder decodeObjectOfClass:[NSString class] forKey:@"URLString"];
        if (urlStr) {
            url = [NSURL URLWithString:urlStr];
        } else {
            url = [coder decodeObjectOfClass:[NSURL class] forKey:@"URL"];
        }
    }
    NSString *type = [coder decodeObjectOfClass:[NSString class] forKey:@"type"];
    if (!ident || !url || !type) {
        [self release];
        return nil;
    }
    return [self _initWithIdentifier:ident URL:url type:type options:nil];
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[UNNotificationAttachment class]]) return NO;
    UNNotificationAttachment *other = (UNNotificationAttachment *)object;
    BOOL idEq = (_identifier == other->_identifier) || [_identifier isEqualToString:other->_identifier];
    BOOL urlEq = (_URL == other->_URL) || [_URL isEqual:other->_URL];
    BOOL typeEq = (_type == other->_type) || [_type isEqualToString:other->_type];
    return idEq && urlEq && typeEq;
}

- (NSUInteger)hash {
    return [_identifier hash] ^ [_URL hash] ^ [_type hash];
}

- (void)dealloc {
    [_identifier release];
    [_URL release];
    [_type release];
    [_options release];
    [super dealloc];
}
@end

/* -------------------------------------------------------------------------- */
/* UNNotificationSound                                                        */
/* -------------------------------------------------------------------------- */

@implementation UNNotificationSound {
    NSString *_name;
}
@synthesize name = _name;

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)defaultSound {
    return [self soundNamed:@"default"];
}

+ (instancetype)soundNamed:(NSString *)name {
    UNNotificationSound *s = [[self alloc] init];
    s->_name = [name copy] ?: [@"default" copy];
    return [s autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationSound *c = [[[self class] allocWithZone:zone] init];
    c->_name = [_name copy];
    return c;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_name forKey:@"name"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        NSString *n = [coder decodeObjectOfClass:[NSString class] forKey:@"name"];
        _name = [n copy] ?: [@"default" copy];
    }
    return self;
}

- (void)dealloc {
    [_name release];
    [super dealloc];
}
@end

/* -------------------------------------------------------------------------- */
/* UNNotificationContent & UNMutableNotificationContent                       */
/* -------------------------------------------------------------------------- */

@implementation UNNotificationContent
@synthesize attachments = _attachments;
@synthesize title = _title;
@synthesize subtitle = _subtitle;
@synthesize body = _body;
@synthesize badge = _badge;
@synthesize sound = _sound;
@synthesize launchImageName = _launchImageName;
@synthesize userInfo = _userInfo;
@synthesize categoryIdentifier = _categoryIdentifier;
@synthesize threadIdentifier = _threadIdentifier;
@synthesize targetContentIdentifier = _targetContentIdentifier;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _attachments = [[NSArray alloc] init];
        _title = [@"" copy];
        _subtitle = [@"" copy];
        _body = [@"" copy];
        _launchImageName = [@"" copy];
        _userInfo = [[NSDictionary alloc] init];
        _categoryIdentifier = [@"" copy];
        _threadIdentifier = [@"" copy];
    }
    return self;
}

- (void)_copyFieldsTo:(UNNotificationContent *)dst {
    [dst->_attachments release]; dst->_attachments = [_attachments copy];
    [dst->_title release]; dst->_title = [_title copy];
    [dst->_subtitle release]; dst->_subtitle = [_subtitle copy];
    [dst->_body release]; dst->_body = [_body copy];
    [dst->_badge release]; dst->_badge = [_badge copy];
    [dst->_sound release]; dst->_sound = [_sound copy];
    [dst->_launchImageName release]; dst->_launchImageName = [_launchImageName copy];
    [dst->_userInfo release]; dst->_userInfo = [_userInfo copy];
    [dst->_categoryIdentifier release]; dst->_categoryIdentifier = [_categoryIdentifier copy];
    [dst->_threadIdentifier release]; dst->_threadIdentifier = [_threadIdentifier copy];
    [dst->_targetContentIdentifier release]; dst->_targetContentIdentifier = [_targetContentIdentifier copy];
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationContent *c = [[UNNotificationContent allocWithZone:zone] init];
    [self _copyFieldsTo:c];
    return c;
}

- (id)mutableCopyWithZone:(NSZone *)zone {
    UNMutableNotificationContent *c = [[UNMutableNotificationContent allocWithZone:zone] init];
    [self _copyFieldsTo:c];
    return c;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_attachments forKey:@"attachments"];
    [coder encodeObject:_title forKey:@"title"];
    [coder encodeObject:_subtitle forKey:@"subtitle"];
    [coder encodeObject:_body forKey:@"body"];
    [coder encodeObject:_badge forKey:@"badge"];
    [coder encodeObject:_sound forKey:@"sound"];
    [coder encodeObject:_launchImageName forKey:@"launchImageName"];
    [coder encodeObject:_userInfo forKey:@"userInfo"];
    [coder encodeObject:_categoryIdentifier forKey:@"categoryIdentifier"];
    [coder encodeObject:_threadIdentifier forKey:@"threadIdentifier"];
    [coder encodeObject:_targetContentIdentifier forKey:@"targetContentIdentifier"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        NSSet *attClasses = [NSSet setWithObjects:[NSArray class], [UNNotificationAttachment class], nil];
        NSArray *atts = [coder decodeObjectOfClasses:attClasses forKey:@"attachments"];
        _attachments = [atts copy] ?: [[NSArray alloc] init];
        _title = [[coder decodeObjectOfClass:[NSString class] forKey:@"title"] copy] ?: [@"" copy];
        _subtitle = [[coder decodeObjectOfClass:[NSString class] forKey:@"subtitle"] copy] ?: [@"" copy];
        _body = [[coder decodeObjectOfClass:[NSString class] forKey:@"body"] copy] ?: [@"" copy];
        _badge = [[coder decodeObjectOfClass:[NSNumber class] forKey:@"badge"] copy];
        _sound = [[coder decodeObjectOfClass:[UNNotificationSound class] forKey:@"sound"] copy];
        _launchImageName = [[coder decodeObjectOfClass:[NSString class] forKey:@"launchImageName"] copy] ?: [@"" copy];
        NSSet *uiClasses = [NSSet setWithObjects:[NSDictionary class], [NSArray class], [NSString class],
                                                 [NSNumber class], [NSData class], [NSDate class], nil];
        NSDictionary *ui = [coder decodeObjectOfClasses:uiClasses forKey:@"userInfo"];
        _userInfo = [ui copy] ?: [[NSDictionary alloc] init];
        _categoryIdentifier = [[coder decodeObjectOfClass:[NSString class] forKey:@"categoryIdentifier"] copy] ?: [@"" copy];
        _threadIdentifier = [[coder decodeObjectOfClass:[NSString class] forKey:@"threadIdentifier"] copy] ?: [@"" copy];
        _targetContentIdentifier = [[coder decodeObjectOfClass:[NSString class] forKey:@"targetContentIdentifier"] copy];
    }
    return self;
}

- (void)dealloc {
    [_attachments release];
    [_title release];
    [_subtitle release];
    [_body release];
    [_badge release];
    [_sound release];
    [_launchImageName release];
    [_userInfo release];
    [_categoryIdentifier release];
    [_threadIdentifier release];
    [_targetContentIdentifier release];
    [super dealloc];
}
@end

@implementation UNMutableNotificationContent
- (void)setAttachments:(NSArray<UNNotificationAttachment *> *)v { if (_attachments != v) { [_attachments release]; _attachments = [v copy] ?: [[NSArray alloc] init]; } }
- (void)setTitle:(NSString *)v { if (_title != v) { [_title release]; _title = [v copy] ?: [@"" copy]; } }
- (void)setSubtitle:(NSString *)v { if (_subtitle != v) { [_subtitle release]; _subtitle = [v copy] ?: [@"" copy]; } }
- (void)setBody:(NSString *)v { if (_body != v) { [_body release]; _body = [v copy] ?: [@"" copy]; } }
- (void)setBadge:(NSNumber *)v { if (_badge != v) { [_badge release]; _badge = [v copy]; } }
- (void)setSound:(UNNotificationSound *)v { if (_sound != v) { [_sound release]; _sound = [v copy]; } }
- (void)setLaunchImageName:(NSString *)v { if (_launchImageName != v) { [_launchImageName release]; _launchImageName = [v copy] ?: [@"" copy]; } }
- (void)setUserInfo:(NSDictionary *)v { if (_userInfo != v) { [_userInfo release]; _userInfo = [v copy] ?: [[NSDictionary alloc] init]; } }
- (void)setCategoryIdentifier:(NSString *)v { if (_categoryIdentifier != v) { [_categoryIdentifier release]; _categoryIdentifier = [v copy] ?: [@"" copy]; } }
- (void)setThreadIdentifier:(NSString *)v { if (_threadIdentifier != v) { [_threadIdentifier release]; _threadIdentifier = [v copy] ?: [@"" copy]; } }
- (void)setTargetContentIdentifier:(NSString *)v { if (_targetContentIdentifier != v) { [_targetContentIdentifier release]; _targetContentIdentifier = [v copy]; } }
@end

/* -------------------------------------------------------------------------- */
/* Triggers                                                                   */
/* -------------------------------------------------------------------------- */

@implementation UNNotificationTrigger
@synthesize repeats = _repeats;
- (id)copyWithZone:(NSZone *)zone {
    UNNotificationTrigger *t = [[[self class] allocWithZone:zone] init];
    t->_repeats = _repeats;
    return t;
}
@end

@implementation UNTimeIntervalNotificationTrigger
@synthesize timeInterval = _timeInterval;

+ (instancetype)triggerWithTimeInterval:(NSTimeInterval)timeInterval repeats:(BOOL)repeats {
    UNTimeIntervalNotificationTrigger *t = [[self alloc] init];
    t->_timeInterval = timeInterval > 0.0 ? timeInterval : 0.01;
    t->_repeats = repeats;
    t->_createdAt = [[NSDate date] retain];
    return [t autorelease];
}

- (NSDate *)nextTriggerDate {
    return [_createdAt dateByAddingTimeInterval:_timeInterval];
}

- (id)copyWithZone:(NSZone *)zone {
    UNTimeIntervalNotificationTrigger *t = [[[self class] allocWithZone:zone] init];
    t->_timeInterval = _timeInterval;
    t->_repeats = _repeats;
    t->_createdAt = [_createdAt copy];
    return t;
}

- (void)dealloc {
    [_createdAt release];
    [super dealloc];
}
@end

@implementation UNCalendarNotificationTrigger
@synthesize dateComponents = _dateComponents;

+ (instancetype)triggerWithDateMatchingComponents:(NSDateComponents *)dateComponents repeats:(BOOL)repeats {
    UNCalendarNotificationTrigger *t = [[self alloc] init];
    t->_dateComponents = [dateComponents copy];
    t->_repeats = repeats;
    return [t autorelease];
}

- (NSDate *)nextTriggerDate {
    NSCalendar *cal = [NSCalendar currentCalendar];
    if (cal && _dateComponents) {
        NSDate *d = [cal dateFromComponents:_dateComponents];
        if (d) return d;
    }
    return [NSDate dateWithTimeIntervalSinceNow:60.0];
}

- (id)copyWithZone:(NSZone *)zone {
    UNCalendarNotificationTrigger *t = [[[self class] allocWithZone:zone] init];
    t->_dateComponents = [_dateComponents copy];
    t->_repeats = _repeats;
    return t;
}

- (void)dealloc {
    [_dateComponents release];
    [super dealloc];
}
@end

/* -------------------------------------------------------------------------- */
/* Actions & Categories                                                       */
/* -------------------------------------------------------------------------- */

@implementation UNNotificationAction
@synthesize identifier = _identifier;
@synthesize title = _title;
@synthesize options = _options;

+ (instancetype)actionWithIdentifier:(NSString *)identifier
                               title:(NSString *)title
                             options:(UNNotificationActionOptions)options {
    UNNotificationAction *a = [[self alloc] init];
    a->_identifier = [identifier copy] ?: [@"" copy];
    a->_title = [title copy] ?: [@"" copy];
    a->_options = options;
    return [a autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationAction *a = [[[self class] allocWithZone:zone] init];
    a->_identifier = [_identifier copy];
    a->_title = [_title copy];
    a->_options = _options;
    return a;
}

- (void)dealloc {
    [_identifier release];
    [_title release];
    [super dealloc];
}
@end

@implementation UNTextInputNotificationAction
@synthesize textInputButtonTitle = _textInputButtonTitle;
@synthesize textInputPlaceholder = _textInputPlaceholder;

+ (instancetype)actionWithIdentifier:(NSString *)identifier
                               title:(NSString *)title
                             options:(UNNotificationActionOptions)options
                textInputButtonTitle:(NSString *)textInputButtonTitle
                textInputPlaceholder:(NSString *)textInputPlaceholder {
    UNTextInputNotificationAction *a = [[self alloc] init];
    a->_identifier = [identifier copy] ?: [@"" copy];
    a->_title = [title copy] ?: [@"" copy];
    a->_options = options;
    a->_textInputButtonTitle = [textInputButtonTitle copy] ?: [@"Send" copy];
    a->_textInputPlaceholder = [textInputPlaceholder copy] ?: [@"" copy];
    return [a autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    UNTextInputNotificationAction *a = [super copyWithZone:zone];
    a->_textInputButtonTitle = [_textInputButtonTitle copy];
    a->_textInputPlaceholder = [_textInputPlaceholder copy];
    return a;
}

- (void)dealloc {
    [_textInputButtonTitle release];
    [_textInputPlaceholder release];
    [super dealloc];
}
@end

@implementation UNNotificationCategory
@synthesize identifier = _identifier;
@synthesize actions = _actions;
@synthesize intentIdentifiers = _intentIdentifiers;
@synthesize options = _options;

+ (instancetype)categoryWithIdentifier:(NSString *)identifier
                               actions:(NSArray<UNNotificationAction *> *)actions
                     intentIdentifiers:(NSArray<NSString *> *)intentIdentifiers
                               options:(UNNotificationCategoryOptions)options {
    UNNotificationCategory *c = [[self alloc] init];
    c->_identifier = [identifier copy] ?: [@"" copy];
    c->_actions = [actions copy] ?: [[NSArray alloc] init];
    c->_intentIdentifiers = [intentIdentifiers copy] ?: [[NSArray alloc] init];
    c->_options = options;
    return [c autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationCategory *c = [[[self class] allocWithZone:zone] init];
    c->_identifier = [_identifier copy];
    c->_actions = [_actions copy];
    c->_intentIdentifiers = [_intentIdentifiers copy];
    c->_options = _options;
    return c;
}

- (void)dealloc {
    [_identifier release];
    [_actions release];
    [_intentIdentifiers release];
    [super dealloc];
}
@end

/* -------------------------------------------------------------------------- */
/* Request, Notification, Response, Settings                                  */
/* -------------------------------------------------------------------------- */

@implementation UNNotificationRequest
@synthesize identifier = _identifier;
@synthesize content = _content;
@synthesize trigger = _trigger;

+ (instancetype)requestWithIdentifier:(NSString *)identifier
                              content:(UNNotificationContent *)content
                              trigger:(UNNotificationTrigger *)trigger {
    UNNotificationRequest *r = [[self alloc] init];
    r->_identifier = [identifier copy] ?: [@"" copy];
    r->_content = [content copy] ?: [[UNNotificationContent alloc] init];
    r->_trigger = [trigger copy];
    return [r autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationRequest *r = [[[self class] allocWithZone:zone] init];
    r->_identifier = [_identifier copy];
    r->_content = [_content copy];
    r->_trigger = [_trigger copy];
    return r;
}

- (void)dealloc {
    [_identifier release];
    [_content release];
    [_trigger release];
    [super dealloc];
}
@end

@implementation UNNotification
@synthesize date = _date;
@synthesize request = _request;
@synthesize dndSuppressed = _dndSuppressed;

- (instancetype)_initWithDate:(NSDate *)date request:(UNNotificationRequest *)request dndSuppressed:(BOOL)suppressed {
    self = [super init];
    if (self) {
        _date = [date copy] ?: [[NSDate date] retain];
        _request = [request copy];
        _dndSuppressed = suppressed;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotification *n = [[[self class] allocWithZone:zone] init];
    n->_date = [_date copy];
    n->_request = [_request copy];
    n->_dndSuppressed = _dndSuppressed;
    return n;
}

- (void)dealloc {
    [_date release];
    [_request release];
    [super dealloc];
}
@end

@implementation UNNotificationResponse
@synthesize notification = _notification;
@synthesize actionIdentifier = _actionIdentifier;

- (instancetype)_initWithNotification:(UNNotification *)notification actionIdentifier:(NSString *)actionId {
    self = [super init];
    if (self) {
        _notification = [notification copy];
        _actionIdentifier = [actionId copy] ?: [UNNotificationDefaultActionIdentifier copy];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationResponse *r = [[[self class] allocWithZone:zone] init];
    r->_notification = [_notification copy];
    r->_actionIdentifier = [_actionIdentifier copy];
    return r;
}

- (void)dealloc {
    [_notification release];
    [_actionIdentifier release];
    [super dealloc];
}
@end

@implementation UNTextInputNotificationResponse
@synthesize userText = _userText;

- (instancetype)_initWithNotification:(UNNotification *)notification
                     actionIdentifier:(NSString *)actionId
                             userText:(NSString *)userText {
    self = [super _initWithNotification:notification actionIdentifier:actionId];
    if (self) {
        _userText = [userText copy] ?: [@"" copy];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    UNTextInputNotificationResponse *r = [super copyWithZone:zone];
    r->_userText = [_userText copy];
    return r;
}

- (void)dealloc {
    [_userText release];
    [super dealloc];
}
@end

@implementation UNNotificationSettings
@synthesize authorizationStatus = _authorizationStatus;
@synthesize soundSetting = _soundSetting;
@synthesize badgeSetting = _badgeSetting;
@synthesize alertSetting = _alertSetting;
@synthesize notificationCenterSetting = _notificationCenterSetting;
@synthesize lockScreenSetting = _lockScreenSetting;
@synthesize alertStyle = _alertStyle;

- (instancetype)_initDefaultAuthorized {
    self = [super init];
    if (self) {
        _authorizationStatus = UNAuthorizationStatusAuthorized;
        _soundSetting = UNNotificationSettingEnabled;
        _badgeSetting = UNNotificationSettingEnabled;
        _alertSetting = UNNotificationSettingEnabled;
        _notificationCenterSetting = UNNotificationSettingEnabled;
        _lockScreenSetting = UNNotificationSettingEnabled;
        _alertStyle = UNAlertStyleBanner;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    UNNotificationSettings *s = [[[self class] allocWithZone:zone] init];
    s->_authorizationStatus = _authorizationStatus;
    s->_soundSetting = _soundSetting;
    s->_badgeSetting = _badgeSetting;
    s->_alertSetting = _alertSetting;
    s->_notificationCenterSetting = _notificationCenterSetting;
    s->_lockScreenSetting = _lockScreenSetting;
    s->_alertStyle = _alertStyle;
    return s;
}
@end

/* -------------------------------------------------------------------------- */
/* UNUserNotificationCenter                                                   */
/* -------------------------------------------------------------------------- */

static NSString *currentBundleID(void) {
    NSString *bid = [[NSBundle mainBundle] bundleIdentifier];
    if (bid && [bid length] > 0) return bid;
    NSString *pname = [[NSProcessInfo processInfo] processName];
    if (pname && [pname length] > 0) {
        return [NSString stringWithFormat:@"com.edenos.proc.%@", pname];
    }
    return @"com.edenos.unknown";
}

static NSString *xpcStr(xpc_object_t d, const char *k) {
    const char *s = xpc_dictionary_get_string(d, k);
    return s ? [NSString stringWithUTF8String:s] : @"";
}

@implementation UNUserNotificationCenter {
    id<UNUserNotificationCenterDelegate> _delegate;
    NSSet *_categories;
    xpc_connection_t _conn;
    dispatch_queue_t _queue;
    pthread_mutex_t _mu;
}
@synthesize delegate = _delegate;

+ (UNUserNotificationCenter *)currentNotificationCenter {
    static UNUserNotificationCenter *shared = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        shared = [[UNUserNotificationCenter alloc] init];
    });
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        pthread_mutex_init(&_mu, NULL);
        _categories = [[NSSet alloc] init];
        _queue = dispatch_queue_create("com.apple.usernotifications.client", DISPATCH_QUEUE_SERIAL);
        [self _ensureConnection];
    }
    return self;
}

- (BOOL)supportsContentExtensions {
    return NO;
}

- (xpc_connection_t)_ensureConnection {
    pthread_mutex_lock(&_mu);
    if (!_conn) {
        _conn = xpc_connection_create_mach_service(kUserNotedService, _queue, 0);
        if (_conn) {
            UNUserNotificationCenter *weakSelf = self;
            xpc_connection_set_event_handler(_conn, ^(xpc_object_t event) {
                if (xpc_get_type(event) == XPC_TYPE_DICTIONARY) {
                    const char *type = xpc_dictionary_get_string(event, "type");
                    if (type && strcmp(type, "action_response") == 0) {
                        [weakSelf _handleActionResponseXPC:event];
                    }
                }
            });
            xpc_connection_resume(_conn);

            xpc_object_t reg = xpc_dictionary_create(NULL, NULL, 0);
            xpc_dictionary_set_string(reg, "op", "register_client");
            xpc_dictionary_set_string(reg, "bundle_id", [currentBundleID() UTF8String]);
            xpc_connection_send_message(_conn, reg);
            xpc_release(reg);
        }
    }
    xpc_connection_t c = _conn;
    pthread_mutex_unlock(&_mu);
    return c;
}

- (void)_handleActionResponseXPC:(xpc_object_t)event {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    id<UNUserNotificationCenterDelegate> del = _delegate;
    if (del && [del respondsToSelector:@selector(userNotificationCenter:didReceiveNotificationResponse:withCompletionHandler:)]) {
        UNMutableNotificationContent *content = [[[UNMutableNotificationContent alloc] init] autorelease];
        content.title = xpcStr(event, "title");
        content.subtitle = xpcStr(event, "subtitle");
        content.body = xpcStr(event, "body");
        content.categoryIdentifier = xpcStr(event, "category_id");
        content.threadIdentifier = xpcStr(event, "thread_id");

        NSString *nid = xpcStr(event, "id");
        UNNotificationRequest *req = [UNNotificationRequest requestWithIdentifier:nid content:content trigger:nil];
        double ts = xpc_dictionary_get_double(event, "delivered_at");
        NSDate *dt = ts > 0 ? [NSDate dateWithTimeIntervalSince1970:ts] : [NSDate date];
        UNNotification *notif = [[[UNNotification alloc] _initWithDate:dt request:req dndSuppressed:NO] autorelease];

        NSString *actId = xpcStr(event, "action_id");
        const char *ut = xpc_dictionary_get_string(event, "user_text");
        UNNotificationResponse *resp = nil;
        if (ut) {
            resp = [[[UNTextInputNotificationResponse alloc] _initWithNotification:notif
                                                                  actionIdentifier:actId
                                                                          userText:[NSString stringWithUTF8String:ut]] autorelease];
        } else {
            resp = [[[UNNotificationResponse alloc] _initWithNotification:notif
                                                         actionIdentifier:actId] autorelease];
        }
        [del userNotificationCenter:self didReceiveNotificationResponse:resp withCompletionHandler:^{}];
    }
    [pool drain];
}

- (void)requestAuthorizationWithOptions:(UNAuthorizationOptions)options
                      completionHandler:(void (^)(BOOL granted, NSError *error))completionHandler {
    (void)options;
    /* FREEDOM policy: always authorized immediately without blocking popups */
    if (completionHandler) {
        completionHandler(YES, nil);
    }
}

- (void)getNotificationSettingsWithCompletionHandler:(void (^)(UNNotificationSettings *settings))completionHandler {
    if (!completionHandler) return;
    UNNotificationSettings *s = [[[UNNotificationSettings alloc] _initDefaultAuthorized] autorelease];
    completionHandler(s);
}

- (void)setNotificationCategories:(NSSet *)categories {
    pthread_mutex_lock(&_mu);
    [_categories release];
    _categories = [categories copy] ?: [[NSSet alloc] init];
    pthread_mutex_unlock(&_mu);
}

- (void)getNotificationCategoriesWithCompletionHandler:(void (^)(NSSet *categories))completionHandler {
    if (!completionHandler) return;
    pthread_mutex_lock(&_mu);
    NSSet *copy = [_categories copy];
    pthread_mutex_unlock(&_mu);
    completionHandler([copy autorelease]);
}

- (void)addNotificationRequest:(UNNotificationRequest *)request
         withCompletionHandler:(void (^)(NSError *error))completionHandler {
    if (!request) {
        if (completionHandler) {
            completionHandler([NSError errorWithDomain:UNErrorDomain code:1 userInfo:nil]);
        }
        return;
    }

    xpc_connection_t conn = [self _ensureConnection];
    if (!conn) {
        if (completionHandler) {
            completionHandler([NSError errorWithDomain:UNErrorDomain code:2 userInfo:nil]);
        }
        return;
    }

    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "add_request");
    xpc_dictionary_set_string(msg, "id", [request.identifier UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_dictionary_set_string(msg, "title", [request.content.title UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "subtitle", [request.content.subtitle UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "body", [request.content.body UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "category_id", [request.content.categoryIdentifier UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "thread_id", [request.content.threadIdentifier UTF8String] ?: "");
    xpc_dictionary_set_string(msg, "sound", [request.content.sound.name UTF8String] ?: "");
    xpc_dictionary_set_int64(msg, "badge", request.content.badge ? [request.content.badge longLongValue] : 0);

    if (request.content.userInfo && [request.content.userInfo count] > 0) {
        NSData *plist = [NSPropertyListSerialization dataWithPropertyList:request.content.userInfo
                                                                   format:NSPropertyListBinaryFormat_v1_0
                                                                  options:0
                                                                    error:NULL];
        if (plist && [plist length] > 0) {
            xpc_dictionary_set_data(msg, "user_info", [plist bytes], [plist length]);
        }
    }

    if ([request.trigger isKindOfClass:[UNTimeIntervalNotificationTrigger class]]) {
        UNTimeIntervalNotificationTrigger *ti = (UNTimeIntervalNotificationTrigger *)request.trigger;
        xpc_dictionary_set_int64(msg, "trigger_type", 1);
        xpc_dictionary_set_double(msg, "fire_at", [[ti nextTriggerDate] timeIntervalSince1970]);
        xpc_dictionary_set_double(msg, "interval", ti.timeInterval);
        xpc_dictionary_set_bool(msg, "repeats", ti.repeats);
    } else if ([request.trigger isKindOfClass:[UNCalendarNotificationTrigger class]]) {
        UNCalendarNotificationTrigger *ct = (UNCalendarNotificationTrigger *)request.trigger;
        xpc_dictionary_set_int64(msg, "trigger_type", 2);
        xpc_dictionary_set_double(msg, "fire_at", [[ct nextTriggerDate] timeIntervalSince1970]);
        xpc_dictionary_set_bool(msg, "repeats", ct.repeats);
    } else {
        xpc_dictionary_set_int64(msg, "trigger_type", 0);
        xpc_dictionary_set_double(msg, "fire_at", 0.0);
    }

    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);

    NSError *err = nil;
    if (!rep || xpc_get_type(rep) != XPC_TYPE_DICTIONARY || !xpc_dictionary_get_bool(rep, "ok")) {
        err = [NSError errorWithDomain:UNErrorDomain code:3 userInfo:nil];
    }
    if (rep) xpc_release(rep);

    if (completionHandler) completionHandler(err);
}

- (void)getPendingNotificationRequestsWithCompletionHandler:(void (^)(NSArray<UNNotificationRequest *> *requests))completionHandler {
    if (!completionHandler) return;
    NSMutableArray *result = [NSMutableArray array];
    xpc_connection_t conn = [self _ensureConnection];
    if (conn) {
        xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "op", "get_pending");
        xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
        xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
        xpc_release(msg);
        if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
            xpc_object_t items = xpc_dictionary_get_value(rep, "items");
            if (items && xpc_get_type(items) == XPC_TYPE_ARRAY) {
                size_t n = xpc_array_get_count(items);
                for (size_t i = 0; i < n; i++) {
                    xpc_object_t d = xpc_array_get_value(items, i);
                    if (!d || xpc_get_type(d) != XPC_TYPE_DICTIONARY) continue;
                    UNMutableNotificationContent *c = [[[UNMutableNotificationContent alloc] init] autorelease];
                    c.title = xpcStr(d, "title");
                    c.subtitle = xpcStr(d, "subtitle");
                    c.body = xpcStr(d, "body");
                    c.categoryIdentifier = xpcStr(d, "category_id");
                    c.threadIdentifier = xpcStr(d, "thread_id");
                    int64_t badge = xpc_dictionary_get_int64(d, "badge");
                    if (badge > 0) c.badge = [NSNumber numberWithLongLong:badge];
                    double iv = xpc_dictionary_get_double(d, "interval");
                    BOOL repFlag = xpc_dictionary_get_bool(d, "repeats");
                    UNNotificationTrigger *trig = iv > 0.0
                        ? [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:iv repeats:repFlag]
                        : nil;
                    [result addObject:[UNNotificationRequest requestWithIdentifier:xpcStr(d, "id")
                                                                           content:c
                                                                           trigger:trig]];
                }
            }
        }
        if (rep) xpc_release(rep);
    }
    completionHandler(result);
}

- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray<NSString *> *)identifiers {
    xpc_connection_t conn = [self _ensureConnection];
    if (!conn || !identifiers || [identifiers count] == 0) return;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "remove_pending");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    for (NSString *s in identifiers) {
        xpc_array_set_string(arr, XPC_ARRAY_APPEND, [s UTF8String]);
    }
    xpc_dictionary_set_value(msg, "ids", arr);
    xpc_release(arr);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    if (rep) xpc_release(rep);
}

- (void)removeAllPendingNotificationRequests {
    xpc_connection_t conn = [self _ensureConnection];
    if (!conn) return;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "remove_pending");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    if (rep) xpc_release(rep);
}

- (void)getDeliveredNotificationsWithCompletionHandler:(void (^)(NSArray<UNNotification *> *notifications))completionHandler {
    if (!completionHandler) return;
    NSMutableArray *result = [NSMutableArray array];
    xpc_connection_t conn = [self _ensureConnection];
    if (conn) {
        xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "op", "get_delivered");
        xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
        xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
        xpc_release(msg);
        if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
            xpc_object_t items = xpc_dictionary_get_value(rep, "items");
            if (items && xpc_get_type(items) == XPC_TYPE_ARRAY) {
                size_t n = xpc_array_get_count(items);
                for (size_t i = 0; i < n; i++) {
                    xpc_object_t d = xpc_array_get_value(items, i);
                    if (!d || xpc_get_type(d) != XPC_TYPE_DICTIONARY) continue;
                    UNMutableNotificationContent *c = [[[UNMutableNotificationContent alloc] init] autorelease];
                    c.title = xpcStr(d, "title");
                    c.subtitle = xpcStr(d, "subtitle");
                    c.body = xpcStr(d, "body");
                    c.categoryIdentifier = xpcStr(d, "category_id");
                    c.threadIdentifier = xpcStr(d, "thread_id");
                    int64_t badge = xpc_dictionary_get_int64(d, "badge");
                    if (badge > 0) c.badge = [NSNumber numberWithLongLong:badge];
                    size_t ulen = 0;
                    const void *ubytes = xpc_dictionary_get_data(d, "user_info", &ulen);
                    if (ubytes && ulen > 0) {
                        NSData *udata = [NSData dataWithBytes:ubytes length:ulen];
                        id obj = [NSPropertyListSerialization propertyListWithData:udata options:0 format:NULL error:NULL];
                        if ([obj isKindOfClass:[NSDictionary class]]) c.userInfo = obj;
                    }
                    UNNotificationRequest *req = [UNNotificationRequest requestWithIdentifier:xpcStr(d, "id")
                                                                                      content:c
                                                                                      trigger:nil];
                    double ts = xpc_dictionary_get_double(d, "delivered_at");
                    BOOL sup = xpc_dictionary_get_bool(d, "dnd_suppressed");
                    UNNotification *nobj = [[[UNNotification alloc]
                        _initWithDate:[NSDate dateWithTimeIntervalSince1970:ts]
                              request:req
                        dndSuppressed:sup] autorelease];
                    [result addObject:nobj];
                }
            }
        }
        if (rep) xpc_release(rep);
    }
    completionHandler(result);
}

- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray<NSString *> *)identifiers {
    xpc_connection_t conn = [self _ensureConnection];
    if (!conn || !identifiers || [identifiers count] == 0) return;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "remove_delivered");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    for (NSString *s in identifiers) {
        xpc_array_set_string(arr, XPC_ARRAY_APPEND, [s UTF8String]);
    }
    xpc_dictionary_set_value(msg, "ids", arr);
    xpc_release(arr);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    if (rep) xpc_release(rep);
}

- (void)removeAllDeliveredNotifications {
    xpc_connection_t conn = [self _ensureConnection];
    if (!conn) return;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "remove_delivered");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    if (rep) xpc_release(rep);
}

+ (BOOL)isDoNotDisturbEnabled {
    xpc_connection_t conn = [[self currentNotificationCenter] _ensureConnection];
    if (!conn) return NO;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "get_dnd");
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    BOOL dnd = NO;
    if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
        dnd = xpc_dictionary_get_bool(rep, "dnd") ? YES : NO;
    }
    if (rep) xpc_release(rep);
    return dnd;
}

+ (BOOL)setDoNotDisturbEnabled:(BOOL)enabled {
    xpc_connection_t conn = [[self currentNotificationCenter] _ensureConnection];
    if (!conn) return NO;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "set_dnd");
    xpc_dictionary_set_bool(msg, "enabled", enabled ? true : false);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    BOOL ok = NO;
    if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
        ok = xpc_dictionary_get_bool(rep, "ok") ? YES : NO;
    }
    if (rep) xpc_release(rep);
    return ok;
}

- (BOOL)triggerActionIdentifier:(NSString *)actionIdentifier
      forNotificationIdentifier:(NSString *)notificationIdentifier
                       userText:(NSString *)userText {
    xpc_connection_t conn = [self _ensureConnection];
    if (!conn || !notificationIdentifier) return NO;
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "trigger_action");
    xpc_dictionary_set_string(msg, "bundle_id", [currentBundleID() UTF8String]);
    xpc_dictionary_set_string(msg, "id", [notificationIdentifier UTF8String]);
    xpc_dictionary_set_string(msg, "action_id", [actionIdentifier UTF8String] ?: [UNNotificationDefaultActionIdentifier UTF8String]);
    if (userText) {
        xpc_dictionary_set_string(msg, "user_text", [userText UTF8String]);
    }
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_release(msg);
    BOOL ok = NO;
    if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
        ok = xpc_dictionary_get_bool(rep, "ok") ? YES : NO;
        if (ok) {
            [self _handleActionResponseXPC:rep];
        }
    }
    if (rep) xpc_release(rep);
    return ok;
}

@end
