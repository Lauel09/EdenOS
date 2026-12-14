#import <QuartzCore/CAValueFunction.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>

NSString * const kCAValueFunctionTranslate=@"translate";
NSString * const kCAValueFunctionTranslateX=@"translateX";
NSString * const kCAValueFunctionTranslateY=@"translateY";
NSString * const kCAValueFunctionTranslateZ=@"translateZ";

NSString * const kCAValueFunctionScale=@"scale";
NSString * const kCAValueFunctionScaleX=@"scaleX";
NSString * const kCAValueFunctionScaleY=@"scaleY";
NSString * const kCAValueFunctionScaleZ=@"scaleZ";

NSString * const kCAValueFunctionRotateX=@"rotateX";
NSString * const kCAValueFunctionRotateY=@"rotateY";
NSString * const kCAValueFunctionRotateZ=@"rotateZ";

@implementation CAValueFunction

-initWithName:(NSString *)name {
   _name=[name copy];
   return self;
}

-(void)dealloc {
   [_name release];
   [super dealloc];
}

+functionWithName:(NSString *)name {
   static NSArray *known=nil;

   if(known==nil)
    known=[[NSArray alloc] initWithObjects:
       kCAValueFunctionTranslate,kCAValueFunctionTranslateX,
       kCAValueFunctionTranslateY,kCAValueFunctionTranslateZ,
       kCAValueFunctionScale,kCAValueFunctionScaleX,
       kCAValueFunctionScaleY,kCAValueFunctionScaleZ,
       kCAValueFunctionRotateX,kCAValueFunctionRotateY,
       kCAValueFunctionRotateZ,nil];
   BOOL found=NO;
   NSUInteger i,count=[known count];
   for(i=0;i<count;i++)
    if([name isEqualToString:[known objectAtIndex:i]]){
     found=YES;
     break;
    }
   if(!found)
    return nil;
   return [[[self alloc] initWithName:name] autorelease];
}

@end
