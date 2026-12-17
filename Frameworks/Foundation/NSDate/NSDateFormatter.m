/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSAttributedString.h>
#import <Foundation/NSTimeZone.h>
#include <math.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSScanner.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSLocale.h>
// Apple's NSDateFormatter is a thin wrapper over CFDateFormatter (ICU).  The
// GNUstep-era formatter below understands only strftime-style "%Y" patterns,
// so a Unicode pattern such as "yyyy-MM-dd" was returned verbatim.  Use the
// Apple-derived CoreFoundation formatter for -stringFromDate: instead.
// Host probe: X5-fprobe S3_datefmt / S3_iso8601.
#import <CoreFoundation/CoreFoundation.h>
extern const CFStringRef kCFDateFormatterTimeZoneKey;

/* Eden stock ICU en_001/en_IN day periods are lowercase am/pm; Apple
   ICU returns AM/PM (host probe: out/F98 explore7 amSymbol). */
static void EdenApplyAppleAMPMSymbols(CFDateFormatterRef fmt, NSString *ident) {
    if ([ident hasPrefix:@"en_001"] || [ident hasPrefix:@"en_IN"]) {
        CFDateFormatterSetProperty(fmt, kCFDateFormatterAMSymbol, CFSTR("AM"));
        CFDateFormatterSetProperty(fmt, kCFDateFormatterPMSymbol, CFSTR("PM"));
    }
}

@implementation NSDateFormatter

-initWithDateFormat:(NSString *)format allowNaturalLanguage:(BOOL)flag {
    return [self initWithDateFormat:format allowNaturalLanguage:flag locale:[[NSUserDefaults standardUserDefaults] dictionaryRepresentation]];
}

-initWithDateFormat:(NSString *)format allowNaturalLanguage:(BOOL)flag locale:(NSDictionary *)locale {
    [super init];
    _behavior=NSDateFormatterBehavior10_0;
    _dateFormat10_0 = [format copy];
    _dateFormat = [format copy];
    _allowsNaturalLanguage = flag;
    _locale = [locale retain];
    _tz = [[NSTimeZone defaultTimeZone] retain];
    _dateStyle = NSDateFormatterNoStyle;
    _timeStyle = NSDateFormatterNoStyle;

    return self;
}

-init {
   return [self initWithDateFormat:@"" allowNaturalLanguage:NO];
}

-(void)dealloc {
    [_dateFormat10_0 release];
    [_dateFormat release];
    [_locale release];
    [_tz release];
    [_defaultDate release];
    [_twoDigitStartDate release];

    [super dealloc];
}

-initWithCoder:(NSCoder*)coder {
   [super initWithCoder:coder];

   if([coder allowsKeyedCoding]){
    NSDictionary *attributes=[coder decodeObjectForKey:@"NS.attributes"];

    _dateFormat10_0=[[attributes objectForKey:@"dateFormat_10_0"] copy];
    _behavior=[[attributes objectForKey:@"formatterBehavior"] intValue];
    _dateStyle=[[attributes objectForKey:@"dateStyle"] intValue];
    _timeStyle=[[attributes objectForKey:@"timeStyle"] intValue];
    _dateFormat=[[coder decodeObjectForKey:@"NS.format"] retain];
    _allowsNaturalLanguage=[coder decodeBoolForKey:@"NS.natural"];
    _tz = [[coder decodeObjectForKey:@"timeZone"] retain];

   }

   return self;
}

