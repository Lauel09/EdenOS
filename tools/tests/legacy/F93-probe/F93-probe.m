// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <stdio.h>
static void p(NSString *s){ printf("%s\n", [s UTF8String]); fflush(stdout); }
static NSString *normPtr(NSString *s){
    NSMutableString *r=[NSMutableString string];
    NSUInteger i=0,n=[s length];
    while(i<n){
        if([s characterAtIndex:i]=='0' && i+1<n && [s characterAtIndex:i+1]=='x'){
            [r appendString:@"0xPTR"]; i+=2;
            while(i<n){ unichar c=[s characterAtIndex:i]; if((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')) i++; else break; }
        } else { [r appendFormat:@"%C", [s characterAtIndex:i]]; i++; }
    }
    return r;
}
@interface F93SubInterval : NSDateInterval @end
@implementation F93SubInterval @end
int main(void){
 @autoreleasepool {
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
  id SENT=[[NSObject alloc] init];
  NSDate *d0=[NSDate dateWithTimeIntervalSince1970:0];
  NSDate *d1=[NSDate dateWithTimeIntervalSince1970:1582934400.5];
  NSISO8601DateFormatter *f=[[NSISO8601DateFormatter alloc] init];
  p([NSString stringWithFormat:@"f93 iso opts=%lu tzOff=%ld str0=%@ str1=%@ strNil=%@",
     (unsigned long)[f formatOptions], (long)[[f timeZone] secondsFromGMTForDate:d0],
     [f stringFromDate:d0], [f stringFromDate:d1], [f stringFromDate:nil]?@"set":@"(nil)"]);
  p([NSString stringWithFormat:@"f93 iso responds update=%d getErr=%d getRange=%d", [f respondsToSelector:@selector(updateFormatter)], [f respondsToSelector:@selector(getObjectValue:forString:errorDescription:)], [f respondsToSelector:@selector(getObjectValue:forString:range:error:)]]);
  @try{ [f updateFormatter]; p([NSString stringWithFormat:@"f93 iso update=ok str=%@", [f stringFromDate:d0]]); } @catch(id e){ p(@"f93 iso update=exc"); }
  // dateFromString basics incl host prefix parse
  NSArray *dtests=@[@"1970-01-01T00:00:00Z", @"1970-01-01T00:00:00Zx", @" 1970-01-01T00:00:00Z", @"\t1970-01-01T00:00:00Z", @"XX1970-01-01T00:00:00Z", @"", @"x"];
  for(NSString *s in dtests){ NSDate *d=[f dateFromString:s]; p([NSString stringWithFormat:@"f93 iso df [%@] -> %@", s, d?[NSString stringWithFormat:@"%.3f",[d timeIntervalSince1970]]:@"(nil)"]); }
  // week roundtrip (canonical produced form)
  [f setFormatOptions:NSISO8601DateFormatWithYear|NSISO8601DateFormatWithWeekOfYear|NSISO8601DateFormatWithDay|NSISO8601DateFormatWithTime|NSISO8601DateFormatWithTimeZone|NSISO8601DateFormatWithDashSeparatorInDate|NSISO8601DateFormatWithColonSeparatorInTime|NSISO8601DateFormatWithColonSeparatorInTimeZone];
  NSString *ws=[f stringFromDate:d0];
  p([NSString stringWithFormat:@"f93 iso week str=%@ back=%.3f", ws, [[f dateFromString:ws] timeIntervalSince1970]]);
  [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime|NSISO8601DateFormatWithFractionalSeconds];
  p([NSString stringWithFormat:@"f93 iso frac str=%@ back=%.3f", [f stringFromDate:d1], [[f dateFromString:@"2020-02-29T00:00:00.500Z"] timeIntervalSince1970]]);
  [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime];
  // getObjectValue:forString:errorDescription:
  NSArray *gtests=@[@"1970-01-01T00:00:00Z", @"1970-01-01T01:00:00+01:00", @"hello", @"", @"1970-01-01", @"1970-01-01T00:00:00Zx", @" 1970-01-01T00:00:00Z", @"1970-01-01T00:00:00.500Z"];
  for(NSString *s in gtests){
    id obj=SENT; NSString *err=@"ERRSENT";
    BOOL ok=[f getObjectValue:&obj forString:s errorDescription:&err];
    p([NSString stringWithFormat:@"f93 iso getErr [%@] ok=%d objNil=%d objSent=%d ti=%.3f err=%@", s, ok, obj==nil, obj==SENT, (obj&&obj!=SENT)?[obj timeIntervalSince1970]:-99999, err?err:@"(nil)"]);
  }
  { id obj=SENT; NSString *err=@"ERRSENT"; BOOL ok=[f getObjectValue:&obj forString:nil errorDescription:&err]; p([NSString stringWithFormat:@"f93 iso getErrNil ok=%d objNil=%d errNil=%d", ok, obj==nil, err==nil]); }
  { id obj=nil; BOOL ok=[f getObjectValue:&obj forString:@"bad" errorDescription:NULL]; p([NSString stringWithFormat:@"f93 iso getErrNullErr ok=%d objNil=%d", ok, obj==nil]); }
  // getObjectValue:forString:range:error:
  struct { const char *label; NSString *s; NSRange r; int mode; } rc[] = {
    {"full", @"1970-01-01T00:00:00Z", {0,20}, 0},
    {"exactMid", @"XX1970-01-01T00:00:00ZYY", {2,20}, 0},
    {"trailingWhole", @"1970-01-01T00:00:00Zx", {0,21}, 0},
    {"leadSpaceWhole", @" 1970-01-01T00:00:00Z", {0,21}, 0},
    {"twoDates", @"1970-01-01T00:00:00Z 1980-01-01T00:00:00Z", {0,41}, 0},
    {"oobLen", @"1970-01-01T00:00:00Z", {0,999}, 0},
    {"invalid", @"hello", {0,5}, 0},
    {"midSlice", @"1970-01-01T00:00:00Z", {5,10}, 0},
    {"emptyRange", @"1970-01-01T00:00:00Z", {0,0}, 0},
    {"badLoc", @"1970-01-01T00:00:00Z", {50,3}, 0},
    {"locEqLen", @"1970-01-01T00:00:00Z", {20,0}, 0},
    {"emptyStr", @"", {3,2}, 0},
    {"nilStr", nil, {3,2}, 0},
    {"nullRange", @"1970-01-01T00:00:00Z", {0,20}, 1},
    {"nullErrFail", @"bad", {0,3}, 2},
  };
  for(unsigned i=0;i<sizeof(rc)/sizeof(rc[0]);i++){
    id obj=SENT; NSError *err=(NSError*)SENT; NSRange r=rc[i].r;
    BOOL ok=[f getObjectValue:&obj forString:rc[i].s range:(rc[i].mode==1?NULL:&r) error:(rc[i].mode==2?NULL:&err)];
    BOOL errTouched = (rc[i].mode==2)?NO:(err!=(NSError*)SENT);
    p([NSString stringWithFormat:@"f93 iso getRange %s ok=%d objSent=%d objNil=%d ti=%.3f errTouched=%d errDom=%@ errCode=%ld errLoc=%@ invalid=%@ rangeOut={%lu,%lu}",
       rc[i].label, ok, obj==SENT, obj==nil, (obj&&obj!=SENT)?[obj timeIntervalSince1970]:-99999, errTouched,
       errTouched?[[err domain] description]:@"-", errTouched?(long)[err code]:-1L,
       errTouched?[[err localizedDescription] description]:@"-",
       errTouched?[[[err userInfo] objectForKey:@"NSInvalidValue"] description]:@"-",
       (unsigned long)r.location, (unsigned long)r.length]);
  }
  // stringForObjectValue + tz nil + class method
  p([NSString stringWithFormat:@"f93 iso stringFor date=%@ str=%@ num=%@ nil=%@",
     [f stringForObjectValue:d0], [f stringForObjectValue:@"x"]?@"set":@"(nil)", [f stringForObjectValue:@42]?@"set":@"(nil)", [f stringForObjectValue:nil]?@"set":@"(nil)"]);
  [f setTimeZone:nil];
  p([NSString stringWithFormat:@"f93 iso tzNil off=%ld str=%@", (long)[[f timeZone] secondsFromGMTForDate:d0], [f stringFromDate:d0]]);
  p([NSString stringWithFormat:@"f93 iso classNilTz=%@ classNilDate=%@",
     [NSISO8601DateFormatter stringFromDate:d0 timeZone:nil formatOptions:NSISO8601DateFormatWithInternetDateTime],
     [NSISO8601DateFormatter stringFromDate:nil timeZone:nil formatOptions:NSISO8601DateFormatWithInternetDateTime]?@"set":@"(nil)"]);
  // NSError 2048 synthesis (generic)
  { NSError *e=[NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:@{@"NSInvalidValue": @"hello"}]; p([NSString stringWithFormat:@"f93 err2048 loc=%@", [e localizedDescription]]); }
  { NSError *e=[NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:nil]; p([NSString stringWithFormat:@"f93 err2048nil loc=%@", [e localizedDescription]]); }

  // NSDateInterval
  Class conc=NSClassFromString(@"_NSConcreteDateInterval");
  p([NSString stringWithFormat:@"f93 di conc=%@ super=%@", conc?NSStringFromClass(conc):@"(nil)", conc?NSStringFromClass([conc superclass]):@"-"]);
  id a1=[NSDateInterval allocWithZone:NULL];
  id a2=[NSDateInterval alloc];
  p([NSString stringWithFormat:@"f93 di allocZone=%@ alloc=%@ zoneIsConc=%d", NSStringFromClass([a1 class]), NSStringFromClass([a2 class]), conc?[a1 isKindOfClass:conc]:-1]);
  NSDate *ds=[NSDate dateWithTimeIntervalSince1970:100], *de=[NSDate dateWithTimeIntervalSince1970:160.25];
  NSDateInterval *iv=[[NSDateInterval allocWithZone:NULL] initWithStartDate:ds endDate:de];
  NSDateInterval *iv2=[[NSDateInterval alloc] initWithStartDate:ds endDate:de];
  p([NSString stringWithFormat:@"f93 di init class=%@ start=%.3f end=%.3f dur=%.6f equal=%d hashEq=%d classForCoder=%@",
     NSStringFromClass([iv class]), [iv.startDate timeIntervalSince1970], [iv.endDate timeIntervalSince1970], [iv duration], [iv isEqual:iv2], [iv hash]==[iv2 hash], NSStringFromClass([iv classForCoder])]);
  p([NSString stringWithFormat:@"f93 di desc=%@", normPtr([iv description])]);
  NSDateInterval *zero=[[NSDateInterval alloc] initWithStartDate:ds duration:0];
  p([NSString stringWithFormat:@"f93 di descZero=%@", normPtr([zero description])]);
  id cp=[iv copy];
  p([NSString stringWithFormat:@"f93 di copySame=%d copyClass=%@", cp==iv, NSStringFromClass([cp class])]);
  @try{ id sub=[[F93SubInterval alloc] initWithStartDate:ds endDate:de]; p([NSString stringWithFormat:@"f93 di subInit class=%@", NSStringFromClass([sub class])]); } @catch(id e){ p([NSString stringWithFormat:@"f93 di subInit exc=%@ reason=%@", [e name], [e reason]]); }
  @try{ id sub=[[F93SubInterval alloc] init]; p([NSString stringWithFormat:@"f93 di subPlain class=%@", NSStringFromClass([sub class])]); } @catch(id e){ p([NSString stringWithFormat:@"f93 di subPlain exc=%@ reason=%@", [e name], [e reason]]); }
  NSData *arch=[NSKeyedArchiver archivedDataWithRootObject:iv requiringSecureCoding:YES error:NULL];
  NSDateInterval *dec=[NSKeyedUnarchiver unarchivedObjectOfClass:[NSDateInterval class] fromData:arch error:NULL];
  p([NSString stringWithFormat:@"f93 di arch class=%@ equal=%d dur=%.3f", dec?NSStringFromClass([dec class]):@"(nil)", [dec isEqual:iv], [dec duration]]);

  // NSJSONSerialization streams
  NSOutputStream *os=[NSOutputStream outputStreamToMemory]; [os open];
  NSError *err=nil;
  NSInteger n=[NSJSONSerialization writeJSONObject:@{@"a": @1} toStream:os options:0 error:&err];
  p([NSString stringWithFormat:@"f93 json writeMem n=%ld errNil=%d data=%@", (long)n, err==nil, [[NSString alloc] initWithData:[os propertyForKey:NSStreamDataWrittenToMemoryStreamKey] encoding:NSUTF8StringEncoding]]);
  [os close];
  NSOutputStream *osb=[NSOutputStream outputStreamToMemory]; [osb open]; err=nil;
  NSInteger nb=[NSJSONSerialization writeJSONObject:@{@"a": @"x\001y"} toStream:osb options:0 error:&err];
  p([NSString stringWithFormat:@"f93 json writeBad n=%ld errNil=%d data=%@", (long)nb, err==nil, [[NSString alloc] initWithData:[osb propertyForKey:NSStreamDataWrittenToMemoryStreamKey] encoding:NSUTF8StringEncoding]]);
  [osb close];
  NSOutputStream *osf=[NSOutputStream outputStreamToMemory]; [osf open]; err=nil;
  NSInteger nf2=[NSJSONSerialization writeJSONObject:@42 toStream:osf options:NSJSONWritingFragmentsAllowed error:&err]; [osf close];
  p([NSString stringWithFormat:@"f93 json writeFrag n=%ld data=%@", (long)nf2, [[NSString alloc] initWithData:[osf propertyForKey:NSStreamDataWrittenToMemoryStreamKey] encoding:NSUTF8StringEncoding]]);
  @try{ [NSJSONSerialization writeJSONObject:@42 toStream:[NSOutputStream outputStreamToMemory] options:0 error:&err]; p(@"f93 json writeScalarUnopened=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json writeScalarUnopened exc=%@ reason=%@", [e name], [e reason]]); }
  { NSOutputStream *oso=[NSOutputStream outputStreamToMemory]; [oso open]; @try{ [NSJSONSerialization writeJSONObject:@42 toStream:oso options:0 error:&err]; p(@"f93 json writeScalar=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json writeScalar exc=%@ reason=%@", [e name], [e reason]]); } [oso close]; }
  @try{ [NSJSONSerialization writeJSONObject:@{@"a":@1} toStream:nil options:0 error:&err]; p(@"f93 json writeNil=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json writeNil exc=%@ reason=%@", [e name], [e reason]]); }
  @try{ [NSJSONSerialization writeJSONObject:@42 toStream:nil options:0 error:&err]; p(@"f93 json writeScalarNil=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json writeScalarNil exc=%@ reason=%@", [e name], [e reason]]); }
  NSData *jdata=[@"{\"a\":1}" dataUsingEncoding:NSUTF8StringEncoding];
  NSInputStream *is=[NSInputStream inputStreamWithData:jdata]; [is open]; err=nil;
  id jo=[NSJSONSerialization JSONObjectWithStream:is options:0 error:&err];
  p([NSString stringWithFormat:@"f93 json readMem a=%d errNil=%d", jo?[[jo objectForKey:@"a"] intValue]:-1, err==nil]);
  id jo2=[NSJSONSerialization JSONObjectWithStream:is options:0 error:&err];
  p([NSString stringWithFormat:@"f93 json readMem2 objNil=%d errDom=%@ errCode=%ld debug=%@", jo2==nil, err?[err domain]:@"-", err?(long)[err code]:-1L, err?[[[err userInfo] objectForKey:@"NSDebugDescription"] description]:@"-"]);
  [is close];
  NSInputStream *isb=[NSInputStream inputStreamWithData:[@"{bad" dataUsingEncoding:NSUTF8StringEncoding]]; [isb open];
  err=(NSError*)SENT; id job=[NSJSONSerialization JSONObjectWithStream:isb options:0 error:&err]; [isb close];
  p([NSString stringWithFormat:@"f93 json readBad objNil=%d errDom=%@ errCode=%ld debug=%@", job==nil, [err domain], (long)[err code], [[[err userInfo] objectForKey:@"NSDebugDescription"] description]]);
  @try{ [NSJSONSerialization JSONObjectWithStream:nil options:0 error:&err]; p(@"f93 json readNil=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json readNil exc=%@ reason=%@", [e name], [e reason]]); }
  @try{ [NSJSONSerialization JSONObjectWithStream:[NSInputStream inputStreamWithData:jdata] options:0 error:&err]; p(@"f93 json readUnopened=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"f93 json readUnopened exc=%@ reason=%@", [e name], [e reason]]); }
  NSInputStream *isf=[NSInputStream inputStreamWithData:[@"42" dataUsingEncoding:NSUTF8StringEncoding]]; [isf open]; err=nil;
  id jof=[NSJSONSerialization JSONObjectWithStream:isf options:NSJSONReadingAllowFragments error:&err]; [isf close];
  p([NSString stringWithFormat:@"f93 json readFrag val=%d errNil=%d", jof?[jof intValue]:-1, err==nil]);
  NSString *path=[NSTemporaryDirectory() stringByAppendingPathComponent:@"f93json.txt"];
  NSOutputStream *fos=[NSOutputStream outputStreamToFileAtPath:path append:NO]; [fos open]; err=nil;
  NSInteger nfile=[NSJSONSerialization writeJSONObject:@[@1,@"two"] toStream:fos options:NSJSONWritingPrettyPrinted error:&err]; [fos close];
  NSInputStream *fis=[NSInputStream inputStreamWithFileAtPath:path]; [fis open]; err=nil;
  id jfile=[NSJSONSerialization JSONObjectWithStream:fis options:0 error:&err]; [fis close];
  p([NSString stringWithFormat:@"f93 json file n=%ld errNil=%d count=%lu first=%d second=%@", (long)nfile, err==nil, jfile?(unsigned long)[jfile count]:0UL, jfile?[[jfile objectAtIndex:0] intValue]:-1, jfile?[[jfile objectAtIndex:1] description]:@"-"]);
  NSInputStream *isst=[NSInputStream inputStreamWithData:jdata];
  p([NSString stringWithFormat:@"f93 json status unopened=%lu", (unsigned long)[isst streamStatus]]);
  [isst open]; p([NSString stringWithFormat:@"f93 json status opened=%lu", (unsigned long)[isst streamStatus]]);
  [isst close]; p([NSString stringWithFormat:@"f93 json status closed=%lu", (unsigned long)[isst streamStatus]]);
 }
 return 0;
}
