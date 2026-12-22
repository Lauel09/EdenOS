// SPDX-License-Identifier: MPL-2.0
//
// EdenOpenDirectory.m -- POSIX-backed OpenDirectory.framework for EdenOS.
// Implements ODSession, ODNode, ODQuery, ODRecord, and standard OD constants
// backed by POSIX passwd/group databases for /Local/Default queries.

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>

#include <grp.h>
#include <pthread.h>
#include <pwd.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef uint32_t ODNodeType;
typedef uint32_t ODMatchType;
typedef NSString *ODRecordType;
typedef NSString *ODAttributeType;
typedef NSString *ODAuthenticationType;

enum {
	kODNodeTypeLocalNodes = 0x2200,
	kODNodeTypeAuthentication = 0x2201,
	kODNodeTypeConfigure = 0x2202,
	kODNodeTypeContacts = 0x2204,
	kODNodeTypeNetwork = 0x2205,
};

enum {
	kODMatchAny = 0x0001,
	kODMatchEqualTo = 0x2001,
	kODMatchBeginsWith = 0x2002,
	kODMatchEndsWith = 0x2003,
	kODMatchContains = 0x2004,
	kODMatchInsensitiveEqualTo = 0x2101,
	kODMatchInsensitiveBeginsWith = 0x2102,
	kODMatchInsensitiveEndsWith = 0x2103,
	kODMatchInsensitiveContains = 0x2104,
};

enum {
	kODErrorSuccess = 0,
	kODErrorNodeUnknownName = 2000,
	kODErrorNodeUnknownType = 2001,
	kODErrorQueryInvalidMatchType = 3000,
	kODErrorRecordParameterError = 4100,
	kODErrorRecordReadOnlyNode = 4103,
};

// Exported constants matching Apple MacOSX.sdk ABI and exact string values.
FOUNDATION_EXPORT NSString *const ODFrameworkErrorDomain;
CF_EXPORT const CFStringRef kODErrorDomainFramework;
FOUNDATION_EXPORT NSString *const ODSessionProxyAddress;
FOUNDATION_EXPORT NSString *const ODSessionProxyPort;
FOUNDATION_EXPORT NSString *const ODSessionProxyUsername;
FOUNDATION_EXPORT NSString *const ODSessionProxyPassword;
FOUNDATION_EXPORT NSString *const kODRecordTypeUsers;
FOUNDATION_EXPORT NSString *const kODRecordTypeGroups;
FOUNDATION_EXPORT NSString *const kODAttributeTypeRecordName;
FOUNDATION_EXPORT NSString *const kODAttributeTypeUserShell;
FOUNDATION_EXPORT NSString *const kODAttributeTypeNFSHomeDirectory;
FOUNDATION_EXPORT NSString *const kODAttributeTypeUniqueID;
FOUNDATION_EXPORT NSString *const kODAttributeTypePrimaryGroupID;
FOUNDATION_EXPORT NSString *const kODAttributeTypeFullName;
FOUNDATION_EXPORT NSString *const kODAttributeTypeStandardOnly;
FOUNDATION_EXPORT NSString *const kODAttributeTypeAllAttributes;
FOUNDATION_EXPORT NSString *const kODAttributeTypeAllTypes;
FOUNDATION_EXPORT NSString *const kODAttributeTypeGroupMembership;
FOUNDATION_EXPORT NSString *const kODAttributeTypeRecordType;
FOUNDATION_EXPORT NSString *const kODAttributeTypeMetaNodeLocation;
FOUNDATION_EXPORT NSString *const kODAttributeTypeGUID;

NSString *const ODFrameworkErrorDomain = @"com.apple.OpenDirectory";
const CFStringRef kODErrorDomainFramework = CFSTR("com.apple.OpenDirectory");

NSString *const ODSessionProxyAddress = @"ProxyAddress";
NSString *const ODSessionProxyPort = @"ProxyPort";
NSString *const ODSessionProxyUsername = @"ProxyUsername";
NSString *const ODSessionProxyPassword = @"ProxyPassword";

NSString *const kODRecordTypeUsers = @"dsRecTypeStandard:Users";
NSString *const kODRecordTypeGroups = @"dsRecTypeStandard:Groups";

NSString *const kODAttributeTypeRecordName = @"dsAttrTypeStandard:RecordName";
NSString *const kODAttributeTypeUserShell = @"dsAttrTypeStandard:UserShell";
NSString *const kODAttributeTypeNFSHomeDirectory = @"dsAttrTypeStandard:NFSHomeDirectory";
NSString *const kODAttributeTypeUniqueID = @"dsAttrTypeStandard:UniqueID";
NSString *const kODAttributeTypePrimaryGroupID = @"dsAttrTypeStandard:PrimaryGroupID";
NSString *const kODAttributeTypeFullName = @"dsAttrTypeStandard:RealName";
NSString *const kODAttributeTypeStandardOnly = @"dsAttributesStandardAll";
NSString *const kODAttributeTypeAllAttributes = @"dsAttributesAll";
NSString *const kODAttributeTypeAllTypes = @"dsAttrTypeStandard:AttributeTypes";
NSString *const kODAttributeTypeGroupMembership = @"dsAttrTypeStandard:GroupMembership";
NSString *const kODAttributeTypeRecordType = @"dsAttrTypeStandard:RecordType";
NSString *const kODAttributeTypeMetaNodeLocation = @"dsAttrTypeStandard:AppleMetaNodeLocation";
NSString *const kODAttributeTypeGUID = @"dsAttrTypeStandard:GeneratedUID";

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
