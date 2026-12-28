// SPDX-License-Identifier: MPL-2.0
//
// EdenOpenDirectory.m -- POSIX-backed OpenDirectory.framework for EdenOS.
// Implements ODSession, ODNode, ODQuery, ODRecord, and standard OD constants
// backed by POSIX passwd/group databases for /Local/Default queries.

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include "Framework/CFOpenDirectory/CFOpenDirectory.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pthread.h>
#include <pwd.h>
#include <spawn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char *crypt(const char *key, const char *salt);
extern char **environ;

enum {
	kODErrorSuccess = 0,
	kODErrorNodeUnknownName = 2000,
	kODErrorNodeUnknownType = 2001,
	kODErrorQueryInvalidMatchType = 3000,
	kODErrorRecordParameterError = 4100,
	kODErrorRecordReadOnlyNode = 4103,
	kODErrorCredentialsInvalid = 5100,
};

// Exported ABI symbols not supplied by Core/constants.c.
FOUNDATION_EXPORT NSString *const ODFrameworkErrorDomain;
CF_EXPORT const CFStringRef kODErrorDomainFramework;
FOUNDATION_EXPORT NSString *const ODSessionProxyAddress;
FOUNDATION_EXPORT NSString *const ODSessionProxyPort;
FOUNDATION_EXPORT NSString *const ODSessionProxyUsername;
FOUNDATION_EXPORT NSString *const ODSessionProxyPassword;

NSString *const ODFrameworkErrorDomain = @"com.apple.OpenDirectory";
const CFStringRef kODErrorDomainFramework = CFSTR("com.apple.OpenDirectory");
NSString *const ODSessionProxyAddress = @"ProxyAddress";
NSString *const ODSessionProxyPort = @"ProxyPort";
NSString *const ODSessionProxyUsername = @"ProxyUsername";
NSString *const ODSessionProxyPassword = @"ProxyPassword";

// Apple's kODSessionDefault is a NULL sentinel meaning the default local session.
ODSessionRef kODSessionDefault = NULL;

static BOOL od_verify_local_password(NSString *user, NSString *password);

static pthread_mutex_t g_od_posix_lock = PTHREAD_MUTEX_INITIALIZER;

static NSError *
od_make_error(NSInteger code, NSString *reason)
{
	NSDictionary *info = @{
		NSLocalizedDescriptionKey : reason ?: @"OpenDirectory error",
		NSLocalizedFailureReasonErrorKey : reason ?: @"OpenDirectory error",
	};
	return [NSError errorWithDomain:ODFrameworkErrorDomain code:code userInfo:info];
}

static void
od_set_error(NSError **outError, NSInteger code, NSString *reason)
{
	if (outError != NULL) {
		*outError = od_make_error(code, reason);
	}
}

static NSString *
od_string_from_cstr(const char *s, NSString *fallback)
{
	if (s == NULL || s[0] == '\0') {
		return fallback;
	}
	NSString *str = [NSString stringWithUTF8String:s];
	return str ?: fallback;
}

static NSString *
od_gecos_fullname(const char *gecos, NSString *fallback)
{
	if (gecos == NULL || gecos[0] == '\0') {
		return fallback;
	}
	const char *comma = strchr(gecos, ',');
	if (comma != NULL) {
		size_t len = (size_t)(comma - gecos);
		if (len == 0) {
			return fallback;
		}
		NSString *sub = [[NSString alloc] initWithBytes:gecos
							 length:len
						       encoding:NSUTF8StringEncoding];
		return sub ?: fallback;
	}
	return od_string_from_cstr(gecos, fallback);
}

static BOOL
od_value_matches(NSString *candidate, NSString *pattern, ODMatchType matchType)
{
	if (matchType == kODMatchAny) {
		return YES;
	}
	if (candidate == nil || pattern == nil) {
		return NO;
	}
	switch (matchType) {
	case kODMatchEqualTo:
		return [candidate isEqualToString:pattern];
	case kODMatchInsensitiveEqualTo:
		return [candidate caseInsensitiveCompare:pattern] == NSOrderedSame;
	case kODMatchBeginsWith:
		return [candidate hasPrefix:pattern];
	case kODMatchInsensitiveBeginsWith:
		return [candidate rangeOfString:pattern
					options:(NSCaseInsensitiveSearch | NSAnchoredSearch)]
			   .location != NSNotFound;
	case kODMatchEndsWith:
		return [candidate hasSuffix:pattern];
	case kODMatchInsensitiveEndsWith:
		return [candidate rangeOfString:pattern
					options:(NSCaseInsensitiveSearch | NSAnchoredSearch |
						 NSBackwardsSearch)]
			   .location != NSNotFound;
	case kODMatchContains:
		return [candidate rangeOfString:pattern].location != NSNotFound;
	case kODMatchInsensitiveContains:
		return [candidate rangeOfString:pattern options:NSCaseInsensitiveSearch].location !=
		    NSNotFound;
	default:
		return NO;
	}
}