-(NSString *)dateFormat {
    if ([_dateFormat length] > 0)
        return _dateFormat;
    if (_dateStyle == NSDateFormatterNoStyle && _timeStyle == NSDateFormatterNoStyle)
        return _dateFormat ? _dateFormat : @"";
    CFLocaleRef loc = NULL;
    NSString *ident = nil;
    if ([_locale respondsToSelector:@selector(localeIdentifier)])
        ident = [(NSLocale *)_locale localeIdentifier];
    if ([ident length] > 0)
        loc = CFLocaleCreate(NULL, (CFStringRef)ident);
    if (loc == NULL)
        loc = (CFLocaleRef)CFLocaleGetSystem();
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, (CFDateFormatterStyle)_timeStyle);
    CFStringRef pattern = fmt ? CFDateFormatterGetFormat(fmt) : NULL;
    NSString *result = pattern ? [[(NSString *)pattern retain] autorelease] : @"";
    if (fmt) CFRelease(fmt);
    if ([result length] > 0 && _dateStyle != NSDateFormatterNoStyle && _timeStyle != NSDateFormatterNoStyle && [ident hasPrefix:@"en_US"]) {
        /* Eden ICU combines date+time patterns with the root ", " joiner;
           Apple en_US data uses " 'at' ". Rebuild only when the combined
           pattern is exactly datePattern + glue + timePattern. */
        CFDateFormatterRef dfmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, kCFDateFormatterNoStyle);
        CFStringRef dpat = dfmt ? CFDateFormatterGetFormat(dfmt) : NULL;
        NSString *datePat = dpat ? (NSString *)dpat : nil;
        CFDateFormatterRef tfmt = CFDateFormatterCreate(NULL, loc, kCFDateFormatterNoStyle, (CFDateFormatterStyle)_timeStyle);
        CFStringRef tpat = tfmt ? CFDateFormatterGetFormat(tfmt) : NULL;
        NSString *timePat = tpat ? (NSString *)tpat : nil;
        if ([datePat length] > 0 && [timePat length] > 0 &&
            [result hasPrefix:datePat] && [result hasSuffix:timePat] &&
            [result length] >= [datePat length] + [timePat length])
            result = [NSString stringWithFormat:@"%@ 'at' %@", datePat, timePat];
        if (dfmt) CFRelease(dfmt);
        if (tfmt) CFRelease(tfmt);
    }
    if ([ident hasPrefix:@"ja"] && [result length] > 0) {
        /* Apple ja Full date pattern has a space before the weekday;
           Eden ICU data does not (host probe: out/F98 explore7). */
        result = [result stringByReplacingOccurrencesOfString:@"\u65e5EEEE" withString:@"\u65e5 EEEE"];
    }
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    return result;
}

-(BOOL)allowsNaturalLanguage {
    return _allowsNaturalLanguage;
}

-(NSDateFormatterBehavior)formatterBehavior {
   return _behavior;
}

-(NSDictionary *)locale {
    return _locale;
}

-(void)setDateFormat:(NSString *)format {
   format=[format copy];
   [_dateFormat10_0 release];
   _dateFormat10_0 = format;

   format=[format copy];
   [_dateFormat release];
   _dateFormat = format;
}

-(void)setTimeZone:(NSTimeZone*)tz {
    if (tz == nil)
        tz = [NSTimeZone defaultTimeZone];
    [_tz autorelease];
    _tz = [tz retain];
}

-(NSTimeZone*)timeZone {
    return _tz;
}

-(NSDateFormatterStyle)dateStyle { return _dateStyle; }
-(NSDateFormatterStyle)timeStyle { return _timeStyle; }

-(void)setDateStyle:(NSDateFormatterStyle)style {
    _dateStyle=style;
    [_dateFormat release];
    _dateFormat=[@"" copy];
}

-(void)setTimeStyle:(NSDateFormatterStyle)style {
    _timeStyle=style;
    [_dateFormat release];
    _dateFormat=[@"" copy];
}

-(void)setLocale:(id)locale {
   [_locale release];
   _locale = [locale retain];
}

- (NSString *)stringFromDate:(NSDate *)date {
   if (date == nil)
      return nil;
   NSString *format = [self dateFormat];

   CFLocaleRef loc = NULL;
   NSString *ident = nil;
   if ([_locale respondsToSelector:@selector(localeIdentifier)])
      ident = [(NSLocale *)_locale localeIdentifier];
   if ([ident length] > 0)
      loc = CFLocaleCreate(NULL, (CFStringRef)ident);
   if (loc == NULL)
      loc = (CFLocaleRef)CFLocaleGetSystem();

   /* A custom Unicode pattern uses NoStyle + SetFormat (Apple's 10.4
    * behaviour); a standard date/time style is passed straight to ICU so
    * locale-specific full/medium patterns (e.g. de_DE) come from CLDR.
    * Host probe: Z3-fprobe en_US_POSIX_datefull / de_DE_datefull. */
   CFDateFormatterStyle ds=kCFDateFormatterNoStyle, ts=kCFDateFormatterNoStyle;
   if ([format length] == 0) {
      ds=(CFDateFormatterStyle)_dateStyle;
      ts=(CFDateFormatterStyle)_timeStyle;
   }
   CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, ds, ts);
   if ([format length] > 0)
      CFDateFormatterSetFormat(fmt, (CFStringRef)format);
   EdenApplyAppleAMPMSymbols(fmt, ident);

   CFTimeZoneRef tz = NULL;
   NSString *tzName = nil;
   if ([_tz respondsToSelector:@selector(name)])
      tzName = [_tz name];
   if ([tzName length] > 0)
      tz = CFTimeZoneCreateWithName(NULL, (CFStringRef)tzName, true);
   if (tz == NULL)
      tz = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL,
              (CFTimeInterval)[_tz secondsFromGMT]);
   if (tz != NULL) {
      CFDateFormatterSetProperty(fmt, kCFDateFormatterTimeZoneKey, tz);
      CFRelease(tz);
   }

   CFAbsoluteTime at = [date timeIntervalSince1970] - 978307200.0;
   CFStringRef out = CFDateFormatterCreateStringWithAbsoluteTime(NULL, fmt, at);
   NSString *result = out ? [[(NSString *)out retain] autorelease]
                          : [NSString string];
   if (out) CFRelease(out);
   CFRelease(fmt);
   if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
   return result;
}

