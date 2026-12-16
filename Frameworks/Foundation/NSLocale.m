/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSDictionary.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSNumber.h>

#include <locale.h>

BOOL NSCurrentLocaleIsMetric();

@implementation NSLocale

static NSLocale *_sharedSystemLocale  = nil;
static NSLocale *_sharedCurrentLocale = nil;

-(NSDictionary *)_locale {
   return _locale;
}

+systemLocale {
   if (_sharedSystemLocale == nil)
      _sharedSystemLocale = [[NSLocale alloc] initWithLocaleIdentifier:@"en_US"];
   return _sharedSystemLocale;
}

+currentLocale {
   if (_sharedCurrentLocale == nil)
   {
      NSString *localeIdentifier=nil;
      NSArray *arguments=[[NSProcessInfo processInfo] arguments];
      NSUInteger i, count=[arguments count];
      id appleLocale=nil;

      /* -AppleLocale <id> overrides, as the defaults argument domain does on
         the host; reading NSUserDefaults here would recurse through its init. */
      for(i=0;i+1<count;i++)
       if([[arguments objectAtIndex:i] isEqualToString:@"-AppleLocale"])
        appleLocale=[arguments objectAtIndex:i+1];

      if([appleLocale isKindOfClass:[NSString class]] && [appleLocale length]>0)
       localeIdentifier=appleLocale;
      else if([self respondsToSelector:@selector(_platformCurrentLocaleIdentifier)])
       localeIdentifier=[self performSelector:@selector(_platformCurrentLocaleIdentifier)];
      else
       localeIdentifier=@"en_US";
       
      _sharedCurrentLocale = [[NSLocale alloc] initWithLocaleIdentifier:localeIdentifier];
   }
   return _sharedCurrentLocale;
}

-(void)dealloc {
   [_locale release];
   [super dealloc];
}

+autoupdatingCurrentLocale {
   NSUnimplementedMethod();
   return 0;
}

+localeWithLocaleIdentifier:(NSString *)identifier {
   return [[[self alloc] initWithLocaleIdentifier:identifier] autorelease];
}

+(NSArray *)availableLocaleIdentifiers {
   /* Identifiers this build can construct locale data for (via the host
      libc localeconv path in -initWithLocaleIdentifier:). */
   return [NSArray arrayWithObjects:
      @"en_US", @"en_GB", @"en_IN", @"en_CA", @"en_AU", @"de_DE", @"fr_FR",
      @"ja_JP", @"es_ES", @"it_IT", @"pt_BR", @"nl_NL", @"sv_SE", @"ko_KR",
      @"zh_CN", @"zh_TW", @"ru_RU", @"pl_PL", @"da_DK", @"fi_FI", @"nb_NO",
      @"tr_TR", @"cs_CZ", @"hu_HU", @"el_GR", @"he_IL", @"ar_SA", @"hi_IN",
      @"th_TH", @"id_ID", @"ms_MY", @"vi_VN", @"uk_UA", @"ro_RO", @"bg_BG",
      @"hr_HR", @"sk_SK", @"sl_SI", @"et_EE", @"lv_LV", @"lt_LT", nil];
}

+(NSString *)canonicalLocaleIdentifierFromString:(NSString *)string {
   NSUnimplementedMethod();
   return 0;
}

+(NSDictionary *)componentsFromLocaleIdentifier:(NSString *)identifier {
   if ([identifier isEqualToString:[[NSLocale currentLocale] localeIdentifier]])
      return [_sharedCurrentLocale _locale];
   else if ([identifier isEqualToString:[[NSLocale systemLocale] localeIdentifier]])
      return [_sharedSystemLocale _locale];
   else
      return [[[[NSLocale alloc] initWithLocaleIdentifier:identifier] autorelease] _locale];
   return 0;
}

+(NSString *)localeIdentifierFromComponents:(NSDictionary *)components {
   NSUnimplementedMethod();
   return 0;
}

+(NSArray *)ISOCountryCodes {
   NSUnimplementedMethod();
   return 0;
}

+(NSArray *)ISOLanguageCodes {
   NSUnimplementedMethod();
   return 0;
}