static NSArray *
od_normalize_string_list(id valueOrList)
{
	if (valueOrList == nil) {
		return @[];
	}
	if ([valueOrList isKindOfClass:[NSArray class]]) {
		NSMutableArray *out = [NSMutableArray array];
		for (id item in (NSArray *)valueOrList) {
			if ([item isKindOfClass:[NSString class]]) {
				[out addObject:item];
			} else if ([item isKindOfClass:[NSData class]]) {
				NSString *s = [[NSString alloc] initWithData:(NSData *)item
								    encoding:NSUTF8StringEncoding];
				if (s != nil) {
					[out addObject:s];
				}
			}
		}
		return out;
	}
	if ([valueOrList isKindOfClass:[NSString class]]) {
		return @[ valueOrList ];
	}
	if ([valueOrList isKindOfClass:[NSData class]]) {
		NSString *s = [[NSString alloc] initWithData:(NSData *)valueOrList
						    encoding:NSUTF8StringEncoding];
		return s ? @[ s ] : @[];
	}
	return @[];
}

// ============================================================================
// ODRecord
// ============================================================================

@interface ODRecord : NSObject
@property (nonatomic, readonly, copy) NSString *recordType;
@property (nonatomic, readonly, copy) NSString *recordName;
- (NSDictionary *)recordDetailsForAttributes:(NSArray *)inAttributes error:(NSError **)outError;
- (NSArray *)valuesForAttribute:(ODAttributeType)inAttribute error:(NSError **)outError;
- (BOOL)synchronizeAndReturnError:(NSError **)outError;
- (BOOL)verifyPassword:(NSString *)inPassword error:(NSError **)outError;
- (BOOL)setValue:(id)inValueOrValues
    forAttribute:(ODAttributeType)inAttribute
	   error:(NSError **)outError;
- (BOOL)removeValuesForAttribute:(ODAttributeType)inAttribute error:(NSError **)outError;
- (BOOL)addValue:(id)inValue
     toAttribute:(ODAttributeType)inAttribute
	   error:(NSError **)outError;
- (BOOL)removeValue:(id)inValue
      fromAttribute:(ODAttributeType)inAttribute
	      error:(NSError **)outError;
- (BOOL)deleteRecordAndReturnError:(NSError **)outError;
@end

@interface ODRecord () {
	NSString *_recordType;
	NSString *_recordName;
	NSDictionary *_attributes;
}
- (instancetype)_initWithRecordType:(NSString *)type
			 recordName:(NSString *)name
			 attributes:(NSDictionary *)attributes;
@end

@implementation ODRecord

- (instancetype)_initWithRecordType:(NSString *)type
			 recordName:(NSString *)name
			 attributes:(NSDictionary *)attributes
{
	self = [super init];
	if (self != nil) {
		_recordType = [type copy];
		_recordName = [name copy];
		_attributes = [attributes copy] ?: @{};
	}
	return self;
}

- (NSString *)recordType
{
	return _recordType;
}

- (NSString *)recordName
{
	return _recordName;
}

- (NSArray *)valuesForAttribute:(ODAttributeType)inAttribute error:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	if (inAttribute == nil) {
		return nil;
	}
	NSArray *vals = _attributes[inAttribute];
	return vals ? [vals copy] : nil;
}

- (NSDictionary *)recordDetailsForAttributes:(NSArray *)inAttributes error:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	if (inAttributes == nil || inAttributes.count == 0) {
		return [_attributes copy];
	}
	NSMutableDictionary *result = [NSMutableDictionary dictionary];
	for (id attr in inAttributes) {
		if (![attr isKindOfClass:[NSString class]]) {
			continue;
		}
		NSString *key = (NSString *)attr;
		if ([key isEqualToString:kODAttributeTypeAllAttributes] ||
		    [key isEqualToString:kODAttributeTypeStandardOnly]) {
			[result addEntriesFromDictionary:_attributes];
			continue;
		}
		NSArray *vals = _attributes[key];
		if (vals != nil) {
			result[key] = [vals copy];
		}
	}
	return result;
}

- (BOOL)synchronizeAndReturnError:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	return YES;
}

- (BOOL)verifyPassword:(NSString *)inPassword error:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	if (inPassword == nil || _recordName == nil) {
		od_set_error(outError, kODErrorRecordParameterError, @"Invalid password verification parameters.");
		return NO;
	}
	if (od_verify_local_password(_recordName, inPassword)) {
		return YES;
	}
	od_set_error(outError, kODErrorCredentialsInvalid, @"Authentication failed.");
	return NO;
}

- (BOOL)setValue:(id)inValueOrValues
    forAttribute:(ODAttributeType)inAttribute
	   error:(NSError **)outError
{
	(void)inValueOrValues;
	(void)inAttribute;
	od_set_error(outError, kODErrorRecordReadOnlyNode, @"Local directory node is read-only.");
	return NO;
}

- (BOOL)removeValuesForAttribute:(ODAttributeType)inAttribute error:(NSError **)outError
{
	(void)inAttribute;
	od_set_error(outError, kODErrorRecordReadOnlyNode, @"Local directory node is read-only.");
	return NO;
}

- (BOOL)addValue:(id)inValue
     toAttribute:(ODAttributeType)inAttribute
	   error:(NSError **)outError
{
	(void)inValue;
	(void)inAttribute;
	od_set_error(outError, kODErrorRecordReadOnlyNode, @"Local directory node is read-only.");
	return NO;
}

- (BOOL)removeValue:(id)inValue
      fromAttribute:(ODAttributeType)inAttribute
	      error:(NSError **)outError
{
	(void)inValue;
	(void)inAttribute;
	od_set_error(outError, kODErrorRecordReadOnlyNode, @"Local directory node is read-only.");
	return NO;
}

- (BOOL)deleteRecordAndReturnError:(NSError **)outError
{
	od_set_error(outError, kODErrorRecordReadOnlyNode, @"Local directory node is read-only.");
	return NO;
}