- (NSDate*)dateFromString:(NSString*)string {
    if (string == nil)
        return nil;
    NSString *format = [self dateFormat];
    CFLocaleRef loc = NULL;
    NSString *ident = nil;

    if ([_locale respondsToSelector:@selector(localeIdentifier)])
        ident = [(NSLocale *)_locale localeIdentifier];
    if ([ident length] > 0)
        loc = CFLocaleCreate(NULL, (CFStringRef)ident);
    if (loc == NULL)
        loc = (CFLocaleRef)CFLocaleGetSystem();

    CFDateFormatterStyle ds = kCFDateFormatterNoStyle, ts = kCFDateFormatterNoStyle;
    if ([format length] == 0) {
        ds = (CFDateFormatterStyle)_dateStyle;
        ts = (CFDateFormatterStyle)_timeStyle;
    }
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, ds, ts);
    if ([format length] > 0)
        CFDateFormatterSetFormat(fmt, (CFStringRef)format);
    EdenApplyAppleAMPMSymbols(fmt, ident);
    CFDateFormatterSetProperty(fmt, kCFDateFormatterIsLenient,
        _lenient ? kCFBooleanTrue : kCFBooleanFalse);
    if (_twoDigitStartDate != nil) {
        CFDateRef value = CFDateCreate(NULL, (CFAbsoluteTime)[_twoDigitStartDate timeIntervalSinceReferenceDate]);
        if (value != NULL) {
            CFDateFormatterSetProperty(fmt, kCFDateFormatterTwoDigitStartDate, value);
            CFRelease(value);
        }
    }
    if (_defaultDate != nil) {
        CFDateRef value = CFDateCreate(NULL, (CFAbsoluteTime)[_defaultDate timeIntervalSinceReferenceDate]);
        if (value != NULL) {
            CFDateFormatterSetProperty(fmt, kCFDateFormatterDefaultDate, value);
            CFRelease(value);
        }
    }

    NSString *tzName = nil;
    if ([_tz respondsToSelector:@selector(name)])
        tzName = [_tz name];
    CFTimeZoneRef tz = NULL;
    if ([tzName length] > 0)
        tz = CFTimeZoneCreateWithName(NULL, (CFStringRef)tzName, true);
    if (tz != NULL) {
        CFDateFormatterSetProperty(fmt, kCFDateFormatterTimeZoneKey, tz);
        CFRelease(tz);
    }

    CFDateRef dateRef = CFDateFormatterCreateDateFromString(NULL, fmt, (CFStringRef)string, NULL);
    NSDate *result = nil;
    if (dateRef != NULL) {
        result = [NSDate dateWithTimeIntervalSinceReferenceDate:CFDateGetAbsoluteTime(dateRef)];
        CFRelease(dateRef);
    }
    CFRelease(fmt);
    if (loc != (CFLocaleRef)CFLocaleGetSystem())
        CFRelease(loc);
    return result;
}

- (NSArray *)shortStandaloneWeekdaySymbols {

	return [[[NSUserDefaults standardUserDefaults] dictionaryRepresentation] objectForKey:
NSShortWeekDayNameArray];
}
- (NSArray *)standaloneWeekdaySymbols {
	return [[[NSUserDefaults standardUserDefaults] dictionaryRepresentation] objectForKey:
NSWeekDayNameArray];
}

-(BOOL)isLenient {
   return _lenient;
}

-(void)setLenient:(BOOL)value {
   _lenient=value;
}

-(NSDate *)defaultDate {
   return _defaultDate;
}

-(void)setDefaultDate:(NSDate *)date {
   date=[date retain];
   [_defaultDate release];
   _defaultDate=date;
}

-(NSDate *)twoDigitStartDate {
   return _twoDigitStartDate;
}

-(void)setTwoDigitStartDate:(NSDate *)date {
   date=[date retain];
   [_twoDigitStartDate release];
   _twoDigitStartDate=date;
}

+(NSString *)localizedStringFromDate:(NSDate *)date dateStyle:(NSDateFormatterStyle)dstyle timeStyle:(NSDateFormatterStyle)tstyle {
   if (date == nil)
      return nil;
   NSDateFormatter *formatter=[[[self alloc] init] autorelease];
   [formatter setLocale:[NSLocale currentLocale]];
   [formatter setDateStyle:dstyle];
   [formatter setTimeStyle:tstyle];
   return [formatter stringFromDate:date];
}

