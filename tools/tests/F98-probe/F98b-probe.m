// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <stdio.h>
static NSString *norm(NSString *s){
  if(!s) return @"(nil)";
  NSMutableString *m=[NSMutableString stringWithString:s];
  NSRegularExpression *re=[NSRegularExpression regularExpressionWithPattern:@"0x[0-9a-fA-F]+" options:0 error:nil];
  [re replaceMatchesInString:m options:0 range:NSMakeRange(0,[m length]) withTemplate:@"0xPTR"];
  return m;
}
static void pp(const char *label, NSString *s){ printf("%s=[%s]\n", label, [norm(s) UTF8String]); fflush(stdout); }
int main(void){
 @autoreleasepool{
  {
    NSValueTransformer *t=[[NSValueTransformer alloc] init];
    pp("vt.init.desc", [t description]);
    printf("vt.init.class=%s reverse=%d\n", [[[t class] description] UTF8String], [NSValueTransformer allowsReverseTransformation]);
    pp("vt.fwd", [t transformedValue:@"x"]);
    pp("vt.rev", [t reverseTransformedValue:@"x"]);
    pp("vt.fwdNil", [t transformedValue:nil]);
    [t release];
  }
  {
    NSInvocationOperation *op=[[NSInvocationOperation alloc] init];
    printf("inv.init nonnil=%d\n", op!=nil);
    [op release];
    NSInvocation *inv=[NSInvocation invocationWithMethodSignature:[NSObject methodSignatureForSelector:@selector(description)]];
    NSInvocationOperation *op2=[[NSInvocationOperation alloc] initWithInvocation:inv];
    printf("inv.withInv nonnil=%d invSet=%d\n", op2!=nil, [op2 invocation]==inv);
    [op2 release];
  }
  {
    NSLock *l=[NSLock new];
    pp("lock.desc0", [l description]);
    [l setName:@"L1"];
    pp("lock.desc1", [l description]);
    [l release];
  }
  {
    NSRecursiveLock *rl=[NSRecursiveLock new];
    [rl setName:@"R1"];
    pp("rlock.desc0", [rl description]);
    printf("rlock.isLocking0=%d\n", (int)[rl isLocking]);
    [rl lock];
    pp("rlock.desc1", [rl description]);
    printf("rlock.isLocking1=%d\n", (int)[rl isLocking]);
    [rl lock];
    pp("rlock.desc2", [rl description]);
    printf("rlock.isLocking2=%d\n", (int)[rl isLocking]);
    [rl unlock];
    printf("rlock.isLocking3=%d\n", (int)[rl isLocking]);
    [rl unlock];
    printf("rlock.isLocking4=%d\n", (int)[rl isLocking]);
    [rl release];
  }
  {
    NSCondition *c=[[NSCondition alloc] init];
    pp("cond.init.desc", [c description]);
    [c setName:@"C1"];
    pp("cond.desc1", [c description]);
    [c lock];
    [c unlock];
    printf("cond.lockcycle ok\n");
    [c release];
  }
  {
    NSConditionLock *cl=[[NSConditionLock alloc] init];
    printf("condlock.init cond=%ld\n", (long)[cl condition]);
    pp("condlock.init.desc", [cl description]);
    [cl release];
    NSConditionLock *cl2=[[NSConditionLock alloc] initWithCondition:5];
    printf("condlock.init5 cond=%ld\n", (long)[cl2 condition]);
    pp("condlock.desc5", [cl2 description]);
    [cl2 release];
  }
 }
 return 0;
}
