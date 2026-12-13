/* ravynOS NSURLComponents/NSURLQueryItem: API per macOS SDK Foundation/NSURL.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

@class NSURL, NSArray, NSNumber;

@interface NSURLQueryItem : NSObject <NSSecureCoding, NSCopying> {
    NSString *_name;
    NSString *_value;
}

+ (instancetype)queryItemWithName:(NSString *)name value:(NSString *)value;
- (instancetype)initWithName:(NSString *)name value:(NSString *)value;

@property (readonly) NSString *name;
@property (readonly) NSString *value;

@end

@interface NSURLComponents : NSObject <NSCopying> {
    NSString *_scheme;
    NSString *_user;
    NSString *_password;
    NSString *_host;
    NSNumber *_port;
    NSString *_path;
    NSString *_query;
    NSString *_fragment;
}

- (instancetype)init;
- (instancetype)initWithURL:(NSURL *)url resolvingAgainstBaseURL:(BOOL)resolve;
+ (instancetype)componentsWithURL:(NSURL *)url resolvingAgainstBaseURL:(BOOL)resolve;
- (instancetype)initWithString:(NSString *)URLString;
+ (instancetype)componentsWithString:(NSString *)URLString;

@property (readonly, copy) NSURL *URL;
- (NSURL *)URLRelativeToURL:(NSURL *)baseURL;
@property (readonly, copy) NSString *string;

@property (copy) NSString *scheme;
@property (copy) NSString *user;
@property (copy) NSString *password;
@property (copy) NSString *host;
@property (copy) NSNumber *port;
@property (copy) NSString *path;
@property (copy) NSString *query;
@property (copy) NSString *fragment;
@property (copy) NSString *percentEncodedPath;
@property (copy) NSString *percentEncodedQuery;
@property (copy) NSString *percentEncodedFragment;
@property (copy) NSString *percentEncodedUser;
@property (copy) NSString *percentEncodedPassword;
@property (copy) NSString *percentEncodedHost;
@property (copy) NSArray *queryItems;

@end
