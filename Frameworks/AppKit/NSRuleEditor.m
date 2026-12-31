#import <AppKit/NSRuleEditor.h>

@implementation NSRuleEditor

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];
   
   return self;
}

-(void)encodeWithCoder:(NSCoder*)coder {
   // Fixed encodeWithCoder: to call super because inherited NSControl state otherwise is not archived.
   [super encodeWithCoder:coder];
}
@end
