/* Z3-keyed.m -- NSKeyedArchiver roundtrip parity gate.  Compiled for host
 * (Apple Foundation = spec) and guest.  Apple writes a binary plist by
 * default; arch_head compares its magic and object-table header bytes. */
#ifdef Z3_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSException.h>
#endif
#include <stdio.h>
static void outc(const char *k,const char *v){ printf("Z3K_%s %s\n",k,v?v:"(nil)"); fflush(stdout); }
static const char *d(id o){ return o?[[o description] UTF8String]:"(nil)"; }
static void outhead(NSData *arch){
  unsigned char b[16]={0}; NSUInteger n=[arch length]>16?16:[arch length];
  [arch getBytes:b range:NSMakeRange(0,n)];
  char h[34]; unsigned i;
  for(i=0;i<n;i++) sprintf(h+2*i,"%02x",b[i]);
  h[2*n]=0; outc("arch_head",h);
}
int main(void){
  NSAutoreleasePool *pool=[NSAutoreleasePool new];
  NSDictionary *src=[NSDictionary dictionaryWithObject:@"v" forKey:@"k"];
  NSData *arch=[NSKeyedArchiver archivedDataWithRootObject:src];
  outhead(arch);
  id pl=[NSPropertyListSerialization propertyListFromData:arch
             mutabilityOption:NSPropertyListImmutable format:NULL errorDescription:NULL];
  outc("plist_count", [[NSString stringWithFormat:@"%lu",(unsigned long)[pl count]] UTF8String]);
  outc("plist_desc", d(pl));
  outc("top", [pl objectForKey:@"$top"] ? "PRESENT" : "(nil)");
  id objs=[pl objectForKey:@"$objects"];
  outc("objects_n", [[NSString stringWithFormat:@"%lu",(unsigned long)[objs count]] UTF8String]);
  @try {
    id un=[NSKeyedUnarchiver unarchiveObjectWithData:arch];
    outc("unarchived", d(un));
  } @catch (id e) { outc("unarchived", [[NSString stringWithFormat:@"EXC:%@:%@",[e name],[e reason]] UTF8String]); }
  outc("DONE","1");
  [pool release];
  return 0;
}
