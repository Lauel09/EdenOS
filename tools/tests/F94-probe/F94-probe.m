// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <stdio.h>
static void p(NSString *s){ printf("%s\n", s?[s UTF8String]:"(nil)"); fflush(stdout); }
static void tzCase(NSString *label, NSTimeZone *tz){
  [NSTimeZone setDefaultTimeZone:tz];
  NSDate *d0=[NSDate dateWithTimeIntervalSince1970:0];
  NSDate *d1=[NSDate dateWithTimeIntervalSince1970:1582934400];
  p([NSString stringWithFormat:@"%@ defOff=%ld desc0=%@ desc1=%@", label, (long)[tz secondsFromGMT], [d0 description], [d1 description]]);
  p([NSString stringWithFormat:@"%@ descLocNil=%@", label, [d0 descriptionWithLocale:nil]]);
  p([NSString stringWithFormat:@"%@ descCalNilNil=%@", label, [d0 descriptionWithCalendarFormat:nil timeZone:nil locale:nil]]);
  p([NSString stringWithFormat:@"%@ descCalFmtNilTz=%@", label, [d0 descriptionWithCalendarFormat:@"%Y-%m-%d %H:%M:%S %z" timeZone:nil locale:nil]]);
  NSTimeZone *exp=[NSTimeZone timeZoneForSecondsFromGMT:-18000];
  p([NSString stringWithFormat:@"%@ descCalFmtExpTz=%@", label, [d0 descriptionWithCalendarFormat:@"%Y-%m-%d %H:%M:%S %z" timeZone:exp locale:nil]]);
  p([NSString stringWithFormat:@"%@ descCalNilExpTz=%@", label, [d0 descriptionWithCalendarFormat:nil timeZone:exp locale:nil]]);
  p([NSString stringWithFormat:@"%@ arrDescLocNil=%@", label, [[NSArray arrayWithObject:d0] descriptionWithLocale:nil]]);
}
static void isoCase(NSISO8601DateFormatOptions opts, const char *label, NSArray *tests){
  NSISO8601DateFormatter *f=[[NSISO8601DateFormatter alloc] init];
  [f setFormatOptions:opts];
  [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
  for(NSString *s in tests){
    NSDate *d=[f dateFromString:s];
    id obj=(id)@"SENT"; NSError *err=(NSError*)@"SENT"; NSRange r=NSMakeRange(0,[s length]);
    BOOL ok=[f getObjectValue:&obj forString:s range:&r error:&err];
    p([NSString stringWithFormat:@"iso %s [%@] df=%@ ok=%d range={%lu,%lu}", label, s, d?[NSString stringWithFormat:@"%.3f",[d timeIntervalSince1970]]:@"(nil)", ok, (unsigned long)r.location,(unsigned long)r.length]);
  }
  NSDate *d0=[NSDate dateWithTimeIntervalSince1970:0];
  NSString *ps=[f stringFromDate:d0];
  NSDate *back=[f dateFromString:ps];
  p([NSString stringWithFormat:@"prod %s str=%@ back=%@", label, ps, back?[NSString stringWithFormat:@"%.3f",[back timeIntervalSince1970]]:@"(nil)"]);
}
int main(void){
 @autoreleasepool {
  tzCase(@"tzGMT", [NSTimeZone timeZoneForSecondsFromGMT:0]);
  tzCase(@"tzPlus530", [NSTimeZone timeZoneForSecondsFromGMT:19800]);
  tzCase(@"tzMinus5", [NSTimeZone timeZoneForSecondsFromGMT:-18000]);
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:19800]];
  @try{
    NSCalendarDate *cd=[NSCalendarDate dateWithTimeIntervalSince1970:0];
    p([NSString stringWithFormat:@"caldate desc=%@ fmt=%@", [cd description], [cd calendarFormat]]);
    [cd setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:-18000]];
    p([NSString stringWithFormat:@"caldateExp desc=%@ locNil=%@", [cd description], [cd descriptionWithLocale:nil]]);
  } @catch(id e){ p([NSString stringWithFormat:@"caldate exc=%@ %@", [e name],[e reason]]); }
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];

  NSISO8601DateFormatOptions WD = NSISO8601DateFormatWithYear|NSISO8601DateFormatWithWeekOfYear|NSISO8601DateFormatWithDay;
  NSISO8601DateFormatOptions W = NSISO8601DateFormatWithYear|NSISO8601DateFormatWithWeekOfYear;
  NSISO8601DateFormatOptions D = NSISO8601DateFormatWithDashSeparatorInDate;
  NSISO8601DateFormatOptions C = NSISO8601DateFormatWithColonSeparatorInTime;
  NSISO8601DateFormatOptions CZ = NSISO8601DateFormatWithColonSeparatorInTimeZone;
  NSISO8601DateFormatOptions Time = NSISO8601DateFormatWithTime|NSISO8601DateFormatWithTimeZone;
  NSISO8601DateFormatOptions S = NSISO8601DateFormatWithSpaceBetweenDateAndTime;
  isoCase(WD|D, "WDashDateOnly", @[@"1970-W01-04",@"1970-W01-4",@"1970-W014",@"1970-W0104",@"1970W0104",@"1970-W1-04",@"1970-W1-4",@"1970-w01-04",@"1970-W01-00",@"1970-W01-07",@"1970-W01-08",@"1970-W01-09",@"1970-W01-0",@"1970-W01-8",@"1970-W00-01",@"1970-W53-01",@"2020-W53-07",@"2019-W53-01",@"1970-W54-01",@"1970-W01-04x",@"1970-W01-04T00:00:00Z",@" 1970-W01-04",@"1970-W01-044",@"1970-W01-40",@"1970-W01-004",@"1970-W001-04",@"970-W01-04",@"01970-W01-04"]);
  isoCase(WD, "WNoDashDateOnly", @[@"1970W0104",@"1970W014",@"1970W104",@"1970W01044",@"1970W010104",@"1970W11",@"1970W1",@"1970W99",@"1970W01-04",@"1970-W01-04",@"1970W01-04"]);
  isoCase(WD|D|C|Time, "WDashColonTZ", @[@"1970-W01-04T00:00:00Z",@"1970-W01-4T00:00:00Z",@"1970-W014T00:00:00Z",@"1970-W1-04T00:00:00Z",@"1970-W01-04T000000Z",@"1970-W01-04 00:00:00Z",@"1970-W01-04t00:00:00Z",@"1970-W01-04T00:00:00+01:00",@"1970-W01-04T00:00:00+0100",@"1970-W01-04T00:00:00+01",@"1970-W01-04T00:00:00.500Z",@"1970-W01-00T00:00:00Z",@"1970-W01-08T00:00:00Z",@"1970-W00-01T00:00:00Z",@"1970-W54-01T00:00:00Z",@"1970-W01-04T24:00:00Z",@"-0001-W01-01T00:00:00Z"]);
  isoCase(WD|Time, "WNoDashNoColonTZ", @[@"1970W0104T000000Z",@"1970W014T000000Z",@"1970W0104T00:00:00Z",@"1970-W01-04T00:00:00Z"]);
  isoCase(WD|D|C|Time|S, "WDashColonSpace", @[@"1970-W01-04 00:00:00Z",@"1970-W01-04T00:00:00Z"]);
  isoCase(WD|D|C|Time|CZ, "WDashColonTZColon", @[@"1970-W01-04T00:00:00+01:00",@"1970-W01-04T00:00:00+0100"]);
  isoCase(W|D, "NDashDateOnly", @[@"1970-W01",@"1970-W01-4",@"1970-W014",@"1970-W1",@"1970W01",@"1970-W01x",@"1970-W53"]);
  isoCase(W, "NNoDashDateOnly", @[@"1970W01",@"1970-W01"]);
  isoCase(NSISO8601DateFormatWithWeekOfYear|NSISO8601DateFormatWithDay|D, "WeekNoYearDash", @[@"W01-04",@"01-04"]);
  isoCase(NSISO8601DateFormatWithWeekOfYear|D, "WeekOnlyNoYear", @[@"W01"]);
  NSISO8601DateFormatOptions Cal = NSISO8601DateFormatWithYear|NSISO8601DateFormatWithMonth|NSISO8601DateFormatWithDay|NSISO8601DateFormatWithTime|NSISO8601DateFormatWithTimeZone;
  isoCase(Cal|D|C, "CalDashColon", @[@"1970-01-01T00:00:00Z",@"19700101T000000Z",@"1970-1-1T0:0:0Z",@"1970-01-01 00:00:00Z",@"1970-01-01T00:00:00z",@"1970-01-01T00:00:00+1",@"1970-01-01T00:00:00+123",@"1970-01-01T00:00:00-05:30",@"1970-02-29T00:00:00Z",@"1970-02-30T00:00:00Z",@"1970-13-01T00:00:00Z",@"1970-00-01T00:00:00Z",@"1970-01-32T00:00:00Z",@"1970-01-00T00:00:00Z",@"1970-01-01T24:00:00Z",@"1970-01-01T24:01:00Z",@"1970-01-01T25:00:00Z",@"1970-01-01T00:60:00Z",@"1970-01-01T00:00:60Z",@"970-01-01T00:00:00Z"]);
  isoCase(Cal, "CalNoDashNoColon", @[@"19700101T000000Z",@"1970-01-01T00:00:00Z",@"19700101T00:00:00Z"]);
  isoCase(NSISO8601DateFormatWithInternetDateTime|NSISO8601DateFormatWithFractionalSeconds, "CalFrac", @[@"1970-01-01T00:00:00.5Z",@"1970-01-01T00:00:00.05Z",@"1970-01-01T00:00:00.1234Z",@"1970-01-01T00:00:00.Z",@"1970-01-01T00:00:00.500Z"]);
  isoCase(NSISO8601DateFormatWithMonth|NSISO8601DateFormatWithDay|D|C|Time, "MonthDayNoYear", @[@"01-01T00:00:00Z",@"12-31T00:00:00Z"]);
  isoCase(NSISO8601DateFormatWithMonth|NSISO8601DateFormatWithDay, "MDNoDashNoYear", @[@"0101",@"101"]);
  isoCase(NSISO8601DateFormatWithYear|NSISO8601DateFormatWithMonth|D|C|Time, "YearMonth", @[@"1970-01T00:00:00Z",@"1970-01-01T00:00:00Z"]);
  isoCase(NSISO8601DateFormatWithYear|NSISO8601DateFormatWithDay|D, "OrdinalDash", @[@"1970-001",@"1970-01",@"1970-1",@"1970-366",@"1970-367",@"1970-000"]);
  isoCase(NSISO8601DateFormatWithYear|NSISO8601DateFormatWithDay, "OrdinalNoDash", @[@"1970001"]);
  isoCase(NSISO8601DateFormatWithTime|C|NSISO8601DateFormatWithTimeZone, "TimeOnly", @[@"00:00:00Z",@"0:0:0Z",@"23:59:59+01:00"]);
  isoCase(NSISO8601DateFormatWithDay|D, "DayOnly", @[@"01",@"001"]);
  isoCase(WD|Time, "WNoDashTime2", @[@"1970W104T000000Z",@"1970W114T000000Z",@"1970W0114T000000Z",@"1970W01044T000000Z",@"1970W00104T000000Z"]);
  isoCase(Cal|D|C, "CalJulian", @[@"1500-02-29T00:00:00Z",@"1582-10-04T00:00:00Z",@"1582-10-05T00:00:00Z",@"1582-10-15T00:00:00Z",@"0001-01-01T00:00:00Z"]);
  {
    NSISO8601DateFormatter *ff=[[NSISO8601DateFormatter alloc] init];
    [ff setFormatOptions:Cal|D|C];
    [ff setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    double tss[]={-62135596800.0,-14831769600.0,-12219292800.0};
    for(int i=0;i<3;i++){
      NSDate *dd=[NSDate dateWithTimeIntervalSince1970:tss[i]];
      p([NSString stringWithFormat:@"fmtJulian ts=%.0f str=%@", tss[i], [ff stringFromDate:dd]]);
    }
  }
  __block int bcnt=0;
  @try{
    NSBlockOperation *op=[[NSBlockOperation alloc] initWithBlock:^{ bcnt++; }];
    p([NSString stringWithFormat:@"blockop class=%@ blocks=%lu isExec=%d isFin=%d", NSStringFromClass([op class]), (unsigned long)[[op executionBlocks] count], [op isExecuting], [op isFinished]]);
    [op start];
    p([NSString stringWithFormat:@"blockop started cnt=%d isFin=%d isExec=%d", bcnt, [op isFinished], [op isExecuting]]);
    @try{ [op addExecutionBlock:^{ bcnt++; }]; p(@"blockop addAfter=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"blockop addAfter exc=%@ reason=%@", [e name],[e reason]]); }
  } @catch(id e){ p([NSString stringWithFormat:@"blockop exc=%@ reason=%@", [e name],[e reason]]); }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wobjc-method-access"
  @try{ [[NSBlockOperation alloc] initWithBlock:nil]; p(@"blockopNil=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"blockopNil exc=%@ reason=%@", [e name],[e reason]]); }
#pragma clang diagnostic pop
  @try{
    NSBlockOperation *op2=[NSBlockOperation blockOperationWithBlock:^{ bcnt += 10; }];
    p([NSString stringWithFormat:@"blockopFactory blocks=%lu", (unsigned long)[[op2 executionBlocks] count]]);
    [op2 start];
    p([NSString stringWithFormat:@"blockopFactory started cnt=%d isFin=%d", bcnt, [op2 isFinished]]);
  } @catch(id e){ p([NSString stringWithFormat:@"blockopFactory exc=%@ reason=%@", [e name],[e reason]]); }
  @try{ [NSBlockOperation blockOperationWithBlock:nil]; p(@"blockopFactoryNil=noexc"); } @catch(id e){ p([NSString stringWithFormat:@"blockopFactoryNil exc=%@ reason=%@", [e name],[e reason]]); }
 }
 return 0;
}
