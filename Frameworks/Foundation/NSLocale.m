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
#import <Foundation/NSCalendar.h>
#import <Foundation/NSString.h>

#include <locale.h>
#include <unicode/uloc.h>
#include <unicode/ucurr.h>
#include <unicode/uenum.h>
#include <unicode/unum.h>
#include <unicode/ustring.h>
#include <string.h>
#include "NSLocaleCountryNames.inc"

/* Locale identifier canonicalization (host probe out/F152/locprobe):
   language lowercased, country uppercased, a script subtag that is the
   default script for the language (and country) is dropped from the
   POSIX identifier form, a retained script joins with '-'. */
static NSString *EdenLocaleDefaultScript(NSString *lang, NSString *country) {
   BOOL hansRegion = country != nil &&
       ([country isEqualToString:@"TW"] || [country isEqualToString:@"HK"] ||
        [country isEqualToString:@"MO"]);
   if ([lang isEqualToString:@"zh"]) return hansRegion ? @"Hant" : @"Hans";
   if ([lang isEqualToString:@"yue"]) return @"Hant";
   if ([lang isEqualToString:@"sr"] || [lang isEqualToString:@"kk"] ||
       [lang isEqualToString:@"mn"] || [lang isEqualToString:@"tg"] ||
       [lang isEqualToString:@"be"] || [lang isEqualToString:@"uk"] ||
       [lang isEqualToString:@"ru"] || [lang isEqualToString:@"bg"] ||
       [lang isEqualToString:@"mk"])
      return @"Cyrl";
   if ([lang isEqualToString:@"az"] || [lang isEqualToString:@"uz"] ||
       [lang isEqualToString:@"en"] || [lang isEqualToString:@"fr"] ||
       [lang isEqualToString:@"de"] || [lang isEqualToString:@"es"] ||
       [lang isEqualToString:@"it"] || [lang isEqualToString:@"pt"] ||
       [lang isEqualToString:@"nl"] || [lang isEqualToString:@"sv"] ||
       [lang isEqualToString:@"da"] || [lang isEqualToString:@"fi"] ||
       [lang isEqualToString:@"nb"] || [lang isEqualToString:@"nn"] ||
       [lang isEqualToString:@"no"] || [lang isEqualToString:@"tr"] ||
       [lang isEqualToString:@"cs"] || [lang isEqualToString:@"pl"] ||
       [lang isEqualToString:@"hr"] || [lang isEqualToString:@"sk"] ||
       [lang isEqualToString:@"sl"] || [lang isEqualToString:@"et"] ||
       [lang isEqualToString:@"lv"] || [lang isEqualToString:@"lt"] ||
       [lang isEqualToString:@"id"] || [lang isEqualToString:@"ms"] ||
       [lang isEqualToString:@"vi"] || [lang isEqualToString:@"tl"] ||
       [lang isEqualToString:@"fil"] || [lang isEqualToString:@"sw"] ||
       [lang isEqualToString:@"yo"] || [lang isEqualToString:@"ig"] ||
       [lang isEqualToString:@"ha"] || [lang isEqualToString:@"so"] ||
       [lang isEqualToString:@"sq"] || [lang isEqualToString:@"ca"] ||
       [lang isEqualToString:@"gl"] || [lang isEqualToString:@"eu"] ||
       [lang isEqualToString:@"cy"] || [lang isEqualToString:@"ga"] ||
       [lang isEqualToString:@"gd"] || [lang isEqualToString:@"is"] ||
       [lang isEqualToString:@"mt"] || [lang isEqualToString:@"la"])
      return @"Latn";
   return nil;
}

static BOOL EdenIsAlphaStr(NSString *s, NSUInteger len) {
   NSUInteger i;
   if ([s length] != len) return NO;
   for (i = 0; i < len; i++) {
      unichar c = [s characterAtIndex:i];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return NO;
   }
   return YES;
}

static BOOL EdenIsDigitsStr(NSString *s, NSUInteger len) {
   NSUInteger i;
   if ([s length] != len) return NO;
   for (i = 0; i < len; i++) {
      unichar c = [s characterAtIndex:i];
      if (c < '0' || c > '9') return NO;
   }
   return YES;
}