- (NSString *)description
{
	return [NSString stringWithFormat:@"<ODRecord %p type=%@ name=%@>", (void *)self,
					  _recordType, _recordName];
}

@end

static ODRecord *
od_record_from_passwd(const struct passwd *pw, NSString *nodeName)
{
	if (pw == NULL || pw->pw_name == NULL) {
		return nil;
	}
	NSString *name = od_string_from_cstr(pw->pw_name, @"");
	NSString *shell = od_string_from_cstr(pw->pw_shell, @"/bin/sh");
	NSString *home = od_string_from_cstr(pw->pw_dir, @"/");
	NSString *uidStr = [NSString stringWithFormat:@"%u", (unsigned int)pw->pw_uid];
	NSString *gidStr = [NSString stringWithFormat:@"%u", (unsigned int)pw->pw_gid];
	NSString *fullName = od_gecos_fullname(pw->pw_gecos, name);
	NSString *loc = nodeName ?: @"/Local/Default";

	NSDictionary *attrs = @{
		kODAttributeTypeRecordName : @[ name ],
		kODAttributeTypeRecordType : @[ kODRecordTypeUsers ],
		kODAttributeTypeUserShell : @[ shell ],
		kODAttributeTypeNFSHomeDirectory : @[ home ],
		kODAttributeTypeUniqueID : @[ uidStr ],
		kODAttributeTypePrimaryGroupID : @[ gidStr ],
		kODAttributeTypeFullName : @[ fullName ],
		kODAttributeTypeMetaNodeLocation : @[ loc ],
	};
	return [[ODRecord alloc] _initWithRecordType:kODRecordTypeUsers
					  recordName:name
					  attributes:attrs];
}

static ODRecord *
od_record_from_group(const struct group *gr, NSString *nodeName)
{
	if (gr == NULL || gr->gr_name == NULL) {
		return nil;
	}
	NSString *name = od_string_from_cstr(gr->gr_name, @"");
	NSString *gidStr = [NSString stringWithFormat:@"%u", (unsigned int)gr->gr_gid];
	NSString *loc = nodeName ?: @"/Local/Default";
	NSMutableArray *members = [NSMutableArray array];
	if (gr->gr_mem != NULL) {
		for (char **p = gr->gr_mem; *p != NULL; p++) {
			NSString *m = od_string_from_cstr(*p, nil);
			if (m != nil) {
				[members addObject:m];
			}
		}
	}

	NSMutableDictionary *attrs = [NSMutableDictionary dictionaryWithDictionary:@{
		kODAttributeTypeRecordName : @[ name ],
		kODAttributeTypeRecordType : @[ kODRecordTypeGroups ],
		kODAttributeTypePrimaryGroupID : @[ gidStr ],
		kODAttributeTypeMetaNodeLocation : @[ loc ],
	}];
	if (members.count > 0) {
		attrs[kODAttributeTypeGroupMembership] = [members copy];
	}
	return [[ODRecord alloc] _initWithRecordType:kODRecordTypeGroups
					  recordName:name
					  attributes:attrs];
}

static ODRecord *
od_lookup_user_by_name(NSString *name, NSString *nodeName)
{
	if (name == nil || name.length == 0) {
		return nil;
	}
	const char *cname = [name UTF8String];
	if (cname == NULL) {
		return nil;
	}
	struct passwd pw;
	struct passwd *result = NULL;
	char buf[4096];
	int rc = getpwnam_r(cname, &pw, buf, sizeof(buf), &result);
	if (rc != 0 || result == NULL) {
		return nil;
	}
	return od_record_from_passwd(result, nodeName);
}

static ODRecord *
od_lookup_user_by_uid(uid_t uid, NSString *nodeName)
{
	struct passwd pw;
	struct passwd *result = NULL;
	char buf[4096];
	int rc = getpwuid_r(uid, &pw, buf, sizeof(buf), &result);
	if (rc != 0 || result == NULL) {
		return nil;
	}
	return od_record_from_passwd(result, nodeName);
}

static ODRecord *
od_lookup_group_by_name(NSString *name, NSString *nodeName)
{
	if (name == nil || name.length == 0) {
		return nil;
	}
	const char *cname = [name UTF8String];
	if (cname == NULL) {
		return nil;
	}
	struct group gr;
	struct group *result = NULL;
	char buf[4096];
	int rc = getgrnam_r(cname, &gr, buf, sizeof(buf), &result);
	if (rc != 0 || result == NULL) {
		return nil;
	}
	return od_record_from_group(result, nodeName);
}

static NSArray *
od_enumerate_all_users(NSString *nodeName)
{
	NSMutableArray *records = [NSMutableArray array];
	pthread_mutex_lock(&g_od_posix_lock);
	setpwent();
	struct passwd *pw = NULL;
	while ((pw = getpwent()) != NULL) {
		ODRecord *rec = od_record_from_passwd(pw, nodeName);
		if (rec != nil) {
			[records addObject:rec];
		}
	}
	endpwent();
	pthread_mutex_unlock(&g_od_posix_lock);
	return records;
}

static NSArray *
od_enumerate_all_groups(NSString *nodeName)
{
	NSMutableArray *records = [NSMutableArray array];
	pthread_mutex_lock(&g_od_posix_lock);
	setgrent();
	struct group *gr = NULL;
	while ((gr = getgrent()) != NULL) {
		ODRecord *rec = od_record_from_group(gr, nodeName);
		if (rec != nil) {
			[records addObject:rec];
		}
	}
	endgrent();
	pthread_mutex_unlock(&g_od_posix_lock);
	return records;
}