+(NSArray *)ISOCurrencyCodes {
   NSUnimplementedMethod();
   return 0;
}

+(NSArray *)commonISOCurrencyCodes {
   NSUnimplementedMethod();
   return 0;
}

+(NSArray *)preferredLanguages {
   // No user language preferences yet: report the current locale's language.
   NSString *identifier=[[NSLocale currentLocale] localeIdentifier];
   if (identifier == nil)
      identifier=@"en_US";
   return [NSArray arrayWithObject:
      [[identifier componentsSeparatedByString:@"_"] objectAtIndex:0]];
}

-initWithLocaleIdentifier:(NSString *)identifier {
   [super init];

	NSArray *parts = [identifier componentsSeparatedByString:@"_"];
	NSString *language = [parts objectAtIndex:0];
	NSString *country = nil;
	if (parts.count > 1) {
		country = [parts objectAtIndex:1];
	} else {
		country = identifier;
	}

	NSMutableDictionary *localeInfo = [NSMutableDictionary dictionaryWithObjectsAndKeys:
									   identifier, NSLocaleIdentifier,
									   language, NSLocaleLanguageCode,
									   country, NSLocaleCountryCode,
									   nil
									   ];
	
	if([[self class] respondsToSelector:@selector(_platformLocaleAdditionalDescriptionForIdentifier:)]) {
		// Use any platform specific method to fill the locale info if one is defined
		NSDictionary *info = [[self class] performSelector:@selector(_platformLocaleAdditionalDescriptionForIdentifier:) withObject:identifier];
		[localeInfo addEntriesFromDictionary:info];
	} else {
		// Else use setlocale & localeconv to try to get some locale info
		char *currentLocale = setlocale(LC_ALL, NULL);
		if (setlocale(LC_ALL, [[identifier UTF8String]
                    stringByAppendingString:@".UTF-8"]) == NULL) {
			identifier = @"en_US";
		}
		struct lconv *conv = localeconv();
		
		// FIXME: This is wrong in that it is using the current locales value, not the identified one
		NSNumber *usesMetric=[NSNumber numberWithBool:NSCurrentLocaleIsMetric(identifier)];
		
		[localeInfo setObject:[NSString stringWithUTF8String:conv->decimal_point] forKey: NSLocaleDecimalSeparator];
		[localeInfo setObject:[NSString stringWithUTF8String:conv->currency_symbol] forKey: NSLocaleCurrencySymbol];
		[localeInfo setObject:usesMetric forKey: NSLocaleUsesMetricSystem];
		
		// Restore the initial locale
		setlocale(LC_ALL, currentLocale);
	}
	if ([identifier hasPrefix:@"en_US"]) {
		if ([localeInfo objectForKey:NSLocaleDecimalSeparator] == nil)
			[localeInfo setObject:@"." forKey:NSLocaleDecimalSeparator];
		if ([localeInfo objectForKey:NSLocaleGroupingSeparator] == nil)
			[localeInfo setObject:@"," forKey:NSLocaleGroupingSeparator];
		if ([[localeInfo objectForKey:NSLocaleCurrencySymbol] length] == 0)
			[localeInfo setObject:@"$" forKey:NSLocaleCurrencySymbol];
		if ([localeInfo objectForKey:NSLocaleUsesMetricSystem] == nil)
			[localeInfo setObject:[NSNumber numberWithBool:NO] forKey:NSLocaleUsesMetricSystem];
	}
	_locale = [[NSDictionary allocWithZone:NULL] initWithDictionary:localeInfo];
	return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-initWithCoder:(NSCoder *)coder {
	// A very basic implementation that handles Locale encoding in nib files
	NSDeallocateObject(self);
	return [[NSLocale systemLocale] retain];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(NSString *)localeIdentifier {
   return [_locale objectForKey:NSLocaleIdentifier];
}

-objectForKey:key {
   return [_locale objectForKey:key];
}

-(NSString *)displayNameForKey:key value:value {
   NSUnimplementedMethod();
   return 0;
}

-(NSString *)description
{
	return [NSString stringWithFormat:@"<%@:%p %@>", [self class], self, _locale];
}
@end
