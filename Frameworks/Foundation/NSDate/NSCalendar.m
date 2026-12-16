/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSCalendar.h>
#import <Foundation/NSDateComponents.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSDateFormatter.h>

NSString * const NSGregorianCalendar=@"gregorian";

@implementation NSCalendar 

-copyWithZone:(NSZone *)zone {
   NSCalendar *result=NSCopyObject(self,0,zone);
   
   result->_identifier=[_identifier copy];
   result->_timeZone=[_timeZone copy];
   result->_locale=[_locale copy];
   
   return result;
}

+currentCalendar {
   return [[[self alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
}

+autoupdatingCurrentCalendar {
   return [[[self alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
}

-initWithCalendarIdentifier:(NSString *)identifier {
   _identifier=[identifier copy];
   _timeZone=[[NSTimeZone defaultTimeZone] copy];
   if([identifier isEqualToString:NSGregorianCalendar]){
    _firstWeekday=1;
    _minimumDaysInFirstWeek=1;
   }
   return self;
}

-(void)dealloc {
   [_identifier release];
   [_timeZone release];
   [super dealloc];
}

-(NSString *)calendarIdentifier {
   return _identifier;
}

-(NSUInteger)firstWeekday {
   return _firstWeekday;
}

-(NSUInteger)minimumDaysInFirstWeek {
   return _minimumDaysInFirstWeek;
}

-(NSTimeZone *)timeZone {
   return _timeZone;
}

-(NSLocale *)locale {
   return _locale;
}

-(void)setFirstWeekday:(NSUInteger)weekday {
   _firstWeekday=weekday;
}

-(void)setMinimumDaysInFirstWeek:(NSUInteger)days {
   _minimumDaysInFirstWeek=days;
}

-(void)setTimeZone:(NSTimeZone *)timeZone {
   timeZone=[timeZone retain];
   [_timeZone release];
   _timeZone=timeZone;
}

-(void)setLocale:(NSLocale *)locale {
   locale=[locale retain];
   [_locale release];
   _locale=locale;
}

-(NSRange)minimumRangeOfUnit:(NSCalendarUnit)unit {
   NSUnimplementedMethod();
   return NSMakeRange(0,0);
}

-(NSRange)maximumRangeOfUnit:(NSCalendarUnit)unit {
   NSUnimplementedMethod();
   return NSMakeRange(0,0);
}

-(NSRange)rangeOfUnit:(NSCalendarUnit)unit inUnit:(NSCalendarUnit)inUnit forDate:(NSDate *)date {
   /* Host ranges (probe): day-in-month {1,days}, day-in-year {1,365/6},
      month-in-year {1,12}, hour-in-day {0,24}, minute-in-hour {0,60},
      second-in-minute {0,60}, weekday-in-week {1,7}, week-of-year-in-year {1,weeks}. */
   static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                        {31,29,31,30,31,30,31,31,30,31,30,31}};
   NSTimeInterval interval=[date timeIntervalSinceReferenceDate];
   interval=NSMoveIntervalFromTimeZoneToGMT(interval,_timeZone ? _timeZone : [NSTimeZone localTimeZone]);
   NSInteger year=NSYearFromTimeInterval(interval);
   NSInteger month=NSMonthFromTimeInterval(interval);
   BOOL leap=(year%4==0 && year%100!=0)||year%400==0;
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitMonth)
    return NSMakeRange(1,monthDays[leap?1:0][month-1]);
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitYear)
    return NSMakeRange(1,leap?366:365);
   if(unit==NSCalendarUnitMonth && inUnit==NSCalendarUnitYear)
    return NSMakeRange(1,12);
   if(unit==NSCalendarUnitHour && inUnit==NSCalendarUnitDay)
    return NSMakeRange(0,24);
   if(unit==NSCalendarUnitMinute && inUnit==NSCalendarUnitHour)
    return NSMakeRange(0,60);
   if(unit==NSCalendarUnitSecond && inUnit==NSCalendarUnitMinute)
    return NSMakeRange(0,60);
   if(unit==NSWeekdayCalendarUnit || unit==NSCalendarUnitWeekday)
    return NSMakeRange(1,7);
   if(unit==NSCalendarUnitWeekOfYear && inUnit==NSCalendarUnitYear)
    return NSMakeRange(1,53); /* host probe 1995-2035: {1,53} */
   NSUnimplementedMethod();
   return NSMakeRange(0,0);
}

-(NSUInteger)ordinalityOfUnit:(NSCalendarUnit)unit inUnit:(NSCalendarUnit)inUnit forDate:(NSDate *)date {
   NSUnimplementedMethod();
   return 0;
}

-(NSDateComponents *)components:(NSUInteger)flags fromDate:(NSDate *)date {
   NSDateComponents *result=[[[NSDateComponents alloc] init] autorelease];
   NSTimeInterval interval=[date timeIntervalSinceReferenceDate];
   
  interval=NSMoveIntervalFromTimeZoneToGMT(interval,_timeZone ? _timeZone : [NSTimeZone localTimeZone]);
   
   if(flags&NSEraCalendarUnit)
    NSUnimplementedMethod();
   if(flags&NSYearCalendarUnit)
    [result setYear:NSYearFromTimeInterval(interval)];
   if(flags&NSMonthCalendarUnit)
    [result setMonth:NSMonthFromTimeInterval(interval)];
   if(flags&NSDayCalendarUnit)
    [result setDay:NSDayOfMonthFromTimeInterval(interval)];
   if(flags&NSHourCalendarUnit)
    [result setHour:NS24HourFromTimeInterval(interval)];
   if(flags&NSMinuteCalendarUnit)
    [result setMinute:NSMinuteFromTimeInterval(interval)];
   if(flags&NSSecondCalendarUnit)
    [result setSecond:NSSecondFromTimeInterval(interval)];
   if((flags&NSWeekCalendarUnit) || (flags&NSCalendarUnitWeekOfYear)) {
    /* weekOfYear (minDaysInFirstWeek==1 formula; host probe 2020-02-29 -> 9) */
    static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                         {31,29,31,30,31,30,31,31,30,31,30,31}};
    NSInteger year = NSYearFromTimeInterval(interval);
    NSInteger month = NSMonthFromTimeInterval(interval);
    NSInteger day = NSDayOfMonthFromTimeInterval(interval);
    BOOL leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    NSInteger ordinal = day;
    NSInteger mi;
    for (mi = 1; mi < month; mi++) ordinal += monthDays[leap ? 1 : 0][mi - 1];
    NSInteger weekday = NSWeekdayFromTimeInterval(interval) + 1; /* 1 = Sunday */
    NSInteger jan1Weekday = weekday - ((ordinal - 1) % 7);
    while (jan1Weekday < 1) jan1Weekday += 7;
    NSInteger firstWeekday = _firstWeekday ? _firstWeekday : 1;
    NSInteger offset = (jan1Weekday - firstWeekday + 7) % 7;
    NSInteger week = (ordinal - 1 - offset) / 7 + 1;
    if (week < 1) week = 1;
    [result setWeekOfYear:week];
   }
   if(flags&NSWeekdayCalendarUnit)
    [result setWeekday:NSWeekdayFromTimeInterval(interval)+1];
   if(flags&NSWeekdayOrdinalCalendarUnit)
    NSUnimplementedMethod();
#if 0
   if(flags&NSQuarterCalendarUnit)
    NSUnimplementedMethod();
#endif
    
   return result;
}

-(NSDateComponents *)components:(NSUInteger)flags fromDate:(NSDate *)fromDate toDate:(NSDate *)toDate options:(NSUInteger)options {
   NSUnimplementedMethod();
   return nil;
}

-(NSDate *)dateByAddingComponents:(NSDateComponents *)components toDate:(NSDate *)date options:(NSUInteger)options {
   /* Apple: add the supplied component values to the calendar components of
    * date, then rebuild the date.  The GNUstep calendar store has no direct
    * "add" primitive, so round-trip through -components:fromDate: and
    * -dateFromComponents: (host probe X5 S6_cal_add: 2001-01-01 + 1 day). */
   NSUInteger units=NSYearCalendarUnit|NSMonthCalendarUnit|NSDayCalendarUnit|
       NSHourCalendarUnit|NSMinuteCalendarUnit|NSSecondCalendarUnit;
   NSDateComponents *base=[self components:units fromDate:date];
   NSDateComponents *sum=[[[NSDateComponents alloc] init] autorelease];
   NSInteger c;
#define A8ADD(field, setter) do { c=[components field]; \
    [sum setter c==NSUndefinedDateComponent ? [base field] : [base field]+c]; } while(0)
   A8ADD(year, setYear:);
   A8ADD(month, setMonth:);
   A8ADD(day, setDay:);
   A8ADD(hour, setHour:);
   A8ADD(minute, setMinute:);
   A8ADD(second, setSecond:);
#undef A8ADD
   return [self dateFromComponents:sum];
}

-(NSDate *)dateByAddingUnit:(NSCalendarUnit)unit value:(NSInteger)value toDate:(NSDate *)date options:(NSUInteger)opts {
   NSDateComponents *c = [[[NSDateComponents alloc] init] autorelease];
   switch (unit) {
      case NSCalendarUnitYear: [c setYear:value]; break;
      case NSCalendarUnitMonth: [c setMonth:value]; break;
      case NSCalendarUnitWeekOfYear: [c setDay:value * 7]; break;
      case NSCalendarUnitDay: [c setDay:value]; break;
      case NSCalendarUnitHour: [c setHour:value]; break;
      case NSCalendarUnitMinute: [c setMinute:value]; break;
      case NSCalendarUnitSecond: [c setSecond:value]; break;
      default: break;
   }
   return [self dateByAddingComponents:c toDate:date options:opts];
}

-(NSDate *)dateFromComponents:(NSDateComponents *)components {
   NSInteger year=0;
   NSInteger month=0;
   NSInteger day=0;
   NSInteger hour=0;
   NSInteger minute=0;
   NSInteger second=0;
   NSInteger milliseconds=0;
   NSInteger check;

// FIXME: doesn't handle all components
   
   if((check=[components year])!=NSUndefinedDateComponent)
    year=check;
   if((check=[components month])!=NSUndefinedDateComponent)
    month=check;
   if((check=[components day])!=NSUndefinedDateComponent)
    day=check;
   if((check=[components hour])!=NSUndefinedDateComponent)
    hour=check;
   if((check=[components minute])!=NSUndefinedDateComponent)
    minute=check;
   if((check=[components second])!=NSUndefinedDateComponent)
    second=check;
    
   NSTimeInterval interval=NSTimeIntervalWithComponents(year,month,day,hour,minute,second,milliseconds);

   interval=NSMoveIntervalFromGMTToTimeZone(interval,_timeZone ? _timeZone : [NSTimeZone localTimeZone]);

   return [NSDate dateWithTimeIntervalSinceReferenceDate:interval];
}

@end