// ============================================================================
// ODSession
// ============================================================================

@interface ODSession : NSObject {
@private
	void *_internal;
}
+ (id)defaultSession;
+ (id)sessionWithOptions:(NSDictionary *)inOptions error:(NSError **)outError;
- (id)initWithOptions:(NSDictionary *)inOptions error:(NSError **)outError;
- (NSArray *)nodeNamesAndReturnError:(NSError **)outError;
@end

@implementation ODSession

+ (id)defaultSession
{
	static ODSession *shared = nil;
	static dispatch_once_t onceToken;
	dispatch_once(&onceToken, ^{
	  shared = [[ODSession alloc] initWithOptions:nil error:nil];
	});
	return shared;
}

+ (id)sessionWithOptions:(NSDictionary *)inOptions error:(NSError **)outError
{
	return [[self alloc] initWithOptions:inOptions error:outError];
}

- (id)initWithOptions:(NSDictionary *)inOptions error:(NSError **)outError
{
	(void)inOptions;
	self = [super init];
	if (outError != NULL) {
		*outError = nil;
	}
	return self;
}

- (NSArray *)nodeNamesAndReturnError:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	return @[ @"/Local/Default" ];
}

@end

// ============================================================================
// ODNode
// ============================================================================

@interface ODNode : NSObject {
@private
	void *_internal;
}
+ (id)nodeWithSession:(ODSession *)inSession type:(ODNodeType)inType error:(NSError **)outError;
+ (id)nodeWithSession:(ODSession *)inSession name:(NSString *)inName error:(NSError **)outError;
- (id)initWithSession:(ODSession *)inSession type:(ODNodeType)inType error:(NSError **)outError;
- (id)initWithSession:(ODSession *)inSession name:(NSString *)inName error:(NSError **)outError;
- (NSArray *)subnodeNamesAndReturnError:(NSError **)outError;
- (NSArray *)unreachableSubnodeNamesAndReturnError:(NSError **)outError;
@property (nonatomic, readonly, copy) NSString *nodeName;
- (NSDictionary *)nodeDetailsForKeys:(NSArray *)inKeys error:(NSError **)outError;
- (NSArray *)supportedRecordTypesAndReturnError:(NSError **)outError;
- (NSArray *)supportedAttributesForRecordType:(ODRecordType)inRecordType error:(NSError **)outError;
- (ODRecord *)recordWithRecordType:(ODRecordType)inRecordType
			      name:(NSString *)inRecordName
			attributes:(id)inAttributes
			     error:(NSError **)outError;
@end

@interface ODNode () {
	ODSession *_session;
	NSString *_nodeName;
}
@end

@implementation ODNode

+ (id)nodeWithSession:(ODSession *)inSession type:(ODNodeType)inType error:(NSError **)outError
{
	return [[self alloc] initWithSession:inSession type:inType error:outError];
}

+ (id)nodeWithSession:(ODSession *)inSession name:(NSString *)inName error:(NSError **)outError
{
	return [[self alloc] initWithSession:inSession name:inName error:outError];
}

- (id)initWithSession:(ODSession *)inSession type:(ODNodeType)inType error:(NSError **)outError
{
	NSString *resolvedName = nil;
	switch (inType) {
	case kODNodeTypeLocalNodes:
		resolvedName = @"/Local/Default";
		break;
	case kODNodeTypeAuthentication:
	case kODNodeTypeNetwork:
		resolvedName = @"/Search";
		break;
	case kODNodeTypeContacts:
		resolvedName = @"/Search/Contacts";
		break;
	case kODNodeTypeConfigure:
		resolvedName = @"/Configure";
		break;
	default:
		od_set_error(outError, kODErrorNodeUnknownType, @"Unknown OpenDirectory node type.");
		return nil;
	}
	return [self initWithSession:inSession name:resolvedName error:outError];
}

- (id)initWithSession:(ODSession *)inSession name:(NSString *)inName error:(NSError **)outError
{
	if (inName == nil || inName.length == 0) {
		od_set_error(outError, kODErrorNodeUnknownName, @"Invalid OpenDirectory node name.");
		return nil;
	}
	BOOL supported = [inName isEqualToString:@"/Local/Default"] ||
	    [inName isEqualToString:@"/Local"] || [inName isEqualToString:@"/Search"] ||
	    [inName isEqualToString:@"/Search/Contacts"] ||
	    [inName isEqualToString:@"/Configure"];
	if (!supported) {
		od_set_error(outError, kODErrorNodeUnknownName,
			     [NSString stringWithFormat:@"Unknown node name: %@", inName]);
		return nil;
	}
	self = [super init];
	if (self != nil) {
		_session = inSession ?: [ODSession defaultSession];
		_nodeName = [inName copy];
		if (outError != NULL) {
			*outError = nil;
		}
	}
	return self;
}

- (NSString *)nodeName
{
	return _nodeName;
}

- (NSArray *)subnodeNamesAndReturnError:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	return @[ @"/Local/Default" ];
}

- (NSArray *)unreachableSubnodeNamesAndReturnError:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	return @[];
}

- (NSDictionary *)nodeDetailsForKeys:(NSArray *)inKeys error:(NSError **)outError
{
	(void)inKeys;
	if (outError != NULL) {
		*outError = nil;
	}
	return @{
		kODAttributeTypeMetaNodeLocation : @[ _nodeName ?: @"/Local/Default" ],
	};
}