+(NSString *)dateFormatFromTemplate:(NSString *)tmplate options:(NSUInteger)opts locale:(NSLocale *)locale {
   if (tmplate == nil)
      return nil;
   CFLocaleRef loc = (locale != nil) ? CFLocaleCreate(NULL, (CFStringRef)[locale localeIdentifier]) : NULL;
   CFStringRef format = CFDateFormatterCreateDateFormatFromTemplate(NULL, (CFStringRef)tmplate, opts,
                                                                    loc ? loc : CFLocaleGetSystem());
   NSString *result = format ? [[(NSString *)format retain] autorelease] : nil;
   if (format) CFRelease(format);
   if (loc) CFRelease(loc);
   return result;
}

-(void)setFormatterBehavior:(NSDateFormatterBehavior)value {
   _behavior=value;
}

-(NSString *)stringForObjectValue:(id)object {
   if([object isKindOfClass:[NSDate class]])
    return [self stringFromDate:object];
   if([object isKindOfClass:[NSCalendarDate class]])
    return [self stringFromDate:object];

   return nil;
}

-(NSAttributedString *)attributedStringForObjectValue:(id)object
   withDefaultAttributes:(NSDictionary *)attributes {
    return [[[NSAttributedString allocWithZone:NULL] initWithString:[self stringForObjectValue:object] attributes:attributes] autorelease];
}

-(NSString *)editingStringForObjectValue:(id)object {
    return [self stringForObjectValue:object];
}

-(BOOL)getObjectValue:(id *)object forString:(NSString *)string errorDescription:(NSString **)error {
    *object = [self dateFromString:string];
    if (*object == nil) {
// FIX localization
       if(error!=NULL)
        *error = @"Couldn't convert string to a valid NSCalendarDate object.";
        return NO;
    }

    return YES;
}

-(BOOL)isPartialStringValid:(NSString *)partialString
   newEditingString:(NSString **)newString errorDescription:(NSString **)error {
   NSUnimplementedMethod();
   return NO;
}

@end


@interface NSMutableString(NSDateFormatterExtensions)

-(void)__appendCharacter:(unichar)character;

-(void)__appendLocale:(NSDictionary *)locale key:(NSString *)key
              index:(NSInteger)index;

@end

@implementation NSMutableString(NSDateFormatterExtensions)

// blek, get rid of these
-(void)__appendCharacter:(unichar)character {
    [self appendString:[NSString stringWithCharacters:&character length:1]];
}

-(void)__appendLocale:(NSDictionary *)locale key:(NSString *)key
              index:(NSInteger)index {
    NSArray *array=[locale objectForKey:key];

    if(array!=nil)
        [self appendString:[array objectAtIndex:index]];
}

@end

NSTimeInterval NSMoveIntervalFromTimeZoneToGMT(NSTimeInterval interval,
                                                NSTimeZone *timeZone) {
    int offset = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]];
    return interval - (double)offset;
}

NSTimeInterval NSMoveIntervalFromGMTToTimeZone(NSTimeInterval interval, NSTimeZone *timeZone) {
	int offset = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]]; 
    return interval + (double)offset;
}

#define NSDaysOfCommonEraOfReferenceDate	730486

// thirty days hath september, april, june, and november.
// all the rest have thirty-one, except February, which is borked.
NSInteger NSNumberOfDaysInMonthOfYear(NSInteger month, NSInteger year) {
    switch (month) {
        case 2:
            if (((year % 4) == 0 && (year % 100) != 0) || (year % 400) == 0)
                return 29;
            else
                return 28;
        case 4:
        case 6:
        case 9:
        case 11:
            return 30;
        default:
            return 31;
    }
}

static inline NSInteger numberOfDaysInCommonEraOfDayMonthAndYear(NSInteger day, NSInteger month, NSInteger year) {
    NSInteger result = 0;

    for (month--; month > 0; month--)
        result += NSNumberOfDaysInMonthOfYear(month, year);

    result += 365 * (year-1);
    result += (year - 1)/4;
    result -= (year - 1)/100;
    result += (year - 1)/400;

    // wtf, i tried this using day as the result variable and it started from zero
    result += day;

    return result;
}

NSTimeInterval NSTimeIntervalWithComponents(NSInteger year, NSInteger month, NSInteger day, NSInteger hour, NSInteger minute, NSInteger second, NSInteger milliseconds) {
    NSInteger daysOfCommonEra;
    NSTimeInterval interval;

    daysOfCommonEra = numberOfDaysInCommonEraOfDayMonthAndYear(day, month, year);
    daysOfCommonEra -= NSDaysOfCommonEraOfReferenceDate;

    interval = (daysOfCommonEra * 86400.0) + (hour * 3600) + (minute * 60) + second;
    
    if (milliseconds) {
        interval += milliseconds/1000.0 + 0.0001;
    }

    return interval;
}

