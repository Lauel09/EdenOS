/* ravynOS NSPersonNameComponents: API per macOS SDK
   Foundation/NSPersonNameComponents.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

@interface NSPersonNameComponents : NSObject <NSCopying, NSSecureCoding> {
    NSString *_namePrefix;
    NSString *_givenName;
    NSString *_middleName;
    NSString *_familyName;
    NSString *_nameSuffix;
    NSString *_nickname;
    NSPersonNameComponents *_phoneticRepresentation;
}

@property (copy) NSString *namePrefix;
@property (copy) NSString *givenName;
@property (copy) NSString *middleName;
@property (copy) NSString *familyName;
@property (copy) NSString *nameSuffix;
@property (copy) NSString *nickname;
@property (copy) NSPersonNameComponents *phoneticRepresentation;

@end