- (NSArray *)supportedRecordTypesAndReturnError:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	return @[ kODRecordTypeUsers, kODRecordTypeGroups ];
}

- (NSArray *)supportedAttributesForRecordType:(ODRecordType)inRecordType error:(NSError **)outError
{
	if (outError != NULL) {
		*outError = nil;
	}
	if ([inRecordType isEqualToString:kODRecordTypeGroups]) {
		return @[
			kODAttributeTypeRecordName, kODAttributeTypeRecordType,
			kODAttributeTypePrimaryGroupID, kODAttributeTypeGroupMembership,
			kODAttributeTypeMetaNodeLocation
		];
	}
	return @[
		kODAttributeTypeRecordName, kODAttributeTypeRecordType, kODAttributeTypeUserShell,
		kODAttributeTypeNFSHomeDirectory, kODAttributeTypeUniqueID,
		kODAttributeTypePrimaryGroupID, kODAttributeTypeFullName,
		kODAttributeTypeMetaNodeLocation
	];
}

- (ODRecord *)recordWithRecordType:(ODRecordType)inRecordType
			      name:(NSString *)inRecordName
			attributes:(id)inAttributes
			     error:(NSError **)outError
{
	(void)inAttributes;
	if (outError != NULL) {
		*outError = nil;
	}
	if (inRecordType == nil || inRecordName == nil || inRecordName.length == 0) {
		return nil;
	}
	if ([inRecordType isEqualToString:kODRecordTypeUsers]) {
		return od_lookup_user_by_name(inRecordName, _nodeName);
	}
	if ([inRecordType isEqualToString:kODRecordTypeGroups]) {
		return od_lookup_group_by_name(inRecordName, _nodeName);
	}
	return nil;
}

@end

// ============================================================================
// ODQuery
// ============================================================================

@protocol ODQueryDelegate <NSObject>
@required
- (void)query:(id)inQuery foundResults:(NSArray *)inResults error:(NSError *)inError;
@end

@interface ODQuery : NSObject <NSCopying> {
@private
	void *_internal;
}
+ (ODQuery *)queryWithNode:(ODNode *)inNode
	    forRecordTypes:(id)inRecordTypeOrList
		 attribute:(ODAttributeType)inAttribute
		 matchType:(ODMatchType)inMatchType
	       queryValues:(id)inQueryValueOrList
	  returnAttributes:(id)inReturnAttributeOrList
	    maximumResults:(NSInteger)inMaximumResults
		     error:(NSError **)outError;
- (id)initWithNode:(ODNode *)inNode
      forRecordTypes:(id)inRecordTypeOrList
	   attribute:(ODAttributeType)inAttribute
	   matchType:(ODMatchType)inMatchType
	 queryValues:(id)inQueryValueOrList
    returnAttributes:(id)inReturnAttributeOrList
      maximumResults:(NSInteger)inMaximumResults
	       error:(NSError **)outError;
- (NSArray *)resultsAllowingPartial:(BOOL)inAllowPartialResults error:(NSError **)outError;
@property (nonatomic, readwrite, assign) id<ODQueryDelegate> delegate;
- (void)scheduleInRunLoop:(NSRunLoop *)inRunLoop forMode:(NSString *)inMode;
- (void)removeFromRunLoop:(NSRunLoop *)inRunLoop forMode:(NSString *)inMode;
- (void)synchronize;
@property (readwrite, strong) NSOperationQueue *operationQueue;
@end

@interface ODQuery () {
	ODNode *_node;
	NSArray *_recordTypes;
	NSString *_attribute;
	ODMatchType _matchType;
	NSArray *_queryValues;
	id _returnAttributes;
	NSInteger _maximumResults;
	BOOL _completed;
	id<ODQueryDelegate> _delegate;
	NSOperationQueue *_operationQueue;
}
@end

@implementation ODQuery

+ (ODQuery *)queryWithNode:(ODNode *)inNode
	    forRecordTypes:(id)inRecordTypeOrList
		 attribute:(ODAttributeType)inAttribute
		 matchType:(ODMatchType)inMatchType
	       queryValues:(id)inQueryValueOrList
	  returnAttributes:(id)inReturnAttributeOrList
	    maximumResults:(NSInteger)inMaximumResults
		     error:(NSError **)outError
{
	return [[self alloc] initWithNode:inNode
			   forRecordTypes:inRecordTypeOrList
				attribute:inAttribute
				matchType:inMatchType
			      queryValues:inQueryValueOrList
			 returnAttributes:inReturnAttributeOrList
			   maximumResults:inMaximumResults
				    error:outError];
}

- (id)initWithNode:(ODNode *)inNode
      forRecordTypes:(id)inRecordTypeOrList
	   attribute:(ODAttributeType)inAttribute
	   matchType:(ODMatchType)inMatchType
	 queryValues:(id)inQueryValueOrList
    returnAttributes:(id)inReturnAttributeOrList
      maximumResults:(NSInteger)inMaximumResults
	       error:(NSError **)outError
{
	if (inNode == nil) {
		od_set_error(outError, kODErrorRecordParameterError, @"Invalid node reference.");
		return nil;
	}
	self = [super init];
	if (self != nil) {
		_node = inNode;
		_recordTypes = od_normalize_string_list(inRecordTypeOrList);
		_attribute = [inAttribute copy];
		_matchType = inMatchType;
		_queryValues = od_normalize_string_list(inQueryValueOrList);
		_returnAttributes = inReturnAttributeOrList;
		_maximumResults = inMaximumResults;
		_completed = NO;
		if (outError != NULL) {
			*outError = nil;
		}
	}
	return self;
}