NSInteger NSDayOfCommonEraFromTimeInterval(NSTimeInterval interval) {
    return (NSInteger)floor(interval/86400.0) + NSDaysOfCommonEraOfReferenceDate;
}

/* JDN of a day: NSDayOfCommonEraFromTimeInterval counts day 1 as
   0001-01-01 (proleptic Gregorian), which is JDN 1721426. */
static NSInteger NSJulianDayNumberFromTimeInterval(NSTimeInterval interval) {
    return NSDayOfCommonEraFromTimeInterval(interval) + 1721425;
}

/* Hybrid calendar, as Darwin's strftime and ICU produce it: Julian up to
   1582-10-04, Gregorian from 1582-10-15 (JDN 2299161), astronomical year
   numbering (year 0 exists). Calendar FAQ JDN conversion.
   Host probe: out/F163 dateprobe. */
static void NSYearMonthDayFromJulianDayNumber(NSInteger jdn, NSInteger *yearp, NSInteger *monthp, NSInteger *dayp) {
    NSInteger a, b, c, d, e, m;

    if (jdn >= 2299161) {
        a = jdn + 32044;
        b = (4 * a + 3) / 146097;
        c = a - (146097 * b) / 4;
    } else {
        b = 0;
        c = jdn + 32082;
    }
    d = (4 * c + 3) / 1461;
    e = c - (1461 * d) / 4;
    m = (5 * e + 2) / 153;
    *dayp = e - (153 * m + 2) / 5 + 1;
    *monthp = m + 3 - 12 * (m / 10);
    *yearp = 100 * b + d - 4800 + m / 10;
}

NSInteger NSYearFromTimeInterval(NSTimeInterval interval) {
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return year;
}

NSInteger NSDayOfYearFromTimeInterval(NSTimeInterval interval){ // 1-366
    NSInteger year, month, day, result, m;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    result = day;
    for (m = 1; m < month; m++)
        result += NSNumberOfDaysInMonthOfYear(m, year);
    if (year == 1582 && month >= 10)
        result -= 10;
    return result;
}

NSInteger NSMonthFromTimeInterval(NSTimeInterval interval){ // 1-12
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return month;
}

NSInteger NSDayOfMonthFromTimeInterval(NSTimeInterval interval){ // 1-31
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return day;
}

NSInteger NSWeekdayFromTimeInterval(NSTimeInterval interval){ // 1-7
    NSInteger weekday = NSDayOfCommonEraFromTimeInterval(interval);

    weekday = weekday % 7;
    if (weekday < 0)
        weekday += 7;

    return weekday;
}

NSInteger NS24HourFromTimeInterval(NSTimeInterval interval){ // 0-23
    NSTimeInterval secondsOfDay = interval - floor(interval/86400.0) * 86400.0;

    return (NSInteger)(secondsOfDay/3600.0);
}

NSInteger NS12HourFromTimeInterval(NSTimeInterval interval){ // 1-12
    NSInteger hour = NS24HourFromTimeInterval(interval)%12;
    if (hour == 0)
        hour = 12;
    return hour;
}

NSInteger NSAMPMFromTimeInterval(NSTimeInterval interval){ // 0-1
    NSInteger hour=NS24HourFromTimeInterval(interval);

    return (hour < 12) ? 0 : 1;
}

NSInteger NSMinuteFromTimeInterval(NSTimeInterval interval){ // 0-59
    NSTimeInterval secondsOfDay = interval - floor(interval/86400.0) * 86400.0;

    return (NSInteger)(secondsOfDay/60.0) % 60;
}

NSInteger NSSecondFromTimeInterval(NSTimeInterval interval){ // 0-59
    NSInteger seconds = fmod(floor(interval),60);
    if (seconds < 0)
        seconds = (60 + seconds);

    return seconds;
}

NSInteger NSMillisecondsFromTimeInterval(NSTimeInterval interval){ // 0-999
    NSInteger milli = fmod(interval*1000,1000);
    if (milli < 0) {
        milli = (1000 + milli);
    }
    return milli;
}

/* Calendar-format locale normalization (host probe: out/F98 explore3/4):
   nil, an empty dictionary, or an NSLocale use the user-defaults
   dictionary; a non-empty dictionary is used as-is; any other non-nil
   type raises NSInvalidArgumentException. */
static NSDictionary *NSCalendarFormatLocaleDictionary(id locale) {
    if ([locale isKindOfClass:[NSDictionary class]] && [(NSDictionary *)locale count] > 0)
        return (NSDictionary *)locale;
    if (locale == nil || [locale isKindOfClass:[NSDictionary class]] || [locale isKindOfClass:[NSLocale class]])
        return [[NSUserDefaults standardUserDefaults] dictionaryRepresentation];
    [NSException raise:NSInvalidArgumentException format:@"invalid locale argument of type %@", NSStringFromClass([locale class])];
    return nil;
}

