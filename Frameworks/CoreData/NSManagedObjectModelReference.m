// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSManagedObjectModelReference.h>
#import <CoreData/NSManagedObjectModel.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSURL.h>

@implementation NSManagedObjectModelReference

- initWithModel:(NSManagedObjectModel *)model versionChecksum:(NSString *)versionChecksum {
    self=[super init];
    if(self){
        _model=[model retain];
        _versionChecksum=[versionChecksum copy];
    }
    return self;
}

- initWithFileURL:(NSURL *)fileURL versionChecksum:(NSString *)versionChecksum {
    self=[super init];
    if(self){
        _fileURL=[fileURL copy];
        _versionChecksum=[versionChecksum copy];
    }
    return self;
}

- initWithEntityVersionHashes:(NSDictionary *)versionHash inBundle:(NSBundle *)bundle versionChecksum:(NSString *)versionChecksum {
    self=[super init];
    if(self){
        _versionHash=[versionHash copy];
        _bundle=[bundle retain];
        _versionChecksum=[versionChecksum copy];
    }
    return self;
}

- initWithName:(NSString *)modelName inBundle:(NSBundle *)bundle versionChecksum:(NSString *)versionChecksum {
    self=[super init];
    if(self){
        _modelName=[modelName copy];
        _bundle=[bundle retain];
        _versionChecksum=[versionChecksum copy];
    }
    return self;
}

- (void)dealloc {
    [_resolvedModel release];
    [_versionChecksum release];
    [_model release];
    [_fileURL release];
    [_versionHash release];
    [_bundle release];
    [_modelName release];
    [super dealloc];
}

- (NSManagedObjectModel *)resolvedModel {
    return _resolvedModel;
}

- (NSString *)versionChecksum {
    return _versionChecksum;
}

@end