typedef struct {
   NSString *identifier; /* canonical POSIX-style identifier */
   NSString *language;
   NSString *script;     /* retained script (nil if dropped/absent) */
   NSString *explicitScript;
   NSString *country;
   NSString *suffix;     /* "@..." or nil */
   NSMutableArray *variants;
} EdenLocaleParts;

static EdenLocaleParts EdenParseLocaleIdentifier(NSString *identifier) {
   EdenLocaleParts r;
   memset(&r, 0, sizeof(r));
   if (identifier == nil) identifier = @"";
   NSRange at = [identifier rangeOfString:@"@"];
   NSString *body = identifier;
   if (at.location != NSNotFound) {
      body = [identifier substringToIndex:at.location];
      r.suffix = [identifier substringFromIndex:at.location];
   }
   r.variants = [NSMutableArray array];
   if ([body length] == 0) {
      r.identifier = identifier ? identifier : @"";
      r.language = @"";
      return r;
   }
   /* POSIX charset suffix (de_DE.UTF-8): not a locale component, but kept
      in the identifier. Host: de_DE.UTF-8 still yields country DE. */
   NSString *dotSuffix = @"";
   NSRange dot = [body rangeOfString:@"."];
   if (dot.location != NSNotFound) {
      dotSuffix = [body substringFromIndex:dot.location];
      body = [body substringToIndex:dot.location];
   }
   BOOL hyphen = [body rangeOfString:@"_"].location == NSNotFound &&
                 [body rangeOfString:@"-"].location != NSNotFound;
   NSArray *parts = [body componentsSeparatedByString:(hyphen ? @"-" : @"_")];
   if ([parts count] == 0 || [[parts objectAtIndex:0] length] == 0) {
      r.language = @"";
      r.identifier = identifier;
      return r;
   }
   r.language = [[parts objectAtIndex:0] lowercaseString];
   NSUInteger i;
   for (i = 1; i < [parts count]; i++) {
      NSString *p = [parts objectAtIndex:i];
      if ([p length] == 0) continue;
      if (r.explicitScript == nil && r.country == nil && EdenIsAlphaStr(p, 4)) {
         r.explicitScript = [[[p substringToIndex:1] uppercaseString]
             stringByAppendingString:[[p substringFromIndex:1] lowercaseString]];
         r.script = r.explicitScript;
      } else if (r.country == nil && ([p length] == 2 && EdenIsAlphaStr(p, 2)) ||
                 EdenIsDigitsStr(p, 3)) {
         if (r.country == nil) r.country = [p uppercaseString];
         else [r.variants addObject:p];
      } else {
         [r.variants addObject:p];
      }
   }
   if (r.script != nil && !hyphen) {
      NSString *def = EdenLocaleDefaultScript(r.language, r.country);
      if (def != nil && [def isEqualToString:r.script]) r.script = nil;
   }
   NSMutableString *ms = [NSMutableString stringWithString:r.language];
   if (r.script != nil) [ms appendFormat:@"-%@", r.script];
   if (r.country != nil)
      [ms appendFormat:@"%@%@", hyphen ? @"-" : @"_", r.country];
   for (NSString *v in r.variants) [ms appendFormat:@"%@%@", hyphen ? @"-" : @"_", v];
   [ms appendString:dotSuffix];
   if (r.suffix != nil) [ms appendString:r.suffix];
   r.identifier = ms;
   return r;
}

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
   return [self currentLocale];
}

+localeWithLocaleIdentifier:(NSString *)identifier {
   return [[[self alloc] initWithLocaleIdentifier:identifier] autorelease];
}

+(NSArray *)availableLocaleIdentifiers {
   /* Every locale this build's ICU data can construct (host: 1034 ids). */
   NSMutableArray *result=[NSMutableArray array];
   int32_t i=0;
   const char *ident;
   while((ident=uloc_getAvailable(i++)) != NULL)
      [result addObject:[NSString stringWithUTF8String:ident]];
   return result;
}