NSString *NSStringWithDateFormatLocale(NSTimeInterval interval,NSString *format,NSDictionary *locale,NSTimeZone *timeZone) {
    NSUInteger         pos,fmtLength=[format length];
    unichar          fmtBuffer[fmtLength],unicode;
    NSMutableString *result=[NSMutableString stringWithCapacity:fmtLength];

    unichar fillChar='0';
    BOOL    suppressZero=NO;

    enum {
        STATE_SCANNING,
        STATE_PERCENT,
        STATE_CONVERSION
    } state=STATE_SCANNING;

#if defined(__RAVYNOS__) // our clock is UTC as is good and proper
    interval=NSMoveIntervalFromGMTToTimeZone(interval,timeZone);
#else
    interval=NSMoveIntervalFromTimeZoneToGMT(interval,timeZone);
#endif
    locale = NSCalendarFormatLocaleDictionary(locale);

    [format getCharacters:fmtBuffer];

    for(pos=0;pos<fmtLength;pos++){
        unicode=fmtBuffer[pos];

        switch(state){

            case STATE_SCANNING:
                if(unicode!='%')
                    [result __appendCharacter:unicode];
                else{
                    fillChar='0';
                    suppressZero=NO;
                    state=STATE_PERCENT;
                }
                    break;

            case STATE_PERCENT:
                switch(unicode){

                    case '.': suppressZero=YES; break;
                    case '_': fillChar=' '; break;
                    case ' ': fillChar=' '; break;

                    default:
                        pos--;
                        state=STATE_CONVERSION;
                        break;
                }
                break;

            case STATE_CONVERSION:
                switch(unicode){

                    case '%':
                        [result __appendCharacter:'%'];
                        break;

                    case 'a':
                        [result __appendLocale:locale key:NSShortWeekDayNameArray
                                       index:NSWeekdayFromTimeInterval(interval)];
                        break;

                    case 'A':
                        [result __appendLocale:locale key:NSWeekDayNameArray
                                       index:NSWeekdayFromTimeInterval(interval)];
                        break;

                    case 'b':
                        [result __appendLocale:locale key:NSShortMonthNameArray
                                       index:NSMonthFromTimeInterval(interval)-1];
                        break;

                    case 'B':
                        [result __appendLocale:locale key:NSMonthNameArray
                                       index:NSMonthFromTimeInterval(interval)-1];
                        break;

                    case 'c':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSTimeDateFormatString],locale,timeZone)];
                        break;

                    case 'd':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSDayOfMonthFromTimeInterval(interval)];
                    }
                        break;

                    case 'D':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%m/%d/%y",locale,timeZone)];
                        break;
                    case 'e':{
                        id fmt=@"%d";
                        [result appendFormat:fmt,NSDayOfMonthFromTimeInterval(interval)];
                    }
                        break;

                   case 'F':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%3d":@"%03d");

                        [result appendFormat:fmt,NSMillisecondsFromTimeInterval(interval)];
                    }
                        break;

                    case 'H':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NS24HourFromTimeInterval(interval)];
                    }
                        break;

                    case 'I':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NS12HourFromTimeInterval(interval)];
                    }
                        break;

                    case 'j':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%3d":@"%03d");

                        [result appendFormat:fmt,NSDayOfYearFromTimeInterval(interval)];
                    }
                        break;

                    case 'm':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSMonthFromTimeInterval(interval)];
                    }
                        break;

                    case 'M':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSMinuteFromTimeInterval(interval)];
                    }
                        break;

                    case 'p':
                        [result __appendLocale:locale key:NSAMPMDesignation
                                       index:NSAMPMFromTimeInterval(interval)];
                        break;
                    case 'r':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%I:%M:%S %p",locale,timeZone)];
                        break;
                    case 'R':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone)
                            ,@"%H:%M",locale,timeZone)];
                        break;

                    case 'S':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSSecondFromTimeInterval(interval)];
                    }
                        break;
                    case 'T':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%H:%M:%S",locale,timeZone)];
                        break;

                    case 'w':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%1d":@"%01d");

                        [result appendFormat:fmt,NSWeekdayFromTimeInterval(interval)];
                    }
                        break;

                    case 'x':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSDateFormatString],locale,timeZone)];
                        break;

                    case 'X':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSTimeFormatString],locale,timeZone)];
                        break;

                    case 'y':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSYearFromTimeInterval(interval)%100];
                    }
                        break;

                    case 'Y':{
                        NSInteger year = NSYearFromTimeInterval(interval);

                        if (year < 0)
                            [result appendFormat:@"-%04d", (int)-year];
                        else {
                            id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%4d":@"%04d");

                            [result appendFormat:fmt,year];
                        }
                    }
                        break;

                    case 'Z':
                        [result appendString:[timeZone name]];
                        break;

                    case 'z': {
                        NSInteger  secondsFromGMT = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]];
                        NSInteger  absSeconds = secondsFromGMT < 0 ? -secondsFromGMT : secondsFromGMT;
                        [result appendString:[[[NSString allocWithZone:NULL] initWithFormat:@"%@%02d%02d",
                                                                          (secondsFromGMT >= 0 ? @"+" : @"-"),
                                                                          (int)(absSeconds/3600),
                                                                          (int)((absSeconds % 3600)/60)] autorelease]];
                    }
                        break;
                }
                state=STATE_SCANNING;
                break;
        }

    }

    return result;
}

