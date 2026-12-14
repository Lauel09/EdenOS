/* ravynOS NSFileWrapper: API per macOS SDK Foundation/NSFileWrapper.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSURL.h>

@class NSError;

typedef NSUInteger NSFileWrapperReadingOptions;
enum {
    NSFileWrapperReadingImmediate = (1UL << 0),
    NSFileWrapperReadingWithoutMapping = (1UL << 1)
};

typedef NSUInteger NSFileWrapperWritingOptions;
enum {
    NSFileWrapperWritingAtomic = (1UL << 0),
    NSFileWrapperWritingWithNameUpdating = (1UL << 1)
};

@interface NSFileWrapper : NSObject <NSSecureCoding> {
    NSInteger _type;
    NSData *_contents;
    NSURL *_linkDestination;
    NSMutableDictionary *_children;
    NSString *_preferredFilename;
    NSString *_filename;
    NSMutableDictionary *_fileAttributes;
    BOOL _childrenLoaded;
    NSFileWrapper *_parent;
}

- (instancetype)initWithURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError;
- (instancetype)initDirectoryWithFileWrappers:(NSDictionary *)childrenByPreferredName;
- (instancetype)initRegularFileWithContents:(NSData *)contents;
- (instancetype)initSymbolicLinkWithDestinationURL:(NSURL *)url;
- (instancetype)initWithSerializedRepresentation:(NSData *)serialization;

@property (readonly, getter=isDirectory) BOOL directory;
@property (readonly, getter=isRegularFile) BOOL regularFile;
@property (readonly, getter=isSymbolicLink) BOOL symbolicLink;
@property (copy) NSString *preferredFilename;
@property (copy) NSString *filename;
@property (copy) NSDictionary *fileAttributes;
- (BOOL)matchesContentsOfURL:(NSURL *)url;
- (BOOL)readFromURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError;
- (BOOL)writeToURL:(NSURL *)url options:(NSFileWrapperWritingOptions)options originalContentsURL:(NSURL *)originalContentsURL error:(NSError **)outError;
@property (readonly, copy) NSData *serializedRepresentation;
- (NSString *)addFileWrapper:(NSFileWrapper *)child;
- (NSString *)addRegularFileWithContents:(NSData *)data preferredFilename:(NSString *)fileName;
- (NSString *)addSymbolicLinkWithDestination:(NSString *)path preferredFilename:(NSString *)fileName;
- (void)removeFileWrapper:(NSFileWrapper *)child;
@property (readonly, copy) NSDictionary *fileWrappers;
- (NSString *)keyForFileWrapper:(NSFileWrapper *)child;
@property (readonly, copy) NSData *regularFileContents;
@property (readonly, copy) NSURL *symbolicLinkDestinationURL;
@property (readonly, copy) NSString *symbolicLinkDestination;

@end
