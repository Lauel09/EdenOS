/* Z3-http.m -- HTTP GET over loopback parity gate.  Host = Apple Foundation. */
#ifdef Z3_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSURLResponse.h>
#import <Foundation/NSHTTPURLResponse.h>
#import <Foundation/NSURLConnection.h>
#import <Foundation/NSError.h>
#endif
#include <stdio.h>
static void outc(const char *k,const char *v){ printf("Z3H_%s %s\n",k,v?v:"(nil)"); fflush(stdout); }
int main(void){
  NSAutoreleasePool *pool=[NSAutoreleasePool new];
  NSURL *u=[NSURL URLWithString:@"http://127.0.0.1:18080/"];
  NSURLRequest *r=[NSURLRequest requestWithURL:u];
  NSURLResponse *resp=nil; NSError *err=nil;
  NSData *body=[NSURLConnection sendSynchronousRequest:r returningResponse:&resp error:&err];
  if([resp isKindOfClass:[NSHTTPURLResponse class]]){
    outc("status", [[NSString stringWithFormat:@"%ld",(long)[(NSHTTPURLResponse *)resp statusCode]] UTF8String]);
    NSArray *keys=[[(NSHTTPURLResponse *)resp allHeaderFields] allKeys];
    NSArray *sorted=[keys sortedArrayUsingSelector:@selector(compare:)];
    NSMutableString *hk=[NSMutableString string];
    NSUInteger i;
    for(i=0;i<[sorted count];i++){
        if([hk length]) [hk appendString:@","];
        [hk appendString:[sorted objectAtIndex:i]];
    }
    outc("headers", [hk UTF8String]);
  } else outc("status", "NO_RESPONSE");
  outc("body", body?[[[[NSString alloc] initWithData:body encoding:NSUTF8StringEncoding] autorelease] UTF8String]:"(nil)");
  outc("DONE","1");
  [pool release];
  return 0;
}