NSString *NSReadStringInString(NSString *aString, NSCharacterSet *characterSet, NSUInteger position, NSUInteger maxLength, NSUInteger *endPosition)
{
    NSMutableString *resultString = [NSMutableString stringWithCapacity:maxLength];

    for(NSUInteger i = 0; i < maxLength; i++) {
        if(position+i >= [aString length]) {
            break;
        }

        unichar c = [aString characterAtIndex:position+i];
        if([characterSet characterIsMember:c] == NO) {
            break;
        }
        [resultString appendFormat:@"%c", c];
    }
    *endPosition = position + [resultString length];
    return resultString;
}

NSInteger NSReadIntegerInString(NSString *aString, NSCharacterSet *characterSet, NSUInteger position, NSUInteger maxLength, NSUInteger *endPosition)
{
    NSString    *str;
    unichar     firstChar = [aString characterAtIndex:position];
    BOOL        negate = NO;
    NSInteger   i;

    if (firstChar == '+') {
        position++;
    }
    else  if (firstChar == '-') {
        position++;
        negate = YES;
    }

    str = NSReadStringInString(aString, characterSet, position, maxLength, endPosition);
    i = [str integerValue];

    if (negate == YES) {
        i *= -1;
    }

    return i;
}


// might as well use the same code since they're the exact same formatting specifiers
// ok. we need at minimum the year. everything else is optional.
// weekday information is useless.
NSDate *NSDateWithStringDateFormatLocale(NSString *string, NSString *format, NSDictionary *locale, NSTimeZone *timeZone) {
    NSScanner       *scanner = [NSScanner scannerWithString:string];
    NSUInteger         currentPosition,fmtLength=[format length];
    unichar          fmtBuffer[fmtLength],unicode;
    NSInteger		     years = NSNotFound, months = NSNotFound, days = NSNotFound, hours = NSNotFound, minutes = NSNotFound, seconds = NSNotFound, milliseconds = NSNotFound;
    NSInteger		     AMPMMultiplier = 0;
    NSTimeInterval   adjustment = 0;
    NSArray	    *monthNames, *shortMonthNames, *AMPMDesignations;
    NSTimeInterval   timeInterval;
    NSDate  *date;
    
    [scanner setCharactersToBeSkipped:nil];

    enum {
        STATE_SCANNING,
        STATE_PERCENT,
        STATE_CONVERSION
    } state = STATE_SCANNING;

    if ([string length] == 0) {
        return nil;
    }

    locale = NSCalendarFormatLocaleDictionary(locale);

    monthNames = [locale objectForKey:NSMonthNameArray];
    shortMonthNames = [locale objectForKey:NSShortMonthNameArray];
    AMPMDesignations = [locale objectForKey:NSAMPMDesignation];

    // although we don't use the weekday arrays for anything, the spec
    // says to check them anyway.
    if ([monthNames count] > 12 || [shortMonthNames count] > 12 ||
            [[locale objectForKey:NSShortWeekDayNameArray] count] > 7 ||
            [[locale objectForKey:NSWeekDayNameArray] count] > 7) {
        return nil;
    }

    [format getCharacters:fmtBuffer];

    for (currentPosition = 0; currentPosition < fmtLength; currentPosition++) {
        unicode = fmtBuffer[currentPosition];

        switch (state) {
            case STATE_SCANNING:
                if (unicode == '%') {
                    state = STATE_PERCENT;
                } else {
                    currentPosition++;
                }
                break;

            case STATE_PERCENT:
                switch (unicode) {
                    case '.':
                    case ' ':
                    default:
                        currentPosition--;
                        state = STATE_CONVERSION;
                        break;
                }
                break;

            case STATE_CONVERSION:
                switch (unicode) {
                    case '%':
                        currentPosition++;
                        break;

                        // can't really do anything with the day of the week, but we have to skip it.
                    case 'a':
                        NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);
                        break;
                    case 'A':
                        NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);
                        break;

                        // month or its abbreviation. look it up in the arrays..
                    case 'b': {
                        NSString *temp;
                        NSEnumerator *enumerator = [shortMonthNames objectEnumerator];
                        NSString *shortMonthName;
                        months = NSNotFound;
                        int month = 1;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        while ((shortMonthName = [enumerator nextObject]) != nil) {
                            if ([shortMonthName caseInsensitiveCompare:temp] == NSOrderedSame) {
                                months = month;
                                break;
                            } else {
                                month++;
                            }
                        }

                        //month not found
                        if (months == NSNotFound) {
                            return nil;
                        }
                        break;
                    }

                    case 'B': {
                        NSString *temp;
                        NSEnumerator *enumerator = [monthNames objectEnumerator];
                        NSString *monthName;
                        months = NSNotFound;
                        int month = 1;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        while ((monthName = [enumerator nextObject]) != nil) {
                            if ([monthName caseInsensitiveCompare:temp] == NSOrderedSame) {
                                months = month;
                                break;
                            } else {
                                month++;
                            }
                        }

                        //month not found
                        if (months == NSNotFound) {
                            return nil;
                        }
                        break;
                    }

                    case 'c':
                        return NSDateWithStringDateFormatLocale(string, [locale objectForKey:NSTimeDateFormatString], locale, timeZone);

                    case 'd':
                        days = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'F':
                        milliseconds = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 3, &currentPosition);
                        break;

                    case 'H':
                        hours = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'I':
                        hours = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

                        AMPMMultiplier = 1;
                        break;

                    // grr
                    case 'j': {
                        NSInteger numberOfDays = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 3, &currentPosition);

                        adjustment += numberOfDays * 86400.0;
                        break;
                    }

                    case 'm':
                        months = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

                        break;

                    case 'M':
                        minutes = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'p': {
                        NSString *temp;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        AMPMMultiplier = [AMPMDesignations indexOfObject:temp];
                        if (AMPMMultiplier == NSNotFound) {
                            return nil;
                        }
                        AMPMMultiplier++; // e.g. 0 = 1, 1 = 2...
                        break;
                    }

                    case 'S':
                        seconds = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    // again, weekdays are useless
                    case 'w': {
                        NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 1, &currentPosition);
                        break;
                    }

                    case 'x':
                        return NSDateWithStringDateFormatLocale(string,[locale objectForKey:NSDateFormatString],locale, timeZone);

                    case 'X':
                        return NSDateWithStringDateFormatLocale(string,[locale objectForKey:NSTimeFormatString],locale, timeZone);

                    case 'y':
                        years = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

