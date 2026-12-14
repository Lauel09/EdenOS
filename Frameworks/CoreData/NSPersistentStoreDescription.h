/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@interface NSPersistentStoreDescription : NSObject {
    NSString *_type;
    NSString *_configuration;
    NSURL *_URL;
    NSMutableDictionary *_options;
    BOOL _readOnly;
    NSTimeInterval _timeout;
    NSMutableDictionary *_sqlitePragmas;
    BOOL _shouldAddStoreAsynchronously;
    BOOL _shouldMigrateStoreAutomatically;
    BOOL _shouldInferMappingModelAutomatically;
}

+ (instancetype)persistentStoreDescriptionWithURL:(NSURL *)URL;

- (instancetype)initWithURL:(NSURL *)url;

- (NSString *)type;
- (NSString *)configuration;
- (NSURL *)URL;
- (NSDictionary *)options;
- (BOOL)isReadOnly;
- (NSTimeInterval)timeout;
- (NSDictionary *)sqlitePragmas;
- (BOOL)shouldAddStoreAsynchronously;
- (BOOL)shouldMigrateStoreAutomatically;
- (BOOL)shouldInferMappingModelAutomatically;

- (void)setType:(NSString *)value;
- (void)setConfiguration:(NSString *)value;
- (void)setURL:(NSURL *)value;
- (void)setReadOnly:(BOOL)value;
- (void)setTimeout:(NSTimeInterval)value;
- (void)setShouldAddStoreAsynchronously:(BOOL)value;
- (void)setShouldMigrateStoreAutomatically:(BOOL)value;
- (void)setShouldInferMappingModelAutomatically:(BOOL)value;

- (void)setOption:(id)option forKey:(NSString *)key;
- (void)setValue:(id)value forPragmaNamed:(NSString *)name;

@end