- (id)copyWithZone:(NSZone *)zone
{
	return [[ODQuery allocWithZone:zone] initWithNode:_node
					   forRecordTypes:_recordTypes
						attribute:_attribute
						matchType:_matchType
					      queryValues:_queryValues
					 returnAttributes:_returnAttributes
					   maximumResults:_maximumResults
						    error:nil];
}

- (BOOL)_recordMatches:(ODRecord *)record
{
	if (_matchType == kODMatchAny || _attribute == nil || _queryValues.count == 0) {
		return YES;
	}
	NSArray *vals = [record valuesForAttribute:_attribute error:nil];
	if (vals == nil || vals.count == 0) {
		return NO;
	}
	for (id v in vals) {
		if (![v isKindOfClass:[NSString class]]) {
			continue;
		}
		for (NSString *pattern in _queryValues) {
			if (od_value_matches((NSString *)v, pattern, _matchType)) {
				return YES;
			}
		}
	}
	return NO;
}

- (NSArray *)_executeQuery
{
	NSMutableArray *results = [NSMutableArray array];
	NSString *nodeName = _node.nodeName ?: @"/Local/Default";
	NSInteger limit = _maximumResults;

	NSArray *types = _recordTypes.count > 0 ? _recordTypes : @[ kODRecordTypeUsers ];

	for (NSString *recType in types) {
		BOOL isUsers = [recType isEqualToString:kODRecordTypeUsers];
		BOOL isGroups = [recType isEqualToString:kODRecordTypeGroups];
		if (!isUsers && !isGroups) {
			continue;
		}

		// Fast direct lookup for exact RecordName or UniqueID queries.
		if (isUsers && _matchType == kODMatchEqualTo && _queryValues.count > 0 &&
		    [_attribute isEqualToString:kODAttributeTypeRecordName]) {
			for (NSString *qval in _queryValues) {
				ODRecord *rec = od_lookup_user_by_name(qval, nodeName);
				if (rec != nil) {
					[results addObject:rec];
					if (limit > 0 && (NSInteger)results.count >= limit) {
						return results;
					}
				}
			}
			continue;
		}
		if (isUsers && _matchType == kODMatchEqualTo && _queryValues.count > 0 &&
		    [_attribute isEqualToString:kODAttributeTypeUniqueID]) {
			for (NSString *qval in _queryValues) {
				char *endp = NULL;
				unsigned long uidVal = strtoul([qval UTF8String], &endp, 10);
				if (endp != NULL && *endp == '\0') {
					ODRecord *rec =
					    od_lookup_user_by_uid((uid_t)uidVal, nodeName);
					if (rec != nil) {
						[results addObject:rec];
						if (limit > 0 &&
						    (NSInteger)results.count >= limit) {
							return results;
						}
					}
				}
			}
			continue;
		}
		if (isGroups && _matchType == kODMatchEqualTo && _queryValues.count > 0 &&
		    [_attribute isEqualToString:kODAttributeTypeRecordName]) {
			for (NSString *qval in _queryValues) {
				ODRecord *rec = od_lookup_group_by_name(qval, nodeName);
				if (rec != nil) {
					[results addObject:rec];
					if (limit > 0 && (NSInteger)results.count >= limit) {
						return results;
					}
				}
			}
			continue;
		}

		NSArray *allRecords = isUsers ? od_enumerate_all_users(nodeName)
					      : od_enumerate_all_groups(nodeName);
		for (ODRecord *rec in allRecords) {
			if ([self _recordMatches:rec]) {
				[results addObject:rec];
				if (limit > 0 && (NSInteger)results.count >= limit) {
					return results;
				}
			}
		}
	}
	return results;
}

- (NSArray *)resultsAllowingPartial:(BOOL)inAllowPartialResults error:(NSError **)outError
{
	(void)inAllowPartialResults;
	if (outError != NULL) {
		*outError = nil;
	}
	if (_completed) {
		return nil;
	}
	_completed = YES;
	return [self _executeQuery];
}

- (void)synchronize
{
	_completed = NO;
}

- (id<ODQueryDelegate>)delegate
{
	return _delegate;
}

- (void)setDelegate:(id<ODQueryDelegate>)delegate
{
	_delegate = delegate;
}

- (NSOperationQueue *)operationQueue
{
	return _operationQueue;
}

- (void)setOperationQueue:(NSOperationQueue *)operationQueue
{
	_operationQueue = operationQueue;
}

- (void)_deliverAsyncResults:(NSArray *)results
{
	id<ODQueryDelegate> del = _delegate;
	if (del == nil) {
		return;
	}
	if (results.count > 0) {
		[del query:self foundResults:results error:nil];
	}
	[del query:self foundResults:nil error:nil];
}

- (void)scheduleInRunLoop:(NSRunLoop *)inRunLoop forMode:(NSString *)inMode
{
	if (_delegate == nil) {
		return;
	}
	NSArray *results = [self resultsAllowingPartial:NO error:nil] ?: @[];
	if (_operationQueue != nil) {
		[_operationQueue addOperationWithBlock:^{
		  [self _deliverAsyncResults:results];
		}];
		return;
	}
	NSRunLoop *rl = inRunLoop ?: [NSRunLoop currentRunLoop];
	NSString *mode = inMode ?: NSDefaultRunLoopMode;
	[rl performSelector:@selector(_deliverAsyncResults:)
		     target:self
		   argument:results
		      order:0
		      modes:@[ mode ]];
}

