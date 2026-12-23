/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@interface NSIBUserDefinedRuntimeAttributesConnector : NSObject <NSCoding> {
    id _object;
    NSArray *_keyPaths;
    NSArray *_values;
}

- (id)object;
- (void)setObject:(id)object;

- (NSArray *)keyPaths;
- (void)setKeyPaths:(NSArray *)keyPaths;

- (NSArray *)values;
- (void)setValues:(NSArray *)values;

- (void)replaceObject:(id)oldObject withObject:(id)newObject;
- (void)establishConnection;

@end
