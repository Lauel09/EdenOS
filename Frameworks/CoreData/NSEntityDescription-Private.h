#import <CoreData/NSEntityDescription.h>

@interface NSEntityDescription (private)
- (BOOL)_isKindOfEntity:(NSEntityDescription *)other;
- (NSPropertyDescription *)_propertyForSelector:(SEL)selector;
- (void)_setModel:(NSManagedObjectModel *)model;
@end