- (void)removeFromRunLoop:(NSRunLoop *)inRunLoop forMode:(NSString *)inMode
{
	(void)inRunLoop;
	(void)inMode;
}

@end


// ============================================================================
// CFOpenDirectory C API (backed by the POSIX implementation above)
// ============================================================================

static void
od_set_cf_error(CFErrorRef *outError, NSInteger code, NSString *reason)
{
	if (outError == NULL) {
		return;
	}
	NSDictionary *info = @{
		NSLocalizedDescriptionKey : reason ?: @"OpenDirectory error",
		NSLocalizedFailureReasonErrorKey : reason ?: @"OpenDirectory error",
	};
	NSError *err = [NSError errorWithDomain:ODFrameworkErrorDomain code:code userInfo:info];
	*outError = (CFErrorRef)CFBridgingRetain(err);
}

static BOOL
od_verify_local_password(NSString *user, NSString *password)
{
	if (user == nil || password == nil) {
		return NO;
	}
	const char *user_c = [user UTF8String];
	const char *pass_c = [password UTF8String];
	if (user_c == NULL || pass_c == NULL || user_c[0] == '\0') {
		return NO;
	}
	if (access("/usr/libexec/eden-auth", X_OK) == 0) {
		int pfd[2] = { -1, -1 };
		if (pipe(pfd) != 0) {
			return NO;
		}
		posix_spawn_file_actions_t fa;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO);
		posix_spawn_file_actions_addclose(&fa, pfd[0]);
		posix_spawn_file_actions_addclose(&fa, pfd[1]);
		posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
		char *argv[] = { (char *)"/usr/libexec/eden-auth", (char *)user_c, NULL };
		char *envp[] = { "PATH=/usr/sbin:/sbin:/usr/bin:/bin", NULL };
		pid_t pid = -1;
		int rc = posix_spawn(&pid, "/usr/libexec/eden-auth", &fa, NULL, argv, envp);
		posix_spawn_file_actions_destroy(&fa);
		close(pfd[0]);
		if (rc != 0 || pid <= 0) {
			close(pfd[1]);
			return NO;
		}
		size_t plen = strlen(pass_c);
		if (plen > 0) {
			(void)write(pfd[1], pass_c, plen);
		}
		(void)write(pfd[1], "\n", 1);
		close(pfd[1]);
		int status = 0;
		while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
		}
		return WIFEXITED(status) && WEXITSTATUS(status) == 0;
	}

	const char *db_paths[2] = { "/etc/master.passwd", "/etc/eden-passwd" };
	BOOL matched = NO;
	for (int d = 0; d < 2 && !matched; d++) {
		FILE *f = fopen(db_paths[d], "r");
		if (f == NULL) {
			continue;
		}
		char line[512];
		size_t ulen = strlen(user_c);
		while (fgets(line, sizeof(line), f) != NULL) {
			if (line[0] == '#' || line[0] == '\n') {
				continue;
			}
			if (strncmp(line, user_c, ulen) != 0 || line[ulen] != ':') {
				continue;
			}
			char *p1 = line + ulen + 1;
			char *p2 = strpbrk(p1, ":\r\n");
			if (p2 != NULL) {
				*p2 = '\0';
			}
			if (p1[0] == '\0') {
				matched = (pass_c[0] == '\0') ? YES : NO;
				break;
			}
			if (strcmp(p1, "*") == 0 || strcmp(p1, "!") == 0) {
				matched = NO;
				break;
			}
			char *c = crypt(pass_c, p1);
			matched = (c != NULL && strcmp(c, p1) == 0) ? YES : NO;
			break;
		}
		fclose(f);
	}
	if (matched) {
		return YES;
	}
	struct passwd *pw = getpwnam(user_c);
	if (pw == NULL || pw->pw_passwd == NULL) {
		return NO;
	}
	if (pw->pw_passwd[0] == '\0') {
		return (pass_c[0] == '\0') ? YES : NO;
	}
	if (strcmp(pw->pw_passwd, "*") == 0 || strcmp(pw->pw_passwd, "!") == 0) {
		return NO;
	}
	char *c = crypt(pass_c, pw->pw_passwd);
	return (c != NULL && strcmp(c, pw->pw_passwd) == 0) ? YES : NO;
}