// FIX QUESTIONABLE
// 1900 or 2000??, YB does 2000, for some? all?
                        years += 2000;
                        break;

                    case 'Y':
                        years = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 4, &currentPosition);
                        /*if (![scanner scanInteger:&years])
                            return nil;*/
                        break;

                    case 'Z': {
                        NSString *temp;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        timeZone = [NSTimeZone timeZoneWithName:temp];
                        break;
                    }

                    case 'z': {
                        NSInteger hoursMinutes, tzHours, tzMinutes;
                        hoursMinutes = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 4, &currentPosition);

                        tzHours = hoursMinutes / 100;
                        tzMinutes = hoursMinutes % 100;
                        timeZone = [NSTimeZone timeZoneForSecondsFromGMT:(tzHours * 3600) + (tzMinutes * 60)];
                        break;
                    }
                }
                state = STATE_SCANNING;
                break;
        }
    }

    // now that we've got whatever information we can get from the string,
    // try to make an NSCalendarDate of it.
    if (AMPMMultiplier != 0 && hours != NSNotFound) {
        hours *= AMPMMultiplier;
    }

    // maybe we've been given the number of days in the year but not the month/day
    if (months == NSNotFound && days == NSNotFound) {
        months = 1;
        days = 1;
    }

    // if no year, then this year
    if (years == NSNotFound) {
        years = [[NSCalendarDate date] yearOfCommonEra];
    }

    if (hours == NSNotFound) {
        hours = 0;
    }
    if (minutes == NSNotFound) {
        minutes = 0;
    }
    if (seconds == NSNotFound) {
        seconds = 0;
    }
    if (milliseconds == NSNotFound) {
        milliseconds = 0;
    }

    if (timeZone == nil) {
        timeZone = [NSTimeZone defaultTimeZone];
    }

    timeInterval = NSTimeIntervalWithComponents(years, months, days, hours, minutes, seconds, milliseconds);
    timeInterval += adjustment;

    timeInterval = timeInterval - [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:timeInterval]];

    date = [[[NSDate allocWithZone:NULL] initWithTimeIntervalSinceReferenceDate:timeInterval] autorelease];
    return date;
}