+(NSString *)canonicalLocaleIdentifierFromString:(NSString *)string {
   if (string == nil) return nil;
   return EdenParseLocaleIdentifier(string).identifier;
}

+(NSString *)canonicalLanguageIdentifierFromString:(NSString *)string {
   if (string == nil) return nil;
   EdenLocaleParts p = EdenParseLocaleIdentifier(string);
   if ([p.language length] == 0) return @"";
   NSString *script = p.explicitScript;
   if (script == nil && p.country != nil) {
      NSString *byCountry = EdenLocaleDefaultScript(p.language, p.country);
      NSString *byLanguage = EdenLocaleDefaultScript(p.language, nil);
      if (byCountry != nil && ![byCountry isEqualToString:byLanguage])
         script = byCountry; /* host: zh_TW -> zh-Hant, sr_RS -> sr-RS */
   }
   NSMutableString *ms = [NSMutableString stringWithString:p.language];
   if (script != nil) [ms appendFormat:@"-%@", script];
   if (p.country != nil) [ms appendFormat:@"-%@", p.country];
   for (NSString *v in p.variants) [ms appendFormat:@"-%@", v];
   if (p.suffix != nil) [ms appendString:p.suffix];
   return ms;
}

static NSDictionary *EdenLocaleSuffixPairs(NSString *suffix) {
   NSMutableDictionary *d = [NSMutableDictionary dictionary];
   if ([suffix length] == 0) return d;
   NSString *body = [suffix hasPrefix:@"@"] ? [suffix substringFromIndex:1] : suffix;
   for (NSString *pair in [body componentsSeparatedByString:@";"]) {
      NSRange eq = [pair rangeOfString:@"="];
      if (eq.location == NSNotFound) {
         if ([pair length] > 0) [d setObject:@"" forKey:pair];
      } else {
         [d setObject:[pair substringFromIndex:eq.location + 1]
              forKey:[pair substringToIndex:eq.location]];
      }
   }
   return d;
}

+(NSDictionary *)componentsFromLocaleIdentifier:(NSString *)identifier {
   if (identifier == nil) return [NSDictionary dictionary];
   EdenLocaleParts p = EdenParseLocaleIdentifier(identifier);
   NSMutableDictionary *d = [NSMutableDictionary dictionary];
   if ([p.language length] > 0)
      [d setObject:p.language forKey:NSLocaleLanguageCode];
   if (p.explicitScript != nil)
      [d setObject:p.explicitScript forKey:NSLocaleScriptCode];
   if (p.country != nil)
      [d setObject:p.country forKey:NSLocaleCountryCode];
   if ([p.variants count] > 0)
      [d setObject:[p.variants componentsJoinedByString:@"_"] forKey:NSLocaleVariantCode];
   for (id k in EdenLocaleSuffixPairs(p.suffix))
      [d setObject:[EdenLocaleSuffixPairs(p.suffix) objectForKey:k] forKey:k];
   return d;
}

+(NSString *)localeIdentifierFromComponents:(NSDictionary *)components {
   /* Host probe: positional slots are kept even when empty ("_DE",
      "de__1901"); extra keys become "@key=value" suffixes. */
   NSMutableString *result=[NSMutableString string];
   NSString *language=[components objectForKey:NSLocaleLanguageCode];
   NSString *script=[components objectForKey:NSLocaleScriptCode];
   NSString *country=[components objectForKey:NSLocaleCountryCode];
   NSString *variant=[components objectForKey:NSLocaleVariantCode];
   [result appendString:language ? language : @""];
   if (script != nil || variant != nil)
      [result appendFormat:@"_%@", script ? script : @""];
   if (country != nil || variant != nil)
      [result appendFormat:@"_%@", country ? country : @""];
   if (variant != nil)
      [result appendFormat:@"_%@", variant];
   NSArray *keys=[[components allKeys] sortedArrayUsingSelector:@selector(compare:)];
   for (NSString *key in keys) {
      if ([key isEqual:NSLocaleLanguageCode] || [key isEqual:NSLocaleScriptCode] ||
          [key isEqual:NSLocaleCountryCode] || [key isEqual:NSLocaleVariantCode])
         continue;
      id value=[components objectForKey:key];
      if ([key isEqual:NSLocaleCalendar]) {
         if ([value isKindOfClass:[NSCalendar class]])
            value=[value calendarIdentifier];
         /* Gregorian is the default calendar: Apple omits it (host
            probe out/F167/qprobe fromComps=[fr_CA]). */
         if ([value isEqualToString:@"gregorian"])
            continue;
         [result appendFormat:@"@calendar=%@", value];
      } else {
         [result appendFormat:@"@%@=%@", [key lowercaseString], value];
      }
   }
   return result;
}

