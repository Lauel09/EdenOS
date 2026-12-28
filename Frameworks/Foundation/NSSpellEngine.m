//
//  NSSpellEngine.m
//  Foundation
//
//  Created by Christopher Lloyd on 8/23/11.
//  Copyright 2011 __MyCompanyName__. All rights reserved.
//

#import <Foundation/NSSpellEngine.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSMutableSet.h>
#import <Foundation/NSString.h>

@implementation NSSpellEngine

static NSMutableArray *_allSpellEngines=nil;

+(void)initialize {
   if(self==[NSSpellEngine class]){

    NSArray *allPaths=[[NSBundle bundleForClass:self] pathsForResourcesOfType:@"spellEngine" inDirectory:nil];
    int      i,count=[allPaths count];

    _allSpellEngines=[[NSMutableArray alloc] init];

    for(i=0;i<count;i++){
     NSString *path=[allPaths objectAtIndex:i];
     NSBundle *check=[NSBundle bundleWithPath:path];
     Class     cls=[check principalClass];
     //unused
     //NSArray  *engines=[cls spellEngines];

     [_allSpellEngines addObjectsFromArray:[cls spellEngines]];
    }
   }
}

static NSSpellEngine *_defaultSpellEngine=nil;

+(NSArray *)allSpellEngines {
   if (_allSpellEngines == nil) {
      _allSpellEngines = [[NSMutableArray alloc] init];
   }
   if ([_allSpellEngines count] == 0) {
      if (_defaultSpellEngine == nil) {
         _defaultSpellEngine = [[NSSpellEngine alloc] init];
      }
      return [NSArray arrayWithObject:_defaultSpellEngine];
   }
   return _allSpellEngines;
}

+(NSArray *)spellEngines {
   return nil;
}

-(NSString *)vendor {
   return @"EdenOS";
}

-(NSArray *)languages {
   return [NSArray array];
}

-(NSRange)checkGrammarInString:(NSString *)string language:(NSString *)language details:(NSArray **)outDetails {
   (void)string; (void)language;
   if (outDetails != NULL) *outDetails = nil;
   return NSMakeRange(0,0);
}

-(NSArray *)checkString:(NSString *)stringToCheck offset:(NSUInteger)offset types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary *)options orthography:(NSOrthography *)orthography wordCount:(NSInteger *)wordCount {
   (void)stringToCheck; (void)offset; (void)checkingTypes; (void)options; (void)orthography;
   if (wordCount != NULL) *wordCount = 0;
   return [NSArray array];
}

static NSMutableDictionary *_learnedWordsByLanguage = nil;
static NSMutableDictionary *_forgottenWordsByLanguage = nil;

static void NSSpellEngineRecordWord(NSString *word, NSString *language, BOOL learned) {
   if (word == nil)
      return;
   NSString *key = language ? language : @"";
   NSString *normalized = [word lowercaseString];
   NSMutableDictionary **learnedMap = &_learnedWordsByLanguage;
   NSMutableDictionary **forgottenMap = &_forgottenWordsByLanguage;
   if (*learnedMap == nil)
      *learnedMap = [[NSMutableDictionary alloc] init];
   if (*forgottenMap == nil)
      *forgottenMap = [[NSMutableDictionary alloc] init];
   NSMutableDictionary *addTo = learned ? *learnedMap : *forgottenMap;
   NSMutableDictionary *removeFrom = learned ? *forgottenMap : *learnedMap;
   NSMutableSet *addSet = [addTo objectForKey:key];
   if (addSet == nil) {
      addSet = [NSMutableSet set];
      [addTo setObject:addSet forKey:key];
   }
   [addSet addObject:normalized];
   [[removeFrom objectForKey:key] removeObject:normalized];
}

-(void)didForgetWord:(NSString *)word inLanguage:(NSString *)language {
   NSSpellEngineRecordWord(word, language, NO);
}

-(void)didLearnWord:(NSString *)word inLanguage:(NSString *)language {
   NSSpellEngineRecordWord(word, language, YES);
}

-(BOOL)hasLearnedWord:(NSString *)word inLanguage:(NSString *)language {
   if (word == nil)
      return NO;
   NSString *key = language ? language : @"";
   return [[_learnedWordsByLanguage objectForKey:key] containsObject:[word lowercaseString]];
}

-(BOOL)hasForgottenWord:(NSString *)word inLanguage:(NSString *)language {
   if (word == nil)
      return NO;
   NSString *key = language ? language : @"";
   return [[_forgottenWordsByLanguage objectForKey:key] containsObject:[word lowercaseString]];
}

-(NSRange)findMisspelledWordInString:(NSString *)stringToCheck language:(NSString *)language wordCount:(NSInteger *)wordCount countOnly:(BOOL)countOnly {
   (void)stringToCheck; (void)language; (void)countOnly;
   if (wordCount != NULL) *wordCount = 0;
   return NSMakeRange(NSNotFound,0);
}

-(NSArray *)suggestCompletionsForPartialWordRange:(NSRange)range inString:(NSString *)string language:(NSString *)language {
   (void)range; (void)string; (void)language;
   return [NSArray array];
}

-(NSArray *)suggestGuessesForWord:(NSString *)word inLanguage:(NSString *)language {
   (void)word; (void)language;
   return [NSArray array];
}

-(NSRange)spellServer:(NSSpellServer *)sender checkGrammarInString:(NSString *)string language:(NSString *)language details:(NSArray **)outDetails {
   return [self checkGrammarInString:string language:language details:outDetails];
}

-(NSArray *)spellServer:(NSSpellServer *)sender checkString:(NSString *)stringToCheck offset:(NSUInteger)offset types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary *)options orthography:(NSOrthography *)orthography wordCount:(NSInteger *)wordCount {
   return [self checkString:stringToCheck offset:offset types:checkingTypes options:options orthography:orthography wordCount:wordCount];
}

-(void)spellServer:(NSSpellServer *)sender didForgetWord:(NSString *)word inLanguage:(NSString *)language {
   return [self didForgetWord:word inLanguage:language];
}

-(void)spellServer:(NSSpellServer *)sender didLearnWord:(NSString *)word inLanguage:(NSString *)language {
   return [self didLearnWord:word inLanguage:language];
}

-(NSRange)spellServer:(NSSpellServer *)sender findMisspelledWordInString:(NSString *)stringToCheck language:(NSString *)language wordCount:(NSInteger *)wordCount countOnly:(BOOL)countOnly {
   return [self findMisspelledWordInString:stringToCheck language:language wordCount:wordCount countOnly:countOnly];
}

-(NSArray *)spellServer:(NSSpellServer *)sender suggestCompletionsForPartialWordRange:(NSRange)range inString:(NSString *)string language:(NSString *)language {
   return [self suggestCompletionsForPartialWordRange:range inString:string language:language];
}

-(NSArray *)spellServer:(NSSpellServer *)sender suggestGuessesForWord:(NSString *)word inLanguage:(NSString *)language {
   return [self suggestGuessesForWord:word inLanguage:language];
}

@end
