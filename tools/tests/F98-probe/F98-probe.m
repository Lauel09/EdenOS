// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <stdio.h>
static void p(NSString *s){ printf("%s\n", s?[s UTF8String]:"(nil)"); fflush(stdout); }
static void pp(const char *label, NSString *s){ printf("%s=[%s]\n", label, s?[s UTF8String]:"(nil)"); fflush(stdout); }
static NSDate *D(double t){ return [NSDate dateWithTimeIntervalSince1970:t]; }
static NSDictionary *customDict(void){
  return @{
    NSWeekDayNameArray: @[@"WD0",@"WD1",@"WD2",@"WD3",@"WD4",@"WD5",@"WD6",@"WD7"],
    NSMonthNameArray: @[@"MO0",@"MO1",@"MO2",@"MO3",@"MO4",@"MO5",@"MO6",@"MO7",@"MO8",@"MO9",@"MO10",@"MO11",@"MO12"],
    NSShortWeekDayNameArray: @[@"wd0",@"wd1",@"wd2",@"wd3",@"wd4",@"wd5",@"wd6",@"wd7"],
    NSShortMonthNameArray: @[@"mo0",@"mo1",@"mo2",@"mo3",@"mo4",@"mo5",@"mo6",@"mo7",@"mo8",@"mo9",@"mo10",@"mo11",@"mo12"],
    @"NSAMPMDesignation": @[@"AMX",@"PMX"],
    NSDateFormatString: @"DFMT %Y", NSTimeFormatString: @"TFMT %H", NSTimeDateFormatString: @"TDFMT",
  };
}
static void dateLocaleCases(NSDate *d, const char *tag){
  char buf[128];
  snprintf(buf,sizeof(buf),"%s.nil",tag); pp(buf, [d descriptionWithLocale:nil]);
  snprintf(buf,sizeof(buf),"%s.empty",tag); pp(buf, [d descriptionWithLocale:@{}]);
  snprintf(buf,sizeof(buf),"%s.current",tag); pp(buf, [d descriptionWithLocale:[NSLocale currentLocale]]);
  snprintf(buf,sizeof(buf),"%s.enUS",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
  snprintf(buf,sizeof(buf),"%s.enGB",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_GB"]]);
  snprintf(buf,sizeof(buf),"%s.en001",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_001"]]);
  snprintf(buf,sizeof(buf),"%s.deDE",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
  snprintf(buf,sizeof(buf),"%s.frFR",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"fr_FR"]]);
  snprintf(buf,sizeof(buf),"%s.jaJP",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"ja_JP"]]);
  snprintf(buf,sizeof(buf),"%s.posix",tag); pp(buf, [d descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
  snprintf(buf,sizeof(buf),"%s.custom",tag); pp(buf, [d descriptionWithLocale:customDict()]);
  snprintf(buf,sizeof(buf),"%s.dictId",tag); pp(buf, [d descriptionWithLocale:@{NSLocaleIdentifier:@"de_DE"}]);
  snprintf(buf,sizeof(buf),"%s.userRepr",tag); pp(buf, [d descriptionWithLocale:[[NSUserDefaults standardUserDefaults] dictionaryRepresentation]]);
  snprintf(buf,sizeof(buf),"%s.wrongStr",tag); pp(buf, [d descriptionWithLocale:(id)@"de_DE"]);
  snprintf(buf,sizeof(buf),"%s.wrongNum",tag); pp(buf, [d descriptionWithLocale:(id)@42]);
  snprintf(buf,sizeof(buf),"%s.wrongArr",tag); pp(buf, [d descriptionWithLocale:(id)@[d]]);
}
static void enumRows(NSDirectoryEnumerator *en, NSString *base, const char *label, BOOL isURL, BOOL skipA){
  printf("%s before level=%lu post=%d\n", label, (unsigned long)[en level], (int)[en isEnumeratingDirectoryPostOrder]); fflush(stdout);
  NSMutableArray *r=[NSMutableArray array];
  id o;
  while((o=[en nextObject])!=nil){
    NSString *pth;
    if (isURL) {
      NSString *full=[(NSURL*)o path];
      NSString *marker=[NSString stringWithFormat:@"/%@", [base lastPathComponent]];
      NSRange r=[full rangeOfString:marker];
      pth = (r.location==NSNotFound) ? full : [full substringFromIndex:r.location];
    } else pth = (NSString*)o;
    [r addObject:[NSString stringWithFormat:@"%lu:%d:%@", (unsigned long)[en level], (int)[en isEnumeratingDirectoryPostOrder], pth]];
    if (skipA && [en level]==1 && [[pth lastPathComponent] isEqualToString:@"a"]) [en skipDescendants];
  }
  printf("%s after level=%lu post=%d\n", label, (unsigned long)[en level], (int)[en isEnumeratingDirectoryPostOrder]); fflush(stdout);
  for(NSString *s in [r sortedArrayUsingSelector:@selector(compare:)]) printf("%s %s\n", label, [s UTF8String]);
  fflush(stdout);
}
int main(void){
 @autoreleasepool {
  NSDate *d0=D(0);
  NSDate *dpm=D(1593615845);
  /* --- NSDate -descriptionWithLocale: non-nil -> Full/Full, default tz --- */
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
  dateLocaleCases(d0, "gmt0");
  dateLocaleCases(dpm, "gmtPM");
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:19800]];
  pp("plus530.nil", [d0 descriptionWithLocale:nil]);
  pp("plus530.empty", [d0 descriptionWithLocale:@{}]);
  pp("plus530.enUS", [d0 descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
  pp("plus530.deDE", [d0 descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:-18000]];
  pp("minus5.nil", [d0 descriptionWithLocale:nil]);
  pp("minus5.empty", [d0 descriptionWithLocale:@{}]);
  pp("minus5.enUS", [d0 descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
  [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
  /* calendar-format path: NSLocale ignored, custom dict honored */
  pp("calFmtAB.nil", [d0 descriptionWithCalendarFormat:@"%A %B %e %Y" timeZone:nil locale:nil]);
  pp("calFmtAB.posix", [d0 descriptionWithCalendarFormat:@"%A %B %e %Y" timeZone:nil locale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
  pp("calFmtAB.de", [d0 descriptionWithCalendarFormat:@"%A %B %e %Y" timeZone:nil locale:(id)[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
  pp("calFmtAB.empty", [d0 descriptionWithCalendarFormat:@"%A %B %e %Y" timeZone:nil locale:@{}]);
  pp("calFmtAB.custom", [d0 descriptionWithCalendarFormat:@"%A %B %e %Y" timeZone:nil locale:customDict()]);
  {
    NSCalendarDate *cd=[NSCalendarDate dateWithTimeIntervalSince1970:0];
    [cd setCalendarFormat:@"%A|%B|%Y"];
    [cd setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    pp("calDate.desc", [cd description]);
    pp("calDate.nil", [cd descriptionWithLocale:nil]);
    pp("calDate.empty", [cd descriptionWithLocale:@{}]);
    pp("calDate.posix", [cd descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("calDate.de", [cd descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
    pp("calDate.custom", [cd descriptionWithLocale:customDict()]);
    @try{ pp("calDate.wrongNum", [cd descriptionWithLocale:(id)@42]); }
    @catch(id e){ printf("calDate.wrongNum EXC %s\n", [[e name] UTF8String]); fflush(stdout); }
  }
  /* --- Collections: locale ignored (NSArray/NSDictionary), forwarded (NSSet) --- */
  {
    NSDate *d=d0;
    NSArray *arr=@[d, @"str", @42, @[d], @{@"k": d}];
    NSDictionary *dict=@{@"d": d, @"s": @"v", @"n": @42};
    pp("arr.plain", [arr description]);
    pp("arr.nil", [arr descriptionWithLocale:nil]);
    pp("arr.empty", [arr descriptionWithLocale:@{}]);
    pp("arr.posix", [arr descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("arr.de", [arr descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
    pp("arr.wrong", [arr descriptionWithLocale:(id)@42]);
    pp("arr.indent0", [arr descriptionWithLocale:nil indent:0]);
    pp("arr.indent1", [arr descriptionWithLocale:nil indent:1]);
    pp("arr.indent2", [arr descriptionWithLocale:nil indent:2]);
    pp("arr.indent1posix", [arr descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"] indent:1]);
    pp("arrEmpty.nil", [[NSArray array] descriptionWithLocale:nil]);
    pp("arrEmpty.indent2", [[NSArray array] descriptionWithLocale:nil indent:2]);
    pp("dict.plain", [dict description]);
    pp("dict.nil", [dict descriptionWithLocale:nil]);
    pp("dict.empty", [dict descriptionWithLocale:@{}]);
    pp("dict.posix", [dict descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("dict.indent0", [dict descriptionWithLocale:nil indent:0]);
    pp("dict.indent1", [dict descriptionWithLocale:nil indent:1]);
    pp("dict.indent2", [dict descriptionWithLocale:nil indent:2]);
    pp("dictEmpty.nil", [[NSDictionary dictionary] descriptionWithLocale:nil]);
    pp("dictEmpty.indent2", [[NSDictionary dictionary] descriptionWithLocale:nil indent:2]);
    pp("setDate.plain", [[NSSet setWithObject:d] description]);
    pp("setDate.nil", [[NSSet setWithObject:d] descriptionWithLocale:nil]);
    pp("setDate.empty", [[NSSet setWithObject:d] descriptionWithLocale:@{}]);
    pp("setDate.posix", [[NSSet setWithObject:d] descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("setDate.de", [[NSSet setWithObject:d] descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"de_DE"]]);
    pp("setDate.wrong", [[NSSet setWithObject:d] descriptionWithLocale:(id)@42]);
    pp("setStr.nil", [[NSSet setWithObject:@"hi"] descriptionWithLocale:nil]);
    pp("setStr.posix", [[NSSet setWithObject:@"hi"] descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("setNum.posix", [[NSSet setWithObject:@42] descriptionWithLocale:(id)[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]]);
    pp("setEmpty.plain", [[NSSet set] description]);
    pp("setEmpty.nil", [[NSSet set] descriptionWithLocale:nil]);
    pp("setEmpty.empty", [[NSSet set] descriptionWithLocale:@{}]);
  }
  /* --- NSDirectoryEnumerator level / postorder --- */
  {
    NSString *base=[NSTemporaryDirectory() stringByAppendingPathComponent:@"F98-tree98"];
    NSFileManager *fm=[NSFileManager defaultManager];
    [fm removeItemAtPath:base error:nil];
    [fm createDirectoryAtPath:[base stringByAppendingPathComponent:@"a/b"] withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createDirectoryAtPath:[base stringByAppendingPathComponent:@"empty"] withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createFileAtPath:[base stringByAppendingPathComponent:@"a/f.txt"] contents:[@"x" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    [fm createFileAtPath:[base stringByAppendingPathComponent:@"a/b/g.txt"] contents:[@"x" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    [fm createFileAtPath:[base stringByAppendingPathComponent:@".hid"] contents:[@"x" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    NSString *emptyDir=[base stringByAppendingPathComponent:@"empty"];
    enumRows([fm enumeratorAtPath:emptyDir], emptyDir, "pathEmpty", NO, NO);
    enumRows([fm enumeratorAtPath:base], base, "pathPlain", NO, NO);
    enumRows([fm enumeratorAtPath:base], base, "pathSkipA", NO, YES);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:emptyDir] includingPropertiesForKeys:@[] options:0 errorHandler:nil], emptyDir, "urlEmpty", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:emptyDir] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationIncludesDirectoriesPostOrder errorHandler:nil], emptyDir, "urlEmptyPost", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:0 errorHandler:nil], base, "urlPlain", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationIncludesDirectoriesPostOrder errorHandler:nil], base, "urlPost", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationIncludesDirectoriesPostOrder|NSDirectoryEnumerationSkipsHiddenFiles errorHandler:nil], base, "urlPostSkipHidden", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationIncludesDirectoriesPostOrder|NSDirectoryEnumerationSkipsSubdirectoryDescendants errorHandler:nil], base, "urlPostSkipSubdir", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationSkipsSubdirectoryDescendants errorHandler:nil], base, "urlSkipSubdir", YES, NO);
    enumRows([fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:NSDirectoryEnumerationIncludesDirectoriesPostOrder errorHandler:nil], base, "urlPostSkipA", YES, YES);
    /* nonexistent / file */
    {
      NSDirectoryEnumerator *e1=[fm enumeratorAtPath:[base stringByAppendingPathComponent:@"nope"]];
      printf("pathNope nonnil=%d\n", e1!=nil); fflush(stdout);
      NSDirectoryEnumerator *ef=[fm enumeratorAtPath:[base stringByAppendingPathComponent:@"a/f.txt"]];
      printf("pathFile nonnil=%d nextNil=%d\n", ef!=nil, [ef nextObject]==nil); fflush(stdout);
      __block NSString *errDom=@"(none)"; __block long errCode=-1;
      NSDirectoryEnumerator *e2=[fm enumeratorAtURL:[NSURL fileURLWithPath:[base stringByAppendingPathComponent:@"nope"]] includingPropertiesForKeys:@[] options:0 errorHandler:^BOOL(NSURL *url, NSError *err){ errDom=[err domain]; errCode=(long)[err code]; return YES; }];
      id nxt=[e2 nextObject];
      printf("urlNope nonnil=%d level=%lu nextNil=%d err=%s:%ld\n", e2!=nil, e2?(unsigned long)[e2 level]:0, nxt==nil, [errDom UTF8String], errCode); fflush(stdout);
      NSDirectoryEnumerator *e3=[fm enumeratorAtURL:[NSURL fileURLWithPath:[base stringByAppendingPathComponent:@"a/f.txt"]] includingPropertiesForKeys:@[] options:0 errorHandler:nil];
      printf("urlFile nonnil=%d nextNil=%d\n", e3!=nil, [e3 nextObject]==nil); fflush(stdout);
    }
    /* fileAttributes presence */
    {
      NSDirectoryEnumerator *en=[fm enumeratorAtPath:base];
      id o; BOOL found=NO;
      while((o=[en nextObject])!=nil){
        if([o isEqualToString:@"empty"]){
          printf("pathFA obj=empty level=%lu faType=%s dirAttrType=%s\n", (unsigned long)[en level],
            [[[[en fileAttributes] objectForKey:NSFileType] description] UTF8String],
            [[[[en directoryAttributes] objectForKey:NSFileType] description] UTF8String]); fflush(stdout);
          found=YES; break;
        }
      }
      printf("pathFA found=%d\n", found); fflush(stdout);
      NSDirectoryEnumerator *uen=[fm enumeratorAtURL:[NSURL fileURLWithPath:base] includingPropertiesForKeys:@[] options:0 errorHandler:nil];
      NSURL *u; BOOL ufound=NO;
      while((u=[uen nextObject])!=nil){
        if([[[u path] lastPathComponent] isEqualToString:@"empty"]){
          printf("urlFA obj=empty faNil=%d dirAttrNil=%d level=%lu\n", [uen fileAttributes]==nil, [uen directoryAttributes]==nil, (unsigned long)[uen level]); fflush(stdout);
          ufound=YES; break;
        }
      }
      printf("urlFA found=%d\n", ufound); fflush(stdout);
    }
    [fm removeItemAtPath:base error:nil];
  }
 }
 return 0;
}