+(NSArray *)ISOCountryCodes {
   const char * const *codes=uloc_getISOCountries();
   NSMutableArray *result=[NSMutableArray array];
   int i;
   for (i=0; codes[i] != NULL; i++)
      [result addObject:[NSString stringWithUTF8String:codes[i]]];
   return result;
}

+(NSArray *)ISOLanguageCodes {
   const char * const *codes=uloc_getISOLanguages();
   NSMutableArray *result=[NSMutableArray array];
   int i;
   for (i=0; codes[i] != NULL; i++)
      [result addObject:[NSString stringWithUTF8String:codes[i]]];
   return result;
}

+(NSArray *)ISOCurrencyCodes {
   UErrorCode status=U_ZERO_ERROR;
   UEnumeration *all=ucurr_openISOCurrencies(UCURR_ALL,&status);
   NSMutableArray *result=[NSMutableArray array];
   const char *code;
   int32_t length;
   if(U_SUCCESS(status) && all != NULL) {
      while((code=uenum_next(all,&length,&status)) != NULL)
         [result addObject:[NSString stringWithUTF8String:code]];
      uenum_close(all);
   }
   return result;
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

	EdenLocaleParts parsed = EdenParseLocaleIdentifier(identifier);
	NSString *language = parsed.language;
	NSString *canonicalIdentifier = parsed.identifier;

	NSMutableDictionary *localeInfo = [NSMutableDictionary dictionaryWithObjectsAndKeys:
									   canonicalIdentifier, NSLocaleIdentifier,
									   language, NSLocaleLanguageCode,
									   nil
									   ];
	if (parsed.country != nil)
		[localeInfo setObject:parsed.country forKey:NSLocaleCountryCode];
	if (parsed.script != nil)
		[localeInfo setObject:parsed.script forKey:NSLocaleScriptCode];
	if ([parsed.variants count] > 0)
		[localeInfo setObject:[parsed.variants componentsJoinedByString:@"_"] forKey:NSLocaleVariantCode];
	
	if([[self class] respondsToSelector:@selector(_platformLocaleAdditionalDescriptionForIdentifier:)]) {
		// Use any platform specific method to fill the locale info if one is defined
		NSDictionary *info = [[self class] performSelector:@selector(_platformLocaleAdditionalDescriptionForIdentifier:) withObject:identifier];
		[localeInfo addEntriesFromDictionary:info];
	} else {
		// Else use setlocale & localeconv to try to get some locale info
		char *currentLocale = setlocale(LC_ALL, NULL);
		const char *wanted = [parsed.identifier UTF8String];
		NSString *wantedUTF8 = [NSString stringWithFormat:@"%s.UTF-8", wanted];
		if (setlocale(LC_ALL, [wantedUTF8 UTF8String]) == NULL &&
		    setlocale(LC_ALL, wanted) == NULL) {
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
	/* libc may have no locale data for the identifier (guest de_DE):
	   ICU supplies the host-pinned values (de_DE -> EUR, €, ",", "."). */
	{
		UErrorCode status = U_ZERO_ERROR;
		UChar codeBuf[8], textBuf[64];
		int32_t codeLen = 0, n = 0;
		const char *loc = [canonicalIdentifier UTF8String];
		NSString *code = [localeInfo objectForKey:NSLocaleCurrencyCode];
		if (code == nil) {
			codeLen = ucurr_forLocale(loc, codeBuf, 8, &status);
			if (U_SUCCESS(status) && codeLen > 0) {
				code = [NSString stringWithCharacters:codeBuf length:codeLen];
				[localeInfo setObject:code forKey:NSLocaleCurrencyCode];
			}
		} else if ((codeLen = (int32_t)strlen([code UTF8String])) < 8) {
			u_charsToUChars([code UTF8String], codeBuf, codeLen);
		}
		if (codeLen > 0 && [localeInfo objectForKey:NSLocaleCurrencySymbol] == nil) {
			UBool isChoice = NO;
			int32_t len = 0;
			const UChar *name;
			status = U_ZERO_ERROR;
			name = ucurr_getName(codeBuf, loc, UCURR_SYMBOL_NAME, &isChoice, &len, &status);
			if (U_SUCCESS(status) && name && len > 0)
				[localeInfo setObject:[NSString stringWithCharacters:name length:len]
					forKey:NSLocaleCurrencySymbol];
		}
		if ([localeInfo objectForKey:NSLocaleDecimalSeparator] == nil ||
		    [localeInfo objectForKey:NSLocaleGroupingSeparator] == nil) {
			UNumberFormat *fmt;
			status = U_ZERO_ERROR;
			fmt = unum_open(UNUM_DECIMAL, NULL, 0, loc, NULL, &status);
			if (U_SUCCESS(status) && fmt) {
				if ([localeInfo objectForKey:NSLocaleDecimalSeparator] == nil) {
					status = U_ZERO_ERROR;
					n = unum_getSymbol(fmt, UNUM_DECIMAL_SEPARATOR_SYMBOL, textBuf, 64, &status);
					if (U_SUCCESS(status) && n > 0)
						[localeInfo setObject:[NSString stringWithCharacters:textBuf length:n]
							forKey:NSLocaleDecimalSeparator];
				}
				if ([localeInfo objectForKey:NSLocaleGroupingSeparator] == nil) {
					status = U_ZERO_ERROR;
					n = unum_getSymbol(fmt, UNUM_GROUPING_SEPARATOR_SYMBOL, textBuf, 64, &status);
					if (U_SUCCESS(status) && n > 0)
						[localeInfo setObject:[NSString stringWithCharacters:textBuf length:n]
							forKey:NSLocaleGroupingSeparator];
				}
				unum_close(fmt);
			}
		}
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
	/* Host-pinned (F155 locale3): en_US currency/collation/measurement. */
	if ([localeInfo objectForKey:NSLocaleCurrencyCode] == nil &&
	    parsed.country != nil) {
		NSString *cc = nil;
		if ([parsed.country isEqualToString:@"US"]) cc = @"USD";
		if (cc != nil) [localeInfo setObject:cc forKey:NSLocaleCurrencyCode];
	}
	if ([localeInfo objectForKey:NSLocaleCollationIdentifier] == nil)
		[localeInfo setObject:@"standard" forKey:NSLocaleCollationIdentifier];
	/* Apple's data uses the narrow yen sign where ICU has the fullwidth one
	   (host probe out/F167/locprobe2: ja_JP and zh_CN both U+00A5). */
	if ([[localeInfo objectForKey:NSLocaleCurrencySymbol] isEqualToString:@"\uffe5"])
		[localeInfo setObject:@"\u00a5" forKey:NSLocaleCurrencySymbol];
	if ([localeInfo objectForKey:NSLocaleCurrencySymbol] == nil)
		[localeInfo setObject:@"\u00a4" forKey:NSLocaleCurrencySymbol];
	if ([localeInfo objectForKey:NSLocaleMeasurementSystem] == nil &&
	    parsed.country != nil) {
		/* host probe: US -> U.S., GB -> U.K., metric countries -> Metric */
		if ([parsed.country isEqualToString:@"US"])
			[localeInfo setObject:@"U.S." forKey:NSLocaleMeasurementSystem];
		else if ([parsed.country isEqualToString:@"GB"])
			[localeInfo setObject:@"U.K." forKey:NSLocaleMeasurementSystem];
		else if ([[localeInfo objectForKey:NSLocaleUsesMetricSystem] boolValue])
			[localeInfo setObject:@"Metric" forKey:NSLocaleMeasurementSystem];
	}
	if ([localeInfo objectForKey:NSLocaleCalendar] == nil) {
		NSCalendar *calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSGregorianCalendar];
		[localeInfo setObject:calendar forKey:NSLocaleCalendar];
		[calendar release];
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

-(BOOL)isEqual:other {
   if (self == other) return YES;
   if (![other isKindOfClass:[NSLocale class]]) return NO;
   return [[self localeIdentifier] isEqual:[other localeIdentifier]];
}

-(NSUInteger)hash {
   return [[self localeIdentifier] hash];
}

-(NSString *)localeIdentifier {
   return [_locale objectForKey:NSLocaleIdentifier];
}

-objectForKey:key {
   return [_locale objectForKey:key];
}

-(NSString *)displayNameForKey:key value:value {
   if ([value isKindOfClass:[NSString class]]) {
      NSString *lang = [_locale objectForKey:NSLocaleLanguageCode];
      if (lang == nil) lang = @"en";
      UErrorCode status = U_ZERO_ERROR;
      UChar buf[256];
      int32_t n = 0;
      if ([key isEqualToString:NSLocaleIdentifier]) {
         n = uloc_getDisplayName([value UTF8String], [lang UTF8String], buf, 256, &status);
         if (U_SUCCESS(status) && n > 0) return [NSString stringWithCharacters:buf length:n];
         return nil;
      }
      if ([key isEqualToString:NSLocaleLanguageCode]) {
         n = uloc_getDisplayLanguage([value UTF8String], [lang UTF8String], buf, 256, &status);
         if (U_SUCCESS(status) && n > 0) return [NSString stringWithCharacters:buf length:n];
         return nil;
      }
      if ([key isEqualToString:NSLocaleScriptCode]) {
         n = uloc_getDisplayScript([value UTF8String], [lang UTF8String], buf, 256, &status);
         if (U_SUCCESS(status) && n > 0) return [NSString stringWithCharacters:buf length:n];
         return nil;
      }
      if ([key isEqualToString:NSLocaleCalendar]) {
         if ([value isEqualToString:@"gregorian"]) return @"Gregorian Calendar";
         n = uloc_getDisplayKeywordValue([lang UTF8String], "calendar", [lang UTF8String], buf, 256, &status);
         if (U_SUCCESS(status) && n > 0) return [NSString stringWithCharacters:buf length:n];
         return nil;
      }
      if ([key isEqualToString:NSLocaleCurrencyCode]) {
         if ([value isEqualToString:@"USD"]) return @"US Dollar";
         if ([value isEqualToString:@"EUR"]) return @"Euro";
         return nil;
      }
   }
   /* Host: country display names in the locale's language (en_US table
      generated from a host probe, NSLocaleCountryNames.inc). */
   if ([key isEqualToString:NSLocaleCountryCode] && [value isKindOfClass:[NSString class]]) {
      NSString *language = [_locale objectForKey:NSLocaleLanguageCode];
      if (language == nil || [language hasPrefix:@"en"]) {
         const char *p = EdenCountryNamesTSV;
         while (*p) {
            const char *tab = strchr(p, '\t');
            const char *nl = tab ? strchr(tab, '\n') : NULL;
            if (tab == NULL || nl == NULL) break;
            if ((NSUInteger)(tab - p) == [value length] &&
                strncmp(p, [value UTF8String], tab - p) == 0)
               return [[NSString alloc] initWithBytes:tab + 1 length:(NSUInteger)(nl - tab - 1)
                                            encoding:NSUTF8StringEncoding];
            p = nl + 1;
         }
      }
      return nil;
   }
   NSUnimplementedMethod();
   return nil;
}

-(NSString *)description
{
	return [NSString stringWithFormat:@"<%@:%p %@>", [self class], self, _locale];
}
@end
