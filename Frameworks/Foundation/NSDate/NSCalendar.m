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
#include <math.h>
#include <stdio.h>
#include <os/lock.h>
#include <unicode/ucal.h>
#include <unicode/ustring.h>

NSString * const NSGregorianCalendar=@"gregorian";
NSString * const NSCalendarIdentifierGregorian=@"gregorian";
NSString * const NSCalendarIdentifierISO8601=@"iso8601";

static BOOL EdenCalLeap(NSInteger year) {
   return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static NSInteger EdenDaysFromCivil(NSInteger y, unsigned m, unsigned d) {
   y -= m <= 2;
   NSInteger era = (y >= 0 ? y : y - 399) / 400;
   unsigned yoe = (unsigned)(y - era * 400);
   unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
   unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
   return era * 146097 + (NSInteger)doe - 719468;
}

static void EdenCivilFromDays(NSInteger z, NSInteger *yy, unsigned *mm, unsigned *dd) {
   z += 719468;
   NSInteger era = (z >= 0 ? z : z - 146096) / 146097;
   unsigned doe = (unsigned)(z - era * 146097);
   unsigned yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
   NSInteger y = (NSInteger)yoe + era * 400;
   unsigned doy = doe - (365*yoe + yoe/4 - yoe/100);
   unsigned mp = (5*doy + 2)/153;
   unsigned d = doy - (153*mp + 2)/5 + 1;
   unsigned m = mp + (mp < 10 ? 3 : -9);
   y += (m <= 2);
   *yy = y; *mm = m; *dd = d;
}

static NSInteger EdenWeekdayFromDays(NSInteger z) {
   NSInteger r = ((z % 7) + 7) % 7;
   return (int)(((r + 4) % 7) + 1);
}

static NSInteger EdenWeek1Start(NSInteger year, NSInteger firstWeekday, NSInteger minDays) {
   NSInteger jan1 = EdenDaysFromCivil(year, 1, 1);
   NSInteger wd = EdenWeekdayFromDays(jan1);
   NSInteger offset = (wd - firstWeekday + 7) % 7;
   NSInteger start0 = jan1 - offset;
   if (7 - offset >= minDays) return start0;
   return start0 + 7;
}

static NSInteger EdenCalDaysInMonth(NSInteger year, NSInteger month) {
   static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                        {31,29,31,30,31,30,31,31,30,31,30,31}};
   if (month < 1) month = 1;
   if (month > 12) month = 12;
   return monthDays[EdenCalLeap(year) ? 1 : 0][month - 1];
}

static const char *EdenICUCacheCalendarType(NSString *identifier) {
   if (identifier == nil || [identifier isEqualToString:@"gregorian"] || [identifier isEqualToString:@"iso8601"])
      return "gregorian";
   if ([identifier isEqualToString:@"japanese"]) return "japanese";
   if ([identifier isEqualToString:@"hebrew"]) return "hebrew";
   if ([identifier isEqualToString:@"buddhist"]) return "buddhist";
   if ([identifier isEqualToString:@"chinese"]) return "chinese";
   if ([identifier isEqualToString:@"islamic"]) return "islamic";
   if ([identifier isEqualToString:@"islamic-civil"]) return "islamic-civil";
   if ([identifier isEqualToString:@"islamic-umalqura"]) return "islamic-umalqura";
   if ([identifier isEqualToString:@"persian"]) return "persian";
   if ([identifier isEqualToString:@"roc"]) return "roc";
   return "gregorian";
}

static UCalendarDateFields EdenUnitToUCalField(NSCalendarUnit unit) {
   switch (unit) {
      case NSCalendarUnitEra: return UCAL_ERA;
      case NSCalendarUnitYear: return UCAL_YEAR;
      case NSCalendarUnitMonth: return UCAL_MONTH;
      case NSCalendarUnitDay: return UCAL_DATE;
      case NSCalendarUnitHour: return UCAL_HOUR_OF_DAY;
      case NSCalendarUnitMinute: return UCAL_MINUTE;
      case NSCalendarUnitSecond: return UCAL_SECOND;
      case NSCalendarUnitWeekday: return UCAL_DAY_OF_WEEK;
      case NSCalendarUnitWeekdayOrdinal: return UCAL_DAY_OF_WEEK_IN_MONTH;
      case NSCalendarUnitWeekOfMonth: return UCAL_WEEK_OF_MONTH;
      case NSCalendarUnitWeekOfYear: return UCAL_WEEK_OF_YEAR;
      case NSCalendarUnitYearForWeekOfYear: return UCAL_YEAR_WOY;
      case NSCalendarUnitDayOfYear: return UCAL_DAY_OF_YEAR;
      default: return UCAL_FIELD_COUNT;
   }
}

@implementation NSCalendar {
   os_unfair_lock _ucalLock;
   UCalendar *_cachedUCal;
   BOOL _ucalDirty;
   BOOL _customFirstWeekday;
   BOOL _customMinDays;
}

- (UCalendar *)_lockedUCalendar {
   /* Caller must hold _ucalLock */
   if (_cachedUCal != NULL && !_ucalDirty) {
      return _cachedUCal;
   }
   if (_cachedUCal != NULL) {
      ucal_close(_cachedUCal);
      _cachedUCal = NULL;
   }
   NSString *loc = [_locale localeIdentifier];
   if (loc == nil || [loc length] == 0) loc = @"en_US";
   NSRange at = [loc rangeOfString:@"@"];
   if (at.location != NSNotFound) loc = [loc substringToIndex:at.location];
   const char *type = EdenICUCacheCalendarType(_identifier);
   char locBuf[160];
   snprintf(locBuf, sizeof(locBuf), "%s@calendar=%s", [loc UTF8String], type);

   NSString *tzName = [(_timeZone ? _timeZone : [NSTimeZone localTimeZone]) name];
   UChar tzid[128];
   int32_t tzlen = 0;
   UErrorCode status = U_ZERO_ERROR;
   u_strFromUTF8(tzid, 128, &tzlen, tzName ? [tzName UTF8String] : "GMT", -1, &status);
   if (!U_SUCCESS(status)) return NULL;

   UCalendar *cal = ucal_open(tzid, tzlen, locBuf, UCAL_TRADITIONAL, &status);
   if (U_FAILURE(status) || cal == NULL) return NULL;

   if ([_identifier isEqualToString:NSCalendarIdentifierISO8601]) {
      ucal_setAttribute(cal, UCAL_FIRST_DAY_OF_WEEK, _customFirstWeekday ? (int32_t)_firstWeekday : 2);
      ucal_setAttribute(cal, UCAL_MINIMAL_DAYS_IN_FIRST_WEEK, _customMinDays ? (int32_t)_minimumDaysInFirstWeek : 4);
   } else {
      if (_customFirstWeekday && _firstWeekday > 0)
         ucal_setAttribute(cal, UCAL_FIRST_DAY_OF_WEEK, (int32_t)_firstWeekday);
      if (_customMinDays && _minimumDaysInFirstWeek > 0)
         ucal_setAttribute(cal, UCAL_MINIMAL_DAYS_IN_FIRST_WEEK, (int32_t)_minimumDaysInFirstWeek);
   }

   _cachedUCal = cal;
   _ucalDirty = NO;
   return _cachedUCal;
}

- (UCalendar *)_clonedUCalendar {
   os_unfair_lock_lock(&_ucalLock);
   UCalendar *base = [self _lockedUCalendar];
   UCalendar *clone = NULL;
   if (base != NULL) {
      UErrorCode status = U_ZERO_ERROR;
      clone = ucal_clone(base, &status);
      if (U_FAILURE(status)) {
         if (clone != NULL) ucal_close(clone);
         clone = NULL;
      }
   }
   os_unfair_lock_unlock(&_ucalLock);
   return clone;
}

