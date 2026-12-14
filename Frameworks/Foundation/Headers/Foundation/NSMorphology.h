/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSMorphology: API per macOS SDK Foundation/NSMorphology.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>

#ifndef NS_ENUM
#define NS_ENUM(_type, _name) enum _name:_type _name; enum _name : _type
#endif

typedef NS_ENUM(NSInteger, NSGrammaticalGender) {
    NSGrammaticalGenderNotSet = 0,
    NSGrammaticalGenderFeminine,
    NSGrammaticalGenderMasculine,
    NSGrammaticalGenderNeuter,
};

typedef NS_ENUM(NSInteger, NSGrammaticalPartOfSpeech) {
    NSGrammaticalPartOfSpeechNotSet = 0,
    NSGrammaticalPartOfSpeechDeterminer,
    NSGrammaticalPartOfSpeechPronoun,
    NSGrammaticalPartOfSpeechLetter,
    NSGrammaticalPartOfSpeechAdverb,
    NSGrammaticalPartOfSpeechParticle,
    NSGrammaticalPartOfSpeechAdjective,
    NSGrammaticalPartOfSpeechAdposition,
    NSGrammaticalPartOfSpeechVerb,
    NSGrammaticalPartOfSpeechNoun,
    NSGrammaticalPartOfSpeechConjunction,
    NSGrammaticalPartOfSpeechNumeral,
    NSGrammaticalPartOfSpeechInterjection,
    NSGrammaticalPartOfSpeechPreposition,
    NSGrammaticalPartOfSpeechAbbreviation,
};

typedef NS_ENUM(NSInteger, NSGrammaticalNumber) {
    NSGrammaticalNumberNotSet = 0,
    NSGrammaticalNumberSingular,
    NSGrammaticalNumberZero,
    NSGrammaticalNumberPlural,
    NSGrammaticalNumberPluralTwo,
    NSGrammaticalNumberPluralFew,
    NSGrammaticalNumberPluralMany,
};

typedef NS_ENUM(NSInteger, NSGrammaticalCase) {
    NSGrammaticalCaseNotSet = 0,
    NSGrammaticalCaseNominative,
    NSGrammaticalCaseAccusative,
    NSGrammaticalCaseDative,
    NSGrammaticalCaseGenitive,
    NSGrammaticalCasePrepositional,
    NSGrammaticalCaseAblative,
    NSGrammaticalCaseAdessive,
    NSGrammaticalCaseAllative,
    NSGrammaticalCaseElative,
    NSGrammaticalCaseIllative,
    NSGrammaticalCaseEssive,
    NSGrammaticalCaseInessive,
    NSGrammaticalCaseLocative,
    NSGrammaticalCaseTranslative,
};

typedef NS_ENUM(NSInteger, NSGrammaticalPronounType) {
    NSGrammaticalPronounTypeNotSet = 0,
    NSGrammaticalPronounTypePersonal,
    NSGrammaticalPronounTypeReflexive,
    NSGrammaticalPronounTypePossessive,
};

typedef NS_ENUM(NSInteger, NSGrammaticalPerson) {
    NSGrammaticalPersonNotSet = 0,
    NSGrammaticalPersonFirst,
    NSGrammaticalPersonSecond,
    NSGrammaticalPersonThird,
};

typedef NS_ENUM(NSInteger, NSGrammaticalDetermination) {
    NSGrammaticalDeterminationNotSet = 0,
    NSGrammaticalDeterminationIndependent,
    NSGrammaticalDeterminationDependent,
};

typedef NS_ENUM(NSInteger, NSGrammaticalDefiniteness) {
    NSGrammaticalDefinitenessNotSet = 0,
    NSGrammaticalDefinitenessIndefinite,
    NSGrammaticalDefinitenessDefinite,
};

@class NSMorphologyCustomPronoun;
@class NSError;

@interface NSMorphology : NSObject <NSCopying, NSSecureCoding> {
    NSGrammaticalGender _grammaticalGender;
    NSGrammaticalPartOfSpeech _partOfSpeech;
    NSGrammaticalNumber _number;
    NSGrammaticalCase _grammaticalCase;
    NSGrammaticalDetermination _determination;
    NSGrammaticalPerson _grammaticalPerson;
    NSGrammaticalPronounType _pronounType;
    NSGrammaticalDefiniteness _definiteness;
    NSMutableDictionary *_customPronouns;
}

@property (nonatomic) NSGrammaticalGender grammaticalGender;
@property (nonatomic) NSGrammaticalPartOfSpeech partOfSpeech;
@property (nonatomic) NSGrammaticalNumber number;
@property (nonatomic) NSGrammaticalCase grammaticalCase;
@property (nonatomic) NSGrammaticalDetermination determination;
@property (nonatomic) NSGrammaticalPerson grammaticalPerson;
@property (nonatomic) NSGrammaticalPronounType pronounType;
@property (nonatomic) NSGrammaticalDefiniteness definiteness;

@property (readonly, getter=isUnspecified) BOOL unspecified;
@property (class, readonly) NSMorphology *userMorphology;

- (NSMorphologyCustomPronoun *)customPronounForLanguage:(NSString *)language;
- (BOOL)setCustomPronoun:(NSMorphologyCustomPronoun *)features forLanguage:(NSString *)language error:(NSError **)error;

@end

@interface NSMorphologyPronoun : NSObject <NSCopying, NSSecureCoding> {
    NSString *_pronoun;
    NSMorphology *_morphology;
    NSMorphology *_dependentMorphology;
}

- (instancetype)initWithPronoun:(NSString *)pronoun
                     morphology:(NSMorphology *)morphology
            dependentMorphology:(NSMorphology *)dependentMorphology;

@property (readonly, copy) NSString *pronoun;
@property (readonly, copy) NSMorphology *morphology;
@property (readonly, copy) NSMorphology *dependentMorphology;

@end

@interface NSMorphologyCustomPronoun : NSObject <NSCopying, NSSecureCoding> {
    NSString *_subjectForm;
    NSString *_objectForm;
    NSString *_possessiveForm;
    NSString *_possessiveAdjectiveForm;
    NSString *_reflexiveForm;
}

+ (BOOL)isSupportedForLanguage:(NSString *)language;
+ (NSArray *)requiredKeysForLanguage:(NSString *)language;

@property (copy) NSString *subjectForm;
@property (copy) NSString *objectForm;
@property (copy) NSString *possessiveForm;
@property (copy) NSString *possessiveAdjectiveForm;
@property (copy) NSString *reflexiveForm;

@end