ODNodeRef
ODNodeCreateWithName(CFAllocatorRef allocator, ODSessionRef session, CFStringRef nodeName,
		     CFErrorRef *error)
{
	(void)allocator;
	if (error != NULL) {
		*error = NULL;
	}
	if (nodeName == NULL) {
		od_set_cf_error(error, kODErrorNodeUnknownName, @"Invalid OpenDirectory node name.");
		return NULL;
	}
	ODSession *s = session != NULL ? (__bridge ODSession *)(void *)session : [ODSession defaultSession];
	NSError *nerr = nil;
	ODNode *node = [ODNode nodeWithSession:s
					   name:(__bridge NSString *)(void *)nodeName
					  error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (node == nil) {
		return NULL;
	}
	return (ODNodeRef)(void *)CFBridgingRetain(node);
}

ODNodeRef
ODNodeCreateWithNodeType(CFAllocatorRef allocator, ODSessionRef session, ODNodeType nodeType,
			 CFErrorRef *error)
{
	(void)allocator;
	if (error != NULL) {
		*error = NULL;
	}
	ODSession *s = session != NULL ? (__bridge ODSession *)(void *)session : [ODSession defaultSession];
	NSError *nerr = nil;
	ODNode *node = [ODNode nodeWithSession:s type:nodeType error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (node == nil) {
		return NULL;
	}
	return (ODNodeRef)(void *)CFBridgingRetain(node);
}

ODRecordRef
ODNodeCopyRecord(ODNodeRef node, ODRecordType recordType, CFStringRef recordName,
		 CFTypeRef attributes, CFErrorRef *error)
{
	if (error != NULL) {
		*error = NULL;
	}
	if (node == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid node reference.");
		return NULL;
	}
	if (recordType == NULL || recordName == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid record parameters.");
		return NULL;
	}
	NSError *nerr = nil;
	ODNode *n = (__bridge ODNode *)(void *)node;
	ODRecord *rec = [n recordWithRecordType:recordType
					   name:(__bridge NSString *)(void *)recordName
				     attributes:(__bridge id)attributes
					  error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (rec == nil) {
		return NULL;
	}
	return (ODRecordRef)(void *)CFBridgingRetain(rec);
}

ODQueryRef
ODQueryCreateWithNode(CFAllocatorRef allocator, ODNodeRef node, CFTypeRef recordTypeOrList,
		      ODAttributeType attribute, ODMatchType matchType, CFTypeRef queryValueOrList,
		      CFTypeRef returnAttributeOrList, CFIndex maxResults, CFErrorRef *error)
{
	(void)allocator;
	if (error != NULL) {
		*error = NULL;
	}
	if (node == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid node reference.");
		return NULL;
	}
	NSError *nerr = nil;
	ODNode *n = (__bridge ODNode *)(void *)node;
	ODQuery *q = [ODQuery queryWithNode:n
			   forRecordTypes:(__bridge id)recordTypeOrList
				attribute:attribute
				matchType:matchType
			      queryValues:(__bridge id)queryValueOrList
			 returnAttributes:(__bridge id)returnAttributeOrList
			   maximumResults:maxResults
				    error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (q == nil) {
		return NULL;
	}
	return (ODQueryRef)(void *)CFBridgingRetain(q);
}

CFArrayRef
ODQueryCopyResults(ODQueryRef query, bool allowPartialResults, CFErrorRef *error)
{
	if (error != NULL) {
		*error = NULL;
	}
	if (query == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid query reference.");
		return NULL;
	}
	NSError *nerr = nil;
	ODQuery *q = (__bridge ODQuery *)(void *)query;
	NSArray *results = [q resultsAllowingPartial:allowPartialResults ? YES : NO error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (results == nil) {
		return NULL;
	}
	return (CFArrayRef)CFBridgingRetain(results);
}

CFStringRef
ODRecordGetRecordType(ODRecordRef record)
{
	if (record == NULL) {
		return NULL;
	}
	ODRecord *rec = (__bridge ODRecord *)(void *)record;
	NSString *type = [rec recordType];
	return type != nil ? (__bridge CFStringRef)type : NULL;
}

CFStringRef
ODRecordGetRecordName(ODRecordRef record)
{
	if (record == NULL) {
		return NULL;
	}
	ODRecord *rec = (__bridge ODRecord *)(void *)record;
	NSString *name = [rec recordName];
	return name != nil ? (__bridge CFStringRef)name : NULL;
}

CFArrayRef
ODRecordCopyValues(ODRecordRef record, ODAttributeType attribute, CFErrorRef *error)
{
	if (error != NULL) {
		*error = NULL;
	}
	if (record == NULL || attribute == NULL) {
		return NULL;
	}
	NSError *nerr = nil;
	ODRecord *rec = (__bridge ODRecord *)(void *)record;
	NSArray *vals = [rec valuesForAttribute:attribute error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (vals == nil) {
		return NULL;
	}
	return (CFArrayRef)CFBridgingRetain(vals);
}

CFDictionaryRef
ODRecordCopyDetails(ODRecordRef record, CFArrayRef attributes, CFErrorRef *error)
{
	if (error != NULL) {
		*error = NULL;
	}
	if (record == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid record reference.");
		return NULL;
	}
	NSError *nerr = nil;
	ODRecord *rec = (__bridge ODRecord *)(void *)record;
	NSDictionary *details = [rec recordDetailsForAttributes:(__bridge NSArray *)attributes
							   error:&nerr];
	if (nerr != nil) {
		od_set_cf_error(error, [nerr code], [nerr localizedDescription]);
	}
	if (details == nil) {
		return NULL;
	}
	return (CFDictionaryRef)CFBridgingRetain(details);
}

bool
ODRecordVerifyPassword(ODRecordRef record, CFStringRef password, CFErrorRef *error)
{
	if (error != NULL) {
		*error = NULL;
	}
	if (record == NULL || password == NULL) {
		od_set_cf_error(error, kODErrorRecordParameterError, @"Invalid password verification parameters.");
		return false;
	}
	ODRecord *rec = (__bridge ODRecord *)(void *)record;
	NSString *user = [rec recordName];
	BOOL ok = od_verify_local_password(user, (__bridge NSString *)(void *)password);
	if (!ok) {
		od_set_cf_error(error, kODErrorCredentialsInvalid, @"Authentication failed.");
	}
	return ok ? true : false;
}