- (NSTimeZone *)_snapshotTimeZone {
   os_unfair_lock_lock(&_ucalLock);
   NSTimeZone *tz = [_timeZone retain];
   os_unfair_lock_unlock(&_ucalLock);
   if (tz != nil) return [tz autorelease];
   return [NSTimeZone localTimeZone];
}

-copyWithZone:(NSZone *)zone {
   os_unfair_lock_lock(&_ucalLock);
   NSCalendar *result=NSCopyObject(self,0,zone);

   result->_identifier=[_identifier copy];
   result->_timeZone=[_timeZone copy];
   result->_locale=[_locale copy];
   result->_ucalLock=OS_UNFAIR_LOCK_INIT;
   result->_cachedUCal=NULL;
   result->_ucalDirty=YES;
   os_unfair_lock_unlock(&_ucalLock);

   return result;
}

+currentCalendar {
   return [[[self alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
}

+autoupdatingCurrentCalendar {
   return [[[self alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
}

-initWithCalendarIdentifier:(NSString *)identifier {
   self = [super init];
   if (!self) return nil;
   _identifier=[identifier copy];
   _timeZone=[[NSTimeZone defaultTimeZone] copy];
   _ucalLock=OS_UNFAIR_LOCK_INIT;
   _cachedUCal=NULL;
   _ucalDirty=YES;
   _customFirstWeekday=NO;
   _customMinDays=NO;
   if([identifier isEqualToString:NSGregorianCalendar]){
    _firstWeekday=1;
    _minimumDaysInFirstWeek=1;
   } else if([identifier isEqualToString:NSCalendarIdentifierISO8601]){
    _firstWeekday=2;
    _minimumDaysInFirstWeek=4;
   }
   return self;
}

-(void)dealloc {
   os_unfair_lock_lock(&_ucalLock);
   if (_cachedUCal != NULL) {
      ucal_close(_cachedUCal);
      _cachedUCal = NULL;
   }
   os_unfair_lock_unlock(&_ucalLock);
   [_identifier release];
   [_timeZone release];
   [_locale release];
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
   os_unfair_lock_lock(&_ucalLock);
   NSTimeZone *tz = [_timeZone retain];
   os_unfair_lock_unlock(&_ucalLock);
   return [tz autorelease];
}

-(NSLocale *)locale {
   os_unfair_lock_lock(&_ucalLock);
   NSLocale *loc = [_locale retain];
   os_unfair_lock_unlock(&_ucalLock);
   return [loc autorelease];
}

-(void)setFirstWeekday:(NSUInteger)weekday {
   os_unfair_lock_lock(&_ucalLock);
   _firstWeekday=weekday;
   _customFirstWeekday=YES;
   _ucalDirty=YES;
   os_unfair_lock_unlock(&_ucalLock);
}

-(void)setMinimumDaysInFirstWeek:(NSUInteger)days {
   os_unfair_lock_lock(&_ucalLock);
   _minimumDaysInFirstWeek=days;
   _customMinDays=YES;
   _ucalDirty=YES;
   os_unfair_lock_unlock(&_ucalLock);
}

-(void)setTimeZone:(NSTimeZone *)timeZone {
   os_unfair_lock_lock(&_ucalLock);
   timeZone=[timeZone retain];
   [_timeZone release];
   _timeZone=timeZone;
   _ucalDirty=YES;
   os_unfair_lock_unlock(&_ucalLock);
}

-(void)setLocale:(NSLocale *)locale {
   os_unfair_lock_lock(&_ucalLock);
   locale=[locale retain];
   [_locale release];
   _locale=locale;
   _ucalDirty=YES;
   os_unfair_lock_unlock(&_ucalLock);
}

/* Host probe (calprobe): Gregorian ranges. */
-(NSRange)minimumRangeOfUnit:(NSCalendarUnit)unit {
   switch (unit) {
      case NSCalendarUnitEra: return NSMakeRange(0,2);
      case NSCalendarUnitYear: return NSMakeRange(1,140742);
      case NSCalendarUnitMonth: return NSMakeRange(1,12);
      case NSCalendarUnitDay: return NSMakeRange(1,28);
      case NSCalendarUnitHour: return NSMakeRange(0,24);
      case NSCalendarUnitMinute: return NSMakeRange(0,60);
      case NSCalendarUnitSecond: return NSMakeRange(0,60);
      case NSCalendarUnitWeekOfYear: return NSMakeRange(1,52);
      case NSCalendarUnitWeekOfMonth: return NSMakeRange(1,4);
      case NSCalendarUnitWeekday: return NSMakeRange(1,7);
      case NSCalendarUnitQuarter: return NSMakeRange(1,4);
      case NSCalendarUnitWeekdayOrdinal: return NSMakeRange(1,4);
      case NSCalendarUnitNanosecond: return NSMakeRange(0,1000000000);
      default: return NSMakeRange(0,0);
   }
}

-(NSRange)maximumRangeOfUnit:(NSCalendarUnit)unit {
   switch (unit) {
      case NSCalendarUnitEra: return NSMakeRange(0,2);
      case NSCalendarUnitYear: return NSMakeRange(1,144683);
      case NSCalendarUnitMonth: return NSMakeRange(1,12);
      case NSCalendarUnitDay: return NSMakeRange(1,31);
      case NSCalendarUnitHour: return NSMakeRange(0,24);
      case NSCalendarUnitMinute: return NSMakeRange(0,60);
      case NSCalendarUnitSecond: return NSMakeRange(0,60);
      case NSCalendarUnitWeekOfYear: return NSMakeRange(1,53);
      case NSCalendarUnitWeekOfMonth: return NSMakeRange(1,6);
      case NSCalendarUnitWeekday: return NSMakeRange(1,7);
      case NSCalendarUnitQuarter: return NSMakeRange(1,4);
      case NSCalendarUnitWeekdayOrdinal: return NSMakeRange(1,5);
      case NSCalendarUnitNanosecond: return NSMakeRange(0,1000000000);
      default: return NSMakeRange(0,0);
   }
}

-(NSRange)rangeOfUnit:(NSCalendarUnit)unit inUnit:(NSCalendarUnit)inUnit forDate:(NSDate *)date {
   static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                        {31,29,31,30,31,30,31,31,30,31,30,31}};
   NSTimeInterval interval=[date timeIntervalSinceReferenceDate];
   interval=NSMoveIntervalFromGMTToTimeZone(interval,_timeZone ? _timeZone : [NSTimeZone localTimeZone]);
   NSInteger year=NSYearFromTimeInterval(interval);
   NSInteger month=NSMonthFromTimeInterval(interval);
   BOOL leap=(year%4==0 && year%100!=0)||year%400==0;
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitMonth)
    return NSMakeRange(1,monthDays[leap?1:0][month-1]);
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitYear)
    return NSMakeRange(1,leap?366:365);
   if(unit==NSCalendarUnitMonth && inUnit==NSCalendarUnitYear)
    return NSMakeRange(1,12);
   if(unit==NSCalendarUnitYear && inUnit==NSCalendarUnitEra)
    return NSMakeRange(1,144683);
   if(unit==NSCalendarUnitHour && inUnit==NSCalendarUnitDay)
    return NSMakeRange(0,24);
   if(unit==NSCalendarUnitMinute && inUnit==NSCalendarUnitHour)
    return NSMakeRange(0,60);
   if(unit==NSCalendarUnitSecond && inUnit==NSCalendarUnitMinute)
    return NSMakeRange(0,60);
   if(unit==NSCalendarUnitNanosecond && inUnit==NSCalendarUnitSecond)
    return NSMakeRange(0,1000000000);
   if(unit==NSWeekdayCalendarUnit || unit==NSCalendarUnitWeekday)
    return NSMakeRange(1,7);
   if(unit==NSCalendarUnitWeekOfYear && inUnit==NSCalendarUnitYear){
    if([_identifier isEqualToString:NSCalendarIdentifierISO8601]){
     NSUInteger ord = [self ordinalityOfUnit:unit inUnit:inUnit forDate:date];
     return NSMakeRange(ord == 0 ? 0 : 1, 53);
    }
    return NSMakeRange(1,53);
   }
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitWeekOfMonth){
    NSInteger day=NSDayOfMonthFromTimeInterval(interval);
    NSInteger weekday=NSWeekdayFromTimeInterval(interval)+1;
    NSInteger firstWeekday=_firstWeekday ? _firstWeekday : 1;
    NSInteger start=day-((weekday-firstWeekday+7)%7);
    NSInteger end=start+6, last=monthDays[leap?1:0][month-1];
    if(start<1) start=1;
    if(end>last) end=last;
    return NSMakeRange(start,end-start+1);
   }
   if(unit==NSCalendarUnitWeekOfYear && inUnit==NSCalendarUnitMonth){
    NSInteger last=monthDays[leap?1:0][month-1];
    NSDateComponents *dc=[[[NSDateComponents alloc] init] autorelease];
    [dc setYear:year]; [dc setMonth:month]; [dc setDay:1];
    NSInteger firstWeek=[[self components:NSCalendarUnitWeekOfYear fromDate:[self dateFromComponents:dc]] weekOfYear];
    [dc setDay:last];
    NSInteger lastWeek=[[self components:NSCalendarUnitWeekOfYear fromDate:[self dateFromComponents:dc]] weekOfYear];
    if(lastWeek < firstWeek) lastWeek=53;
    return NSMakeRange(firstWeek, lastWeek-firstWeek+1);
   }
   if(unit==NSCalendarUnitDay && inUnit==NSCalendarUnitWeekOfYear){
    return NSMakeRange(NSIntegerMax,NSIntegerMax);
   }

   /* Fallback via cloned ICU UCalendar (lock-free during ICU ops) */
   UCalendarDateFields field = EdenUnitToUCalField(unit);
   if (field != UCAL_FIELD_COUNT && date != nil) {
      NSRange out = NSMakeRange(NSNotFound, NSNotFound);
      UCalendar *cal = [self _clonedUCalendar];
      if (cal != NULL) {
         UErrorCode status = U_ZERO_ERROR;
         ucal_setMillis(cal, (UDate)(([date timeIntervalSinceReferenceDate] + 978307200.0) * 1000.0), &status);
         if (U_SUCCESS(status)) {
            int32_t minV = ucal_getLimit(cal, field, UCAL_ACTUAL_MINIMUM, &status);
            int32_t maxV = ucal_getLimit(cal, field, UCAL_ACTUAL_MAXIMUM, &status);
            if (U_SUCCESS(status) && maxV >= minV) {
               if (field == UCAL_MONTH) { minV += 1; maxV += 1; }
               out = NSMakeRange((NSUInteger)minV, (NSUInteger)(maxV - minV + 1));
            }
         }
         ucal_close(cal);
      }
      return out;
   }
   return NSMakeRange(NSNotFound, NSNotFound);
}

-(NSUInteger)ordinalityOfUnit:(NSCalendarUnit)unit inUnit:(NSCalendarUnit)inUnit forDate:(NSDate *)date {
   NSUInteger flags = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth |
      NSCalendarUnitDay | NSCalendarUnitWeekOfMonth | NSCalendarUnitWeekOfYear |
      NSCalendarUnitWeekday | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond;
   NSDateComponents *c = [self components:flags fromDate:date];
   NSInteger firstWeekday = _firstWeekday ? _firstWeekday : 1;
   if (unit == NSCalendarUnitDay && inUnit == NSCalendarUnitMonth)
      return (NSUInteger)[c day];
   if (unit == NSCalendarUnitDay && inUnit == NSCalendarUnitYear) {
      NSInteger ord = [c day];
      NSInteger mi;
      for (mi = 1; mi < [c month]; mi++) ord += EdenCalDaysInMonth([c year], mi);
      return (NSUInteger)ord;
   }
   if (unit == NSCalendarUnitDay && (inUnit == NSCalendarUnitWeekOfYear || inUnit == NSCalendarUnitWeekOfMonth))
      return (NSUInteger)((( [c weekday] - firstWeekday + 7) % 7) + 1);
   if (unit == NSCalendarUnitWeekOfMonth && inUnit == NSCalendarUnitMonth)
      return (NSUInteger)[c weekOfMonth];
   if (unit == NSCalendarUnitWeekOfYear && inUnit == NSCalendarUnitYear) {
      if ([_identifier isEqualToString:NSCalendarIdentifierISO8601]) {
         NSInteger z = EdenDaysFromCivil([c year], (unsigned)[c month], (unsigned)[c day]);
         NSInteger fw = _firstWeekday ? _firstWeekday : 2;
         NSInteger minDays = _minimumDaysInFirstWeek ? _minimumDaysInFirstWeek : 4;
         NSInteger wd = EdenWeekdayFromDays(z);
         NSInteger monday = z - ((wd - fw + 7) % 7);
         NSInteger week1 = EdenWeek1Start([c year], fw, minDays);
         NSInteger ord = (monday - week1) / 7 + 1;
         return ord < 0 ? 0 : (NSUInteger)ord;
      }
      return (NSUInteger)[c weekOfYear];
   }
   if (unit == NSCalendarUnitWeekday && inUnit == NSCalendarUnitWeekOfYear)
      return (NSUInteger)((( [c weekday] - firstWeekday + 7) % 7) + 1);
   if (unit == NSCalendarUnitMonth && inUnit == NSCalendarUnitYear)
      return (NSUInteger)[c month];
   if (unit == NSCalendarUnitHour && inUnit == NSCalendarUnitDay)
      return (NSUInteger)([c hour] + 1);
   return 0;
}

-(NSDateComponents *)components:(NSUInteger)flags fromDate:(NSDate *)date {
   NSDateComponents *result=[[[NSDateComponents alloc] init] autorelease];
   if (date == nil) return result;
   NSTimeInterval interval=[date timeIntervalSinceReferenceDate];
   NSTimeInterval tzInterval=NSMoveIntervalFromGMTToTimeZone(interval,[self _snapshotTimeZone]);

   if(flags&NSEraCalendarUnit)
    [result setEra:NSYearFromTimeInterval(tzInterval) >= 1 ? 1 : 0];
   if(flags&NSYearCalendarUnit)
    [result setYear:NSYearFromTimeInterval(tzInterval)];
   if(flags&NSMonthCalendarUnit)
    [result setMonth:NSMonthFromTimeInterval(tzInterval)];
   if(flags&NSDayCalendarUnit)
    [result setDay:NSDayOfMonthFromTimeInterval(tzInterval)];
   if(flags&NSHourCalendarUnit)
    [result setHour:NS24HourFromTimeInterval(tzInterval)];
   if(flags&NSMinuteCalendarUnit)
    [result setMinute:NSMinuteFromTimeInterval(tzInterval)];
   if(flags&NSSecondCalendarUnit)
    [result setSecond:NSSecondFromTimeInterval(tzInterval)];
   if(flags&NSCalendarUnitNanosecond){
    NSTimeInterval frac=interval-floor(interval);
    NSInteger ns=(NSInteger)llround(frac*1000000000.0);
    if(ns>=1000000000 || ns<0)
     ns=0;
    [result setNanosecond:ns];
   }

   BOOL needsICUWeek = (flags & (NSWeekCalendarUnit | NSCalendarUnitWeekOfYear | NSCalendarUnitYearForWeekOfYear)) != 0;
   BOOL needsICUNonGreg = ([_identifier isEqualToString:@"japanese"] ||
                           [_identifier isEqualToString:@"hebrew"] ||
                           [_identifier isEqualToString:@"chinese"] ||
                           [_identifier isEqualToString:@"islamic"] ||
                           [_identifier isEqualToString:@"islamic-civil"] ||
                           [_identifier isEqualToString:@"islamic-umalqura"]);

   if (needsICUWeek || needsICUNonGreg) {
      UCalendar *cal = [self _clonedUCalendar];
      if (cal != NULL) {
         UErrorCode status = U_ZERO_ERROR;
         ucal_setMillis(cal, (UDate)((interval + 978307200.0) * 1000.0), &status);
         if (U_SUCCESS(status)) {
            if (needsICUWeek) {
               int32_t woy = ucal_get(cal, UCAL_WEEK_OF_YEAR, &status);
               int32_t ywoy = ucal_get(cal, UCAL_YEAR_WOY, &status);
               if (U_SUCCESS(status)) {
                  if ((flags & NSCalendarUnitWeekOfYear) || (flags & NSWeekCalendarUnit))
                     [result setWeekOfYear:woy];
                  if (flags & NSCalendarUnitYearForWeekOfYear)
                     [result setYearForWeekOfYear:ywoy];
               }
            }
            if (needsICUNonGreg) {
               if (flags & NSCalendarUnitEra)
                  [result setEra:ucal_get(cal, UCAL_ERA, &status)];
               if (flags & NSCalendarUnitYear)
                  [result setYear:ucal_get(cal, UCAL_YEAR, &status)];
               if (flags & NSCalendarUnitMonth) {
                  [result setMonth:ucal_get(cal, UCAL_MONTH, &status) + 1];
                  UErrorCode ls = U_ZERO_ERROR;
                  int32_t lm = ucal_get(cal, UCAL_IS_LEAP_MONTH, &ls);
                  if (U_SUCCESS(ls))
                     [result setLeapMonth:(lm != 0)];
               }
               if (flags & NSCalendarUnitDay)
                  [result setDay:ucal_get(cal, UCAL_DATE, &status)];
            }
         }
         ucal_close(cal);
      }
   }

   if(flags&NSWeekdayCalendarUnit)
    [result setWeekday:NSWeekdayFromTimeInterval(tzInterval)+1];
   if(flags&NSCalendarUnitQuarter)
    [result setQuarter:(NSMonthFromTimeInterval(tzInterval)-1)/3+1];
   if(flags&NSWeekdayOrdinalCalendarUnit)
    [result setWeekdayOrdinal:(NSDayOfMonthFromTimeInterval(tzInterval)-1)/7+1];
   if(flags&NSCalendarUnitWeekOfMonth) {
    NSInteger day = NSDayOfMonthFromTimeInterval(tzInterval);
    NSInteger weekday = NSWeekdayFromTimeInterval(tzInterval) + 1;
    NSInteger firstOfMonthWeekday = weekday - ((day - 1) % 7);
    while (firstOfMonthWeekday < 1) firstOfMonthWeekday += 7;
    while (firstOfMonthWeekday > 7) firstOfMonthWeekday -= 7;
    NSInteger firstWeekday = _firstWeekday ? _firstWeekday : 1;
    NSInteger offset = (firstOfMonthWeekday - firstWeekday + 7) % 7;
    [result setWeekOfMonth:(day - 1 + offset) / 7 + 1];
   }
   if(flags&NSCalendarUnitDayOfYear) {
    static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                         {31,29,31,30,31,30,31,31,30,31,30,31}};
    NSInteger year = NSYearFromTimeInterval(tzInterval);
    NSInteger month = NSMonthFromTimeInterval(tzInterval);
    NSInteger day = NSDayOfMonthFromTimeInterval(tzInterval);
    BOOL leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    NSInteger ordinal = day;
    NSInteger mi;
    for (mi = 1; mi < month; mi++) ordinal += monthDays[leap ? 1 : 0][mi - 1];
    [result setDayOfYear:ordinal];
   }

   return result;
}

-(NSDate *)_edenAddUnit:(NSCalendarUnit)unit value:(NSInteger)value toDate:(NSDate *)date {
   NSDateComponents *c = [[[NSDateComponents alloc] init] autorelease];
   switch (unit) {
      case NSCalendarUnitYear: [c setYear:value]; break;
      case NSCalendarUnitMonth: [c setMonth:value]; break;
      case NSCalendarUnitDay: [c setDay:value]; break;
      case NSCalendarUnitHour: [c setHour:value]; break;
      case NSCalendarUnitMinute: [c setMinute:value]; break;
      case NSCalendarUnitSecond: [c setSecond:value]; break;
      case NSCalendarUnitNanosecond: [c setNanosecond:value]; break;
      default: break;
   }
   return [self dateByAddingComponents:c toDate:date options:0];
}

-(NSDateComponents *)components:(NSUInteger)flags fromDate:(NSDate *)fromDate toDate:(NSDate *)toDate options:(NSUInteger)options {
   NSDateComponents *result = [[[NSDateComponents alloc] init] autorelease];
   if (fromDate == nil || toDate == nil) return result;
   NSInteger sign = ([toDate compare:fromDate] == NSOrderedAscending) ? -1 : 1;
   NSDate *cur = fromDate;
   NSCalendarUnit units[6] = {NSCalendarUnitYear, NSCalendarUnitMonth, NSCalendarUnitDay,
                             NSCalendarUnitHour, NSCalendarUnitMinute, NSCalendarUnitSecond};
   NSUInteger unitFlags[6] = {NSCalendarUnitYear, NSCalendarUnitMonth, NSCalendarUnitDay,
                              NSCalendarUnitHour, NSCalendarUnitMinute, NSCalendarUnitSecond};
   int ui;
   for (ui = 0; ui < 6; ui++) {
      if (!(flags & unitFlags[ui])) continue;
      NSCalendarUnit unit = units[ui];
      NSDateComponents *cc = [self components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                                            NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond fromDate:cur];
      NSDateComponents *tc = [self components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                                            NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond fromDate:toDate];
      NSInteger est = 0;
      NSTimeInterval diff = [toDate timeIntervalSinceDate:cur];
      switch (unit) {
         case NSCalendarUnitYear: est = [tc year] - [cc year]; break;
         case NSCalendarUnitMonth:
            est = (flags & NSCalendarUnitYear) ? ([tc month] - [cc month])
                    : ([tc year] * 12 + [tc month]) - ([cc year] * 12 + [cc month]);
            break;
         case NSCalendarUnitDay: est = (NSInteger)(diff / 86400.0); break;
         case NSCalendarUnitHour: est = (NSInteger)(diff / 3600.0); break;
         case NSCalendarUnitMinute: est = (NSInteger)(diff / 60.0); break;
         default: est = (NSInteger)diff; break;
      }
      NSInteger count = est;
      NSDate *cand;
      int guard = 0;
      while (guard++ < 10000) {
         cand = [self _edenAddUnit:unit value:count toDate:cur];
         BOOL over = (sign > 0) ? ([cand compare:toDate] == NSOrderedDescending)
                                : ([cand compare:toDate] == NSOrderedAscending);
         if (!over) break;
         count -= sign;
      }
      guard = 0;
      while (guard++ < 10000) {
         cand = [self _edenAddUnit:unit value:count + sign toDate:cur];
         BOOL over = (sign > 0) ? ([cand compare:toDate] == NSOrderedDescending)
                                : ([cand compare:toDate] == NSOrderedAscending);
         if (over) break;
         count += sign;
      }
      switch (unit) {
         case NSCalendarUnitYear: [result setYear:count]; break;
         case NSCalendarUnitMonth: [result setMonth:count]; break;
         case NSCalendarUnitDay: [result setDay:count]; break;
         case NSCalendarUnitHour: [result setHour:count]; break;
         case NSCalendarUnitMinute: [result setMinute:count]; break;
         case NSCalendarUnitSecond: [result setSecond:count]; break;
         default: break;
      }
      cur = [self _edenAddUnit:unit value:count toDate:cur];
   }
   return result;
}

-(NSDate *)dateByAddingComponents:(NSDateComponents *)components toDate:(NSDate *)date options:(NSUInteger)options {
   if (date == nil) return nil;
   if (components == nil) return date;

   UCalendar *cal = [self _clonedUCalendar];
   if (cal != NULL) {
      UErrorCode status = U_ZERO_ERROR;
      NSTimeInterval baseSec = [date timeIntervalSinceReferenceDate];
      NSTimeInterval wholeSec = floor(baseSec);
      NSTimeInterval fracSec = baseSec - wholeSec;
      ucal_setMillis(cal, (UDate)((wholeSec + 978307200.0) * 1000.0), &status);
      BOOL wrap = (options & NSCalendarWrapComponents) != 0;
      NSInteger v;
#define EDEN_UCAL_APPLY(field, val) do { \
   if (U_SUCCESS(status) && (val) != 0) { \
      if (wrap) ucal_roll(cal, (field), (int32_t)(val), &status); \
      else ucal_add(cal, (field), (int32_t)(val), &status); \
   } \
} while (0)
      if ((v = [components era]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_ERA, v);
      if ((v = [components year]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_YEAR, v);
      if ((v = [components quarter]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_MONTH, v * 3);
      if ((v = [components month]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_MONTH, v);
      if ((v = [components weekOfYear]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_DATE, v * 7);
      if ((v = [components weekOfMonth]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_DATE, v * 7);
      if ((v = [components day]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_DATE, v);
      if ((v = [components hour]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_HOUR_OF_DAY, v);
      if ((v = [components minute]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_MINUTE, v);
      if ((v = [components second]) != NSUndefinedDateComponent) EDEN_UCAL_APPLY(UCAL_SECOND, v);
#undef EDEN_UCAL_APPLY
      UDate outMs = U_SUCCESS(status) ? ucal_getMillis(cal, &status) : 0.0;
      ucal_close(cal);
      if (U_SUCCESS(status)) {
         NSTimeInterval extraNs = 0.0;
         if ((v = [components nanosecond]) != NSUndefinedDateComponent)
            extraNs = (double)v / 1000000000.0;
         return [NSDate dateWithTimeIntervalSinceReferenceDate:(outMs / 1000.0 - 978307200.0) + fracSec + extraNs];
      }
   }

   NSUInteger units=NSYearCalendarUnit|NSMonthCalendarUnit|NSDayCalendarUnit|
       NSHourCalendarUnit|NSMinuteCalendarUnit|NSSecondCalendarUnit|NSCalendarUnitNanosecond;
   NSDateComponents *base=[self components:units fromDate:date];
   NSDateComponents *sum=[[[NSDateComponents alloc] init] autorelease];
   NSInteger c;
   NSInteger dayDelta = 0;
#define A8ADD(field, setter) do { c=[components field]; \
    [sum setter c==NSUndefinedDateComponent ? [base field] : [base field]+c]; } while(0)
   A8ADD(year, setYear:);
   A8ADD(month, setMonth:);
   c=[components day];
   if (c != NSUndefinedDateComponent) dayDelta += c;
   [sum setDay:[base day]];
   A8ADD(hour, setHour:);
   A8ADD(minute, setMinute:);
   A8ADD(second, setSecond:);
   A8ADD(nanosecond, setNanosecond:);
#undef A8ADD
   if (dayDelta != 0) [sum setDay:[sum day] + dayDelta];
   return [self dateFromComponents:sum];
}

-(NSDate *)dateByAddingUnit:(NSCalendarUnit)unit value:(NSInteger)value toDate:(NSDate *)date options:(NSUInteger)opts {
   if (date == nil) return nil;
   if (unit == NSCalendarUnitNanosecond) {
      return [date dateByAddingTimeInterval:(double)value / 1000000000.0];
   }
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
   if (components == nil) return nil;
   BOOL icuCal = NO;
   if ([_identifier isEqualToString:@"hebrew"] || [_identifier isEqualToString:@"chinese"] ||
       [_identifier isEqualToString:@"islamic"] || [_identifier isEqualToString:@"islamic-civil"] ||
       [_identifier isEqualToString:@"islamic-umalqura"])
      icuCal = [components year] != NSUndefinedDateComponent;
   else if ([_identifier isEqualToString:@"japanese"])
      icuCal = ([components era] != NSUndefinedDateComponent &&
                [components year] != NSUndefinedDateComponent);
   if (icuCal) {
      NSDate *icuDate = nil;
      UCalendar *cal = [self _clonedUCalendar];
      if (cal != NULL) {
         UErrorCode status = U_ZERO_ERROR;
         ucal_clear(cal);
         if ([_identifier isEqualToString:@"japanese"]) {
            ucal_set(cal, UCAL_ERA, (int32_t)[components era]);
            ucal_set(cal, UCAL_YEAR, (int32_t)[components year]);
         } else {
            ucal_set(cal, UCAL_YEAR, (int32_t)[components year]);
            if ([components month] != NSUndefinedDateComponent)
               ucal_set(cal, UCAL_MONTH, (int32_t)([components month] - 1));
            if ([components isLeapMonth])
               ucal_set(cal, UCAL_IS_LEAP_MONTH, 1);
            if ([components day] != NSUndefinedDateComponent)
               ucal_set(cal, UCAL_DATE, (int32_t)[components day]);
         }
         if ([components hour] != NSUndefinedDateComponent)
            ucal_set(cal, UCAL_HOUR_OF_DAY, (int32_t)[components hour]);
         if ([components minute] != NSUndefinedDateComponent)
            ucal_set(cal, UCAL_MINUTE, (int32_t)[components minute]);
         if ([components second] != NSUndefinedDateComponent)
            ucal_set(cal, UCAL_SECOND, (int32_t)[components second]);
         UDate ms = ucal_getMillis(cal, &status);
         ucal_close(cal);
         if (U_SUCCESS(status)) {
            NSTimeInterval extraNs = 0.0;
            if ([components nanosecond] != NSUndefinedDateComponent)
               extraNs = (double)[components nanosecond] / 1000000000.0;
            icuDate = [NSDate dateWithTimeIntervalSinceReferenceDate:(ms / 1000.0 - 978307200.0) + extraNs];
         }
      }
      if (icuDate != nil) return icuDate;
   }
   NSInteger year=1;
   NSInteger month=1;
   NSInteger day=1;
   NSInteger hour=0;
   NSInteger minute=0;
   NSInteger second=0;
   NSInteger nanoseconds=0;
   NSInteger check;
   BOOL weekBased = NO;

   NSInteger yfw = [components yearForWeekOfYear];
   NSInteger woy = [components weekOfYear];
   if (yfw != NSUndefinedDateComponent && woy != NSUndefinedDateComponent) {
      NSInteger fw = _firstWeekday ? _firstWeekday : ([_identifier isEqualToString:NSCalendarIdentifierISO8601] ? 2 : 1);
      NSInteger minDays = _minimumDaysInFirstWeek ? _minimumDaysInFirstWeek : ([_identifier isEqualToString:NSCalendarIdentifierISO8601] ? 4 : 1);
      NSInteger week1 = EdenWeek1Start(yfw, fw, minDays);
      NSInteger wd = [components weekday];
      NSInteger offset = (wd == NSUndefinedDateComponent) ? 0 : ((wd - fw + 7) % 7);
      NSInteger days = week1 + (woy - 1) * 7 + offset;
      unsigned um, ud;
      EdenCivilFromDays(days, &year, &um, &ud);
      month = (NSInteger)um;
      day = (NSInteger)ud;
      weekBased = YES;
   }

   if (!weekBased) {
      if((check=[components year])!=NSUndefinedDateComponent)
       year=check;
      if((check=[components month])!=NSUndefinedDateComponent)
       month=check;
      if((check=[components day])!=NSUndefinedDateComponent)
       day=check;
      if((check=[components dayOfYear])!=NSUndefinedDateComponent) {
       static const int monthDays[2][12] = {{31,28,31,30,31,30,31,31,30,31,30,31},
                                            {31,29,31,30,31,30,31,31,30,31,30,31}};
       BOOL leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
       NSInteger doy = check, mi = 0;
       while (mi < 12 && doy > monthDays[leap ? 1 : 0][mi]) {
          doy -= monthDays[leap ? 1 : 0][mi];
          mi++;
       }
       month = mi + 1;
       day = doy;
      }
      if((check=[components weekOfMonth])!=NSUndefinedDateComponent &&
         [components weekday]!=NSUndefinedDateComponent &&
         [components day]==NSUndefinedDateComponent) {
       NSInteger fw=_firstWeekday ? _firstWeekday : 1;
       NSInteger baseMonth=(month>=1 && month<=12)?month:1;
       NSInteger wdFirst=EdenWeekdayFromDays(EdenDaysFromCivil(year,(unsigned)baseMonth,1));
       NSInteger weekStart=1-((wdFirst-fw+7)%7);
       day=weekStart+(check-1)*7+(([components weekday]-fw+7)%7);
      }
   }
   if((check=[components hour])!=NSUndefinedDateComponent)
    hour=check;
   if((check=[components minute])!=NSUndefinedDateComponent)
    minute=check;
   if((check=[components second])!=NSUndefinedDateComponent)
    second=check;
   if((check=[components nanosecond])!=NSUndefinedDateComponent)
    nanoseconds=check;

   id compTZ = [components timeZone];
   UCalendar *cal = [self _clonedUCalendar];
   if (cal != NULL) {
      UErrorCode status = U_ZERO_ERROR;
      if (compTZ != nil) {
         NSString *tzName = [(NSTimeZone *)compTZ name];
         if ([tzName length] > 0) {
            UChar tzid[128];
            int32_t tzlen = 0;
            u_strFromUTF8(tzid, 128, &tzlen, [tzName UTF8String], -1, &status);
            if (U_SUCCESS(status))
               ucal_setTimeZone(cal, tzid, tzlen, &status);
         }
      }
      if (U_SUCCESS(status)) {
         ucal_clear(cal);
         ucal_set(cal, UCAL_EXTENDED_YEAR, (int32_t)year);
         ucal_set(cal, UCAL_MONTH, (int32_t)(month - 1));
         ucal_set(cal, UCAL_DATE, (int32_t)day);
         ucal_set(cal, UCAL_HOUR_OF_DAY, (int32_t)hour);
         ucal_set(cal, UCAL_MINUTE, (int32_t)minute);
         ucal_set(cal, UCAL_SECOND, (int32_t)second);
         ucal_set(cal, UCAL_MILLISECOND, 0);
         UDate ms = ucal_getMillis(cal, &status);
         ucal_close(cal);
         if (U_SUCCESS(status)) {
            NSTimeInterval outSec = (ms / 1000.0 - 978307200.0);
            if (nanoseconds != 0) outSec += (double)nanoseconds / 1000000000.0;
            return [NSDate dateWithTimeIntervalSinceReferenceDate:outSec];
         }
      } else {
         ucal_close(cal);
      }
   }

   NSTimeInterval interval=NSTimeIntervalWithComponents(year,month,day,hour,minute,second,0);
   if (nanoseconds != 0) {
      interval += (double)nanoseconds / 1000000000.0;
   }

   NSTimeZone *tz = compTZ ? (NSTimeZone *)compTZ : [self _snapshotTimeZone];
   interval=NSMoveIntervalFromTimeZoneToGMT(interval,tz);

   return [NSDate dateWithTimeIntervalSinceReferenceDate:interval];
}

-(NSDate *)startOfDayForDate:(NSDate *)date {
   NSDateComponents *c = [self components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay fromDate:date];
   NSDateComponents *sod = [[[NSDateComponents alloc] init] autorelease];
   [sod setYear:[c year]];
   [sod setMonth:[c month]];
   [sod setDay:[c day]];
   return [self dateFromComponents:sod];
}

-(BOOL)rangeOfUnit:(NSCalendarUnit)unit startDate:(NSDate **)startDatep interval:(NSTimeInterval *)intervalp forDate:(NSDate *)date {
   NSDate *start=nil;

   switch(unit){
    case NSCalendarUnitSecond:
    case NSCalendarUnitMinute:
    case NSCalendarUnitHour: {
     NSDateComponents *c=[self components:NSCalendarUnitEra|NSCalendarUnitYear|NSCalendarUnitMonth|NSCalendarUnitDay|
                                          NSCalendarUnitHour|NSCalendarUnitMinute|NSCalendarUnitSecond fromDate:date];
     if(unit==NSCalendarUnitSecond)
      [c setNanosecond:0];
     else {
      [c setSecond:0];
      if(unit==NSCalendarUnitHour)
       [c setMinute:0];
     }
     start=[self dateFromComponents:c];
     break;
    }
    case NSCalendarUnitDay:
     start=[self startOfDayForDate:date];
     break;
    case NSCalendarUnitWeekOfYear:
    case NSCalendarUnitWeekOfMonth: {
     NSDateComponents *c=[self components:NSCalendarUnitYear|NSCalendarUnitMonth|NSCalendarUnitDay|NSCalendarUnitWeekday fromDate:date];
     NSInteger firstWeekday=_firstWeekday ? _firstWeekday : 1;
     NSInteger back=([c weekday]-firstWeekday+7)%7;
     NSDateComponents *d=[[[NSDateComponents alloc] init] autorelease];
     [d setYear:[c year]]; [d setMonth:[c month]]; [d setDay:[c day]-back];
     start=[self startOfDayForDate:[self dateFromComponents:d]];
     break;
    }
    case NSCalendarUnitMonth:
    case NSCalendarUnitYear:
    case NSCalendarUnitEra: {
     NSDateComponents *c=[self components:NSCalendarUnitEra|NSCalendarUnitYear|NSCalendarUnitMonth fromDate:date];
     NSDateComponents *d=[[[NSDateComponents alloc] init] autorelease];
     [d setEra:[c era]];
     [d setMonth:1]; [d setDay:1];
     if(unit!=NSCalendarUnitEra)
      [d setYear:[c year]];
     if(unit==NSCalendarUnitMonth)
      [d setMonth:[c month]];
     start=[self dateFromComponents:d];
     break;
    }
    default:
     return NO;
   }
   if(start==nil)
    return NO;
   NSDate *next=[self dateByAddingUnit:unit value:1 toDate:start options:0];
   if(next==nil)
    return NO;
   if(startDatep!=NULL)
    *startDatep=start;
   if(intervalp!=NULL)
    *intervalp=[next timeIntervalSinceDate:start];
   return YES;
}

-(NSDate *)dateBySettingUnit:(NSCalendarUnit)unit value:(NSInteger)value ofDate:(NSDate *)date options:(NSUInteger)options {
   NSDateComponents *c = [self components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                                        NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond fromDate:date];
   switch (unit) {
      case NSCalendarUnitYear: [c setYear:value]; break;
      case NSCalendarUnitMonth: [c setMonth:value]; break;
      case NSCalendarUnitDay: [c setDay:value]; break;
      case NSCalendarUnitHour: [c setHour:value]; break;
      case NSCalendarUnitMinute: [c setMinute:value]; break;
      case NSCalendarUnitSecond: [c setSecond:value]; break;
      case NSCalendarUnitQuarter: [c setMonth:(value - 1) * 3 + 1]; break;
      case NSCalendarUnitEra: [c setEra:value]; break;
      default: break;
   }
   return [self dateFromComponents:c];
}

-(BOOL)isDate:(NSDate *)date1 inSameDayAsDate:(NSDate *)date2 {
   return [self isDate:date1 equalToDate:date2 toUnitGranularity:NSCalendarUnitDay];
}

-(BOOL)isDateInToday:(NSDate *)date {
   if (date == nil) return NO;
   return [self isDate:date inSameDayAsDate:[NSDate date]];
}

-(BOOL)isDateInYesterday:(NSDate *)date {
   if (date == nil) return NO;
   NSDate *yesterday = [self dateByAddingUnit:NSCalendarUnitDay value:-1 toDate:[NSDate date] options:0];
   return [self isDate:date inSameDayAsDate:yesterday];
}

-(BOOL)isDateInTomorrow:(NSDate *)date {
   if (date == nil) return NO;
   NSDate *tomorrow = [self dateByAddingUnit:NSCalendarUnitDay value:1 toDate:[NSDate date] options:0];
   return [self isDate:date inSameDayAsDate:tomorrow];
}

-(BOOL)isDate:(NSDate *)date1 equalToDate:(NSDate *)date2 toUnitGranularity:(NSCalendarUnit)unit {
   NSUInteger flags = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                      NSCalendarUnitQuarter | NSCalendarUnitWeekOfYear | NSCalendarUnitHour |
                      NSCalendarUnitMinute | NSCalendarUnitSecond;
   NSDateComponents *a = [self components:flags fromDate:date1];
   NSDateComponents *b = [self components:flags fromDate:date2];
   switch (unit) {
      case NSCalendarUnitEra: return [a era] == [b era];
      case NSCalendarUnitYear: return [a era] == [b era] && [a year] == [b year];
      case NSCalendarUnitQuarter: return [a year] == [b year] && [a quarter] == [b quarter];
      case NSCalendarUnitMonth: return [a year] == [b year] && [a month] == [b month];
      case NSCalendarUnitWeekOfYear: return [a year] == [b year] && [a weekOfYear] == [b weekOfYear];
      case NSCalendarUnitDay: return [a year] == [b year] && [a month] == [b month] && [a day] == [b day];
      case NSCalendarUnitHour: return [a year] == [b year] && [a month] == [b month] && [a day] == [b day] && [a hour] == [b hour];
      case NSCalendarUnitMinute: return [a year] == [b year] && [a month] == [b month] && [a day] == [b day] && [a hour] == [b hour] && [a minute] == [b minute];
      case NSCalendarUnitSecond: return [a year] == [b year] && [a month] == [b month] && [a day] == [b day] && [a hour] == [b hour] && [a minute] == [b minute] && [a second] == [b second];
      default: return [a year] == [b year] && [a month] == [b month] && [a day] == [b day];
   }
}

-(NSComparisonResult)compareDate:(NSDate *)date1 toDate:(NSDate *)date2 toUnitGranularity:(NSCalendarUnit)unit {
   NSUInteger flags = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                      NSCalendarUnitQuarter | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond;
   NSDateComponents *a = [self components:flags fromDate:date1];
   NSDateComponents *b = [self components:flags fromDate:date2];
   NSInteger fa[6] = {[a year], [a month], [a day], [a hour], [a minute], [a second]};
   NSInteger fb[6] = {[b year], [b month], [b day], [b hour], [b minute], [b second]};
   int keep;
   switch (unit) {
      case NSCalendarUnitYear: keep = 1; break;
      case NSCalendarUnitQuarter:
      case NSCalendarUnitMonth: keep = 2; break;
      case NSCalendarUnitDay: keep = 3; break;
      case NSCalendarUnitHour: keep = 4; break;
      case NSCalendarUnitMinute: keep = 5; break;
      default: keep = 6; break;
   }
   if (unit == NSCalendarUnitQuarter) {
      fa[1] = (fa[1] - 1) / 3 * 3 + 1;
      fb[1] = (fb[1] - 1) / 3 * 3 + 1;
   }
   for (int i = keep; i < 6; i++) {
      fa[i] = (i == 1 || i == 2) ? 1 : 0;
      fb[i] = (i == 1 || i == 2) ? 1 : 0;
   }
   NSDateComponents *ta = [[[NSDateComponents alloc] init] autorelease];
   NSDateComponents *tb = [[[NSDateComponents alloc] init] autorelease];
   [ta setYear:fa[0]]; [ta setMonth:fa[1]]; [ta setDay:fa[2]];
   [ta setHour:fa[3]]; [ta setMinute:fa[4]]; [ta setSecond:fa[5]];
   [tb setYear:fb[0]]; [tb setMonth:fb[1]]; [tb setDay:fb[2]];
   [tb setHour:fb[3]]; [tb setMinute:fb[4]]; [tb setSecond:fb[5]];
   return [[self dateFromComponents:ta] compare:[self dateFromComponents:tb]];
}

-(BOOL)isDateInWeekend:(NSDate *)date {
   if (date == nil) return NO;
   BOOL result = NO;
   BOOL usedICU = NO;
   UCalendar *cal = [self _clonedUCalendar];
   if (cal != NULL) {
      UErrorCode status = U_ZERO_ERROR;
      ucal_setMillis(cal, (UDate)(([date timeIntervalSinceReferenceDate] + 978307200.0) * 1000.0), &status);
      if (U_SUCCESS(status)) {
         int32_t wd = ucal_get(cal, UCAL_DAY_OF_WEEK, &status);
         if (U_SUCCESS(status)) {
            UCalendarWeekdayType wtype = ucal_getDayOfWeekType(cal, (UCalendarDaysOfWeek)wd, &status);
            if (U_SUCCESS(status)) {
               usedICU = YES;
               if (wtype == UCAL_WEEKEND) {
                  result = YES;
               } else if (wtype == UCAL_WEEKEND_ONSET || wtype == UCAL_WEEKEND_CEASE) {
                  int32_t trans = ucal_getWeekendTransition(cal, (UCalendarDaysOfWeek)wd, &status);
                  int32_t msInDay = ucal_get(cal, UCAL_MILLISECONDS_IN_DAY, &status);
                  if (U_SUCCESS(status)) {
                     result = (wtype == UCAL_WEEKEND_ONSET) ? (msInDay >= trans) : (msInDay < trans);
                  }
               }
            }
         }
      }
      ucal_close(cal);
   }
   if (usedICU) return result;

   NSDateComponents *c = [self components:NSCalendarUnitWeekday fromDate:date];
   return [c weekday] == 1 || [c weekday] == 7;
}

-(NSDate *)_edenNextDateAfter:(NSDate *)date matchingComponents:(NSDateComponents *)match {
   if (date == nil || match == nil) return nil;
   BOOL hasH = ([match hour] != NSUndefinedDateComponent);
   BOOL hasM = ([match minute] != NSUndefinedDateComponent);
   BOOL hasS = ([match second] != NSUndefinedDateComponent);
   BOOL hasDateFilter = ([match era] != NSUndefinedDateComponent ||
                         [match year] != NSUndefinedDateComponent ||
                         [match quarter] != NSUndefinedDateComponent ||
                         [match month] != NSUndefinedDateComponent ||
                         [match day] != NSUndefinedDateComponent ||
                         [match weekday] != NSUndefinedDateComponent ||
                         [match weekOfYear] != NSUndefinedDateComponent ||
                         [match weekOfMonth] != NSUndefinedDateComponent);

   /* Fast path when hour/minute/second are fixed: jump day-by-day */
   if (hasH && (hasM || !hasS)) {
      NSInteger targetH = [match hour];
      NSInteger targetM = hasM ? [match minute] : 0;
      NSInteger targetS = hasS ? [match second] : 0;
      NSDateComponents *base = [self components:(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay) fromDate:date];
      NSDateComponents *candC = [[[NSDateComponents alloc] init] autorelease];
      [candC setYear:[base year]];
      [candC setMonth:[base month]];
      [candC setDay:[base day]];
      [candC setHour:targetH];
      [candC setMinute:targetM];
      [candC setSecond:targetS];
      NSDate *cand = [self dateFromComponents:candC];
      if ([cand compare:date] != NSOrderedDescending) {
         cand = [self dateByAddingUnit:NSCalendarUnitDay value:1 toDate:cand options:0];
      }
      if (!hasDateFilter) return cand;
      NSUInteger flags = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                         NSCalendarUnitQuarter | NSCalendarUnitWeekOfYear | NSCalendarUnitWeekOfMonth |
                         NSCalendarUnitWeekday;
      for (int i = 0; i < 4000; i++) {
         NSDateComponents *c = [self components:flags fromDate:cand];
         BOOL ok = YES;
         if ([match era] != NSUndefinedDateComponent && [c era] != [match era]) ok = NO;
         if (ok && [match year] != NSUndefinedDateComponent && [c year] != [match year]) ok = NO;
         if (ok && [match quarter] != NSUndefinedDateComponent && [c quarter] != [match quarter]) ok = NO;
         if (ok && [match month] != NSUndefinedDateComponent && [c month] != [match month]) ok = NO;
         if (ok && [match day] != NSUndefinedDateComponent && [c day] != [match day]) ok = NO;
         if (ok && [match weekday] != NSUndefinedDateComponent && [c weekday] != [match weekday]) ok = NO;
         if (ok && [match weekOfYear] != NSUndefinedDateComponent && [c weekOfYear] != [match weekOfYear]) ok = NO;
         if (ok && [match weekOfMonth] != NSUndefinedDateComponent && [c weekOfMonth] != [match weekOfMonth]) ok = NO;
         if (ok) return cand;
         cand = [self dateByAddingUnit:NSCalendarUnitDay value:1 toDate:cand options:0];
      }
      return nil;
   }

   NSTimeInterval step = 1.0;
   if (hasS) step = 1.0;
   else if (hasM) step = 60.0;
   else if (hasH) step = 3600.0;
   else step = 86400.0;
   NSTimeZone *tz = _timeZone ? _timeZone : [NSTimeZone localTimeZone];
   NSTimeInterval t = [date timeIntervalSinceReferenceDate];
   NSTimeInterval offset = [tz secondsFromGMTForDate:date];
   NSTimeInterval aligned = floor((t + offset) / step) * step - offset;
   if (aligned <= t) aligned += step;
   NSUInteger flags = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                      NSCalendarUnitQuarter | NSCalendarUnitWeekOfYear | NSCalendarUnitWeekOfMonth |
                      NSCalendarUnitWeekday | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond;
   long long i;
   for (i = 0; i < 4000000; i++) {
      NSDate *cand = [NSDate dateWithTimeIntervalSinceReferenceDate:aligned];
      NSDateComponents *c = [self components:flags fromDate:cand];
      BOOL ok = YES;
      if ([match era] != NSUndefinedDateComponent && [c era] != [match era]) ok = NO;
      if (ok && [match year] != NSUndefinedDateComponent && [c year] != [match year]) ok = NO;
      if (ok && [match quarter] != NSUndefinedDateComponent && [c quarter] != [match quarter]) ok = NO;
      if (ok && [match month] != NSUndefinedDateComponent && [c month] != [match month]) ok = NO;
      if (ok && [match day] != NSUndefinedDateComponent && [c day] != [match day]) ok = NO;
      if (ok && hasH && [c hour] != [match hour]) ok = NO;
      if (ok && hasM && [c minute] != [match minute]) ok = NO;
      if (ok && hasS && [c second] != [match second]) ok = NO;
      if (ok && [match weekday] != NSUndefinedDateComponent && [c weekday] != [match weekday]) ok = NO;
      if (ok && [match weekOfYear] != NSUndefinedDateComponent && [c weekOfYear] != [match weekOfYear]) ok = NO;
      if (ok && [match weekOfMonth] != NSUndefinedDateComponent && [c weekOfMonth] != [match weekOfMonth]) ok = NO;
      if (ok) return cand;
      aligned += step;
   }
   return nil;
}

-(void)enumerateDatesStartingAfterDate:(NSDate *)start
                    matchingComponents:(NSDateComponents *)comps
                               options:(NSCalendarOptions)opts
                            usingBlock:(void (^)(NSDate *date, BOOL exactMatch, BOOL *stop))block {
   if (start == nil || comps == nil || block == nil) return;
   NSDate *cur = start;
   BOOL stop = NO;
   while (!stop) {
      NSDate *next = [self _edenNextDateAfter:cur matchingComponents:comps];
      if (next == nil) break;
      block(next, YES, &stop);
      if (stop) break;
      cur = next;
   }
}

-(NSDate *)nextDateAfterDate:(NSDate *)date matchingUnit:(NSCalendarUnit)unit value:(NSInteger)value options:(NSCalendarOptions)options {
   NSDateComponents *match = [[[NSDateComponents alloc] init] autorelease];
   switch (unit) {
      case NSCalendarUnitEra: [match setEra:value]; break;
      case NSCalendarUnitYear: [match setYear:value]; break;
      case NSCalendarUnitQuarter: [match setQuarter:value]; break;
      case NSCalendarUnitMonth: [match setMonth:value]; break;
      case NSCalendarUnitDay: [match setDay:value]; break;
      case NSCalendarUnitWeekOfYear: [match setWeekOfYear:value]; break;
      case NSCalendarUnitWeekOfMonth: [match setWeekOfMonth:value]; break;
      case NSCalendarUnitWeekday: [match setWeekday:value]; break;
      case NSCalendarUnitHour: [match setHour:value]; break;
      case NSCalendarUnitMinute: [match setMinute:value]; break;
      case NSCalendarUnitSecond: [match setSecond:value]; break;
      default: break;
   }
   return [self _edenNextDateAfter:date matchingComponents:match];
}

-(NSDate *)nextDateAfterDate:(NSDate *)date matchingComponents:(NSDateComponents *)components options:(NSCalendarOptions)options {
   return [self _edenNextDateAfter:date matchingComponents:components];
}

@end
