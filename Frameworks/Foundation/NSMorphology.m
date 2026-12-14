/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSMorphology: clean-room from the public SDK header and en_US host
   behaviour probes (tools/tests/F42-probe/morphology.m golden). */
#import <Foundation/NSMorphology.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSError.h>

static NSString *F42PrimaryLanguage(NSString *language) {
    if (![language isKindOfClass:[NSString class]] || [language length] == 0) return nil;
    NSString *lower = [language lowercaseString];
    NSRange dash = [lower rangeOfString:@"-"];
    NSRange underscore = [lower rangeOfString:@"_"];
    NSUInteger end = [lower length];
    if (dash.location != NSNotFound && dash.location < end) end = dash.location;
    if (underscore.location != NSNotFound && underscore.location < end) end = underscore.location;
    if (end == 0) return nil;
    return [lower substringToIndex:end];
}

static BOOL F42CustomPronounsSupported(NSString *language) {
    NSString *primary = F42PrimaryLanguage(language);
    return primary != nil && [primary isEqualToString:@"en"];
}

static NSString *F42GenderName(NSGrammaticalGender value) {
    switch (value) {
        case NSGrammaticalGenderFeminine: return @"Feminine";
        case NSGrammaticalGenderMasculine: return @"Masculine";
        case NSGrammaticalGenderNeuter: return @"Neuter";
        default: return @"NotSet";
    }
}

static NSString *F42PartOfSpeechName(NSGrammaticalPartOfSpeech value) {
    switch (value) {
        case NSGrammaticalPartOfSpeechDeterminer: return @"Determiner";
        case NSGrammaticalPartOfSpeechPronoun: return @"Pronoun";
        case NSGrammaticalPartOfSpeechLetter: return @"Letter";
        case NSGrammaticalPartOfSpeechAdverb: return @"Adverb";
        case NSGrammaticalPartOfSpeechParticle: return @"Particle";
        case NSGrammaticalPartOfSpeechAdjective: return @"Adjective";
        case NSGrammaticalPartOfSpeechAdposition: return @"Adposition";
        case NSGrammaticalPartOfSpeechVerb: return @"Verb";
        case NSGrammaticalPartOfSpeechNoun: return @"Noun";
        case NSGrammaticalPartOfSpeechConjunction: return @"Conjunction";
        case NSGrammaticalPartOfSpeechNumeral: return @"Numeral";
        case NSGrammaticalPartOfSpeechInterjection: return @"Interjection";
        case NSGrammaticalPartOfSpeechPreposition: return @"Preposition";
        case NSGrammaticalPartOfSpeechAbbreviation: return @"Abbreviation";
        default: return @"NotSet";
    }
}

static NSString *F42NumberName(NSGrammaticalNumber value) {
    switch (value) {
        case NSGrammaticalNumberSingular: return @"Singular";
        case NSGrammaticalNumberZero: return @"Zero";
        case NSGrammaticalNumberPlural: return @"Plural";
        case NSGrammaticalNumberPluralTwo: return @"PluralTwo";
        case NSGrammaticalNumberPluralFew: return @"PluralFew";
        case NSGrammaticalNumberPluralMany: return @"PluralMany";
        default: return @"NotSet";
    }
}

static NSString *F42CaseName(NSGrammaticalCase value) {
    switch (value) {
        case NSGrammaticalCaseNominative: return @"Nominative";
        case NSGrammaticalCaseAccusative: return @"Accusative";
        case NSGrammaticalCaseDative: return @"Dative";
        case NSGrammaticalCaseGenitive: return @"Genitive";
        case NSGrammaticalCasePrepositional: return @"Prepositional";
        case NSGrammaticalCaseAblative: return @"Ablative";
        case NSGrammaticalCaseAdessive: return @"Adessive";
        case NSGrammaticalCaseAllative: return @"Allative";
        case NSGrammaticalCaseElative: return @"Elative";
        case NSGrammaticalCaseIllative: return @"Illative";
        case NSGrammaticalCaseEssive: return @"Essive";
        case NSGrammaticalCaseInessive: return @"Inessive";
        case NSGrammaticalCaseLocative: return @"Locative";
        case NSGrammaticalCaseTranslative: return @"Translative";
        default: return @"NotSet";
    }
}

static NSString *F42DeterminationName(NSGrammaticalDetermination value) {
    switch (value) {
        case NSGrammaticalDeterminationIndependent: return @"Independent";
        case NSGrammaticalDeterminationDependent: return @"Dependent";
        default: return @"NotSet";
    }
}

static NSString *F42PersonName(NSGrammaticalPerson value) {
    switch (value) {
        case NSGrammaticalPersonFirst: return @"First";
        case NSGrammaticalPersonSecond: return @"Second";
        case NSGrammaticalPersonThird: return @"Third";
        default: return @"NotSet";
    }
}

static NSString *F42PronounTypeName(NSGrammaticalPronounType value) {
    switch (value) {
        case NSGrammaticalPronounTypePersonal: return @"Personal";
        case NSGrammaticalPronounTypeReflexive: return @"Reflexive";
        case NSGrammaticalPronounTypePossessive: return @"Possessive";
        default: return @"NotSet";
    }
}

static NSString *F42DefinitenessName(NSGrammaticalDefiniteness value) {
    switch (value) {
        case NSGrammaticalDefinitenessIndefinite: return @"Indefinite";
        case NSGrammaticalDefinitenessDefinite: return @"Definite";
        default: return @"NotSet";
    }
}

static NSString *F42CopyString(NSString *value) {
    return value != nil ? [value copy] : nil;
}

static void F42SetCopiedString(NSString **ivar, NSString *value) {
    NSString *old = *ivar;
    *ivar = F42CopyString(value);
    [old release];
}

@implementation NSMorphology

- (void)dealloc {
    [_customPronouns release];
    [super dealloc];
}

- (NSGrammaticalGender)grammaticalGender { return _grammaticalGender; }
- (void)setGrammaticalGender:(NSGrammaticalGender)value { _grammaticalGender = value; }
- (NSGrammaticalPartOfSpeech)partOfSpeech { return _partOfSpeech; }
- (void)setPartOfSpeech:(NSGrammaticalPartOfSpeech)value { _partOfSpeech = value; }
- (NSGrammaticalNumber)number { return _number; }
- (void)setNumber:(NSGrammaticalNumber)value { _number = value; }
- (NSGrammaticalCase)grammaticalCase { return _grammaticalCase; }
- (void)setGrammaticalCase:(NSGrammaticalCase)value { _grammaticalCase = value; }
- (NSGrammaticalDetermination)determination { return _determination; }
- (void)setDetermination:(NSGrammaticalDetermination)value { _determination = value; }
- (NSGrammaticalPerson)grammaticalPerson { return _grammaticalPerson; }
- (void)setGrammaticalPerson:(NSGrammaticalPerson)value { _grammaticalPerson = value; }
- (NSGrammaticalPronounType)pronounType { return _pronounType; }
- (void)setPronounType:(NSGrammaticalPronounType)value { _pronounType = value; }
- (NSGrammaticalDefiniteness)definiteness { return _definiteness; }
- (void)setDefiniteness:(NSGrammaticalDefiniteness)value { _definiteness = value; }

- (BOOL)isUnspecified {
    return _grammaticalGender == NSGrammaticalGenderNotSet &&
           _partOfSpeech == NSGrammaticalPartOfSpeechNotSet &&
           _number == NSGrammaticalNumberNotSet &&
           _grammaticalCase == NSGrammaticalCaseNotSet &&
           _determination == NSGrammaticalDeterminationNotSet &&
           _grammaticalPerson == NSGrammaticalPersonNotSet &&
           _pronounType == NSGrammaticalPronounTypeNotSet &&
           _definiteness == NSGrammaticalDefinitenessNotSet;
}

+ (NSMorphology *)userMorphology {
    return [[[self alloc] init] autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    NSMorphology *copy = [[NSMorphology allocWithZone:zone] init];
    copy->_grammaticalGender = _grammaticalGender;
    copy->_partOfSpeech = _partOfSpeech;
    copy->_number = _number;
    copy->_grammaticalCase = _grammaticalCase;
    copy->_determination = _determination;
    copy->_grammaticalPerson = _grammaticalPerson;
    copy->_pronounType = _pronounType;
    copy->_definiteness = _definiteness;
    if (_customPronouns != nil)
        copy->_customPronouns = [[NSMutableDictionary alloc] initWithDictionary:_customPronouns copyItems:YES];
    return copy;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSMorphology class]]) return NO;
    NSMorphology *o = other;
    if (_grammaticalGender != o->_grammaticalGender ||
        _partOfSpeech != o->_partOfSpeech ||
        _number != o->_number ||
        _grammaticalCase != o->_grammaticalCase ||
        _determination != o->_determination ||
        _grammaticalPerson != o->_grammaticalPerson ||
        _pronounType != o->_pronounType ||
        _definiteness != o->_definiteness) return NO;
    NSDictionary *mine = _customPronouns;
    NSDictionary *theirs = o->_customPronouns;
    if ((mine == nil && [theirs count] == 0) || (theirs == nil && [mine count] == 0)) return YES;
    return [mine isEqualToDictionary:theirs];
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_grammaticalGender + 31;
    h = h * 31 + (NSUInteger)_partOfSpeech;
    h = h * 31 + (NSUInteger)_number;
    h = h * 31 + (NSUInteger)_grammaticalCase;
    h = h * 31 + (NSUInteger)_determination;
    h = h * 31 + (NSUInteger)_grammaticalPerson;
    h = h * 31 + (NSUInteger)_pronounType;
    h = h * 31 + (NSUInteger)_definiteness;
    return h ^ [_customPronouns hash];
}

- (NSString *)description {
    NSString *custom = (_customPronouns != nil && [_customPronouns count] > 0)
                           ? [_customPronouns description] : @"(null)";
    return [NSString stringWithFormat:
            @"<%@: %p> { grammaticalGender = %@, number = %@, partOfSpeech = %@, case = %@, definiteness = %@, determination = %@, grammaticalPerson = %@, pronounType = %@, customPronouns = %@ }",
            NSStringFromClass([self class]), self,
            F42GenderName(_grammaticalGender), F42NumberName(_number),
            F42PartOfSpeechName(_partOfSpeech), F42CaseName(_grammaticalCase),
            F42DefinitenessName(_definiteness), F42DeterminationName(_determination),
            F42PersonName(_grammaticalPerson), F42PronounTypeName(_pronounType), custom];
}

- (NSMorphologyCustomPronoun *)customPronounForLanguage:(NSString *)language {
    NSString *primary = F42PrimaryLanguage(language);
    if (primary == nil) return nil;
    id value = [_customPronouns objectForKey:primary];
    return value != nil ? [[value copy] autorelease] : nil;
}

- (BOOL)setCustomPronoun:(NSMorphologyCustomPronoun *)features forLanguage:(NSString *)language error:(NSError **)error {
    if (!F42CustomPronounsSupported(language)) {
        if (error != NULL) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:@"The value \u201cself\u201d is invalid."
                                                             forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:1024 userInfo:info];
        }
        return NO;
    }
    NSString *key = F42PrimaryLanguage(language);
    if (_customPronouns == nil) _customPronouns = [[NSMutableDictionary alloc] init];
    if (features == nil) {
        [_customPronouns removeObjectForKey:key];
    } else {
        id copied = [features copy];
        [_customPronouns setObject:copied forKey:key];
        [copied release];
    }
    if ([_customPronouns count] == 0) {
        [_customPronouns release];
        _customPronouns = nil;
    }
    return YES;
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_grammaticalGender forKey:@"NS.grammaticalGender"];
    [coder encodeInteger:_partOfSpeech forKey:@"NS.partOfSpeech"];
    [coder encodeInteger:_number forKey:@"NS.number"];
    [coder encodeInteger:_grammaticalCase forKey:@"NS.grammaticalCase"];
    [coder encodeInteger:_determination forKey:@"NS.determination"];
    [coder encodeInteger:_grammaticalPerson forKey:@"NS.grammaticalPerson"];
    [coder encodeInteger:_pronounType forKey:@"NS.pronounType"];
    [coder encodeInteger:_definiteness forKey:@"NS.definiteness"];
    [coder encodeObject:_customPronouns forKey:@"NS.customPronouns"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _grammaticalGender = (NSGrammaticalGender)[coder decodeIntegerForKey:@"NS.grammaticalGender"];
        _partOfSpeech = (NSGrammaticalPartOfSpeech)[coder decodeIntegerForKey:@"NS.partOfSpeech"];
        _number = (NSGrammaticalNumber)[coder decodeIntegerForKey:@"NS.number"];
        _grammaticalCase = (NSGrammaticalCase)[coder decodeIntegerForKey:@"NS.grammaticalCase"];
        _determination = (NSGrammaticalDetermination)[coder decodeIntegerForKey:@"NS.determination"];
        _grammaticalPerson = (NSGrammaticalPerson)[coder decodeIntegerForKey:@"NS.grammaticalPerson"];
        _pronounType = (NSGrammaticalPronounType)[coder decodeIntegerForKey:@"NS.pronounType"];
        _definiteness = (NSGrammaticalDefiniteness)[coder decodeIntegerForKey:@"NS.definiteness"];
        id decoded = [coder decodeObjectForKey:@"NS.customPronouns"];
        if ([decoded isKindOfClass:[NSDictionary class]]) {
            _customPronouns = [[NSMutableDictionary alloc] initWithDictionary:decoded copyItems:YES];
            if ([_customPronouns count] == 0) {
                [_customPronouns release];
                _customPronouns = nil;
            }
        }
    }
    return self;
}

@end

@implementation NSMorphologyPronoun

- (instancetype)initWithPronoun:(NSString *)pronoun
                     morphology:(NSMorphology *)morphology
            dependentMorphology:(NSMorphology *)dependentMorphology {
    self = [super init];
    if (self) {
        _pronoun = F42CopyString(pronoun);
        _morphology = [morphology copy];
        _dependentMorphology = [dependentMorphology copy];
    }
    return self;
}

- (void)dealloc {
    [_pronoun release];
    [_morphology release];
    [_dependentMorphology release];
    [super dealloc];
}

- (NSString *)pronoun { return _pronoun; }
- (NSMorphology *)morphology { return _morphology; }
- (NSMorphology *)dependentMorphology { return _dependentMorphology; }

- (id)copyWithZone:(NSZone *)zone {
    NSMorphologyPronoun *copy = [[NSMorphologyPronoun allocWithZone:zone] initWithPronoun:_pronoun
                                                                              morphology:_morphology
                                                                     dependentMorphology:_dependentMorphology];
    return copy;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSMorphologyPronoun class]]) return NO;
    NSMorphologyPronoun *o = other;
    return ((_pronoun == nil && o->_pronoun == nil) || [_pronoun isEqualToString:o->_pronoun]) &&
           ((_morphology == nil && o->_morphology == nil) || [_morphology isEqual:o->_morphology]) &&
           ((_dependentMorphology == nil && o->_dependentMorphology == nil) ||
            [_dependentMorphology isEqual:o->_dependentMorphology]);
}

- (NSUInteger)hash {
    return [_pronoun hash] ^ [_morphology hash] ^ ([_dependentMorphology hash] * 31);
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_pronoun forKey:@"NS.pronoun"];
    [coder encodeObject:_morphology forKey:@"NS.morphology"];
    [coder encodeObject:_dependentMorphology forKey:@"NS.dependentMorphology"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *pronoun = [coder decodeObjectForKey:@"NS.pronoun"];
    NSMorphology *morphology = [coder decodeObjectForKey:@"NS.morphology"];
    NSMorphology *dependent = [coder decodeObjectForKey:@"NS.dependentMorphology"];
    return [self initWithPronoun:pronoun morphology:morphology dependentMorphology:dependent];
}

@end

@implementation NSMorphologyCustomPronoun

+ (BOOL)isSupportedForLanguage:(NSString *)language {
    return F42CustomPronounsSupported(language);
}

+ (NSArray *)requiredKeysForLanguage:(NSString *)language {
    if (!F42CustomPronounsSupported(language)) return [NSArray array];
    return [NSArray arrayWithObjects:@"subjectForm", @"objectForm", @"possessiveForm",
            @"possessiveAdjectiveForm", @"reflexiveForm", nil];
}

- (void)dealloc {
    [_subjectForm release];
    [_objectForm release];
    [_possessiveForm release];
    [_possessiveAdjectiveForm release];
    [_reflexiveForm release];
    [super dealloc];
}

- (NSString *)subjectForm { return _subjectForm; }
- (void)setSubjectForm:(NSString *)value { F42SetCopiedString(&_subjectForm, value); }
- (NSString *)objectForm { return _objectForm; }
- (void)setObjectForm:(NSString *)value { F42SetCopiedString(&_objectForm, value); }
- (NSString *)possessiveForm { return _possessiveForm; }
- (void)setPossessiveForm:(NSString *)value { F42SetCopiedString(&_possessiveForm, value); }
- (NSString *)possessiveAdjectiveForm { return _possessiveAdjectiveForm; }
- (void)setPossessiveAdjectiveForm:(NSString *)value { F42SetCopiedString(&_possessiveAdjectiveForm, value); }
- (NSString *)reflexiveForm { return _reflexiveForm; }
- (void)setReflexiveForm:(NSString *)value { F42SetCopiedString(&_reflexiveForm, value); }

- (id)copyWithZone:(NSZone *)zone {
    NSMorphologyCustomPronoun *copy = [[NSMorphologyCustomPronoun allocWithZone:zone] init];
    copy->_subjectForm = F42CopyString(_subjectForm);
    copy->_objectForm = F42CopyString(_objectForm);
    copy->_possessiveForm = F42CopyString(_possessiveForm);
    copy->_possessiveAdjectiveForm = F42CopyString(_possessiveAdjectiveForm);
    copy->_reflexiveForm = F42CopyString(_reflexiveForm);
    return copy;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSMorphologyCustomPronoun class]]) return NO;
    NSMorphologyCustomPronoun *o = other;
    return ((_subjectForm == nil && o->_subjectForm == nil) || [_subjectForm isEqualToString:o->_subjectForm]) &&
           ((_objectForm == nil && o->_objectForm == nil) || [_objectForm isEqualToString:o->_objectForm]) &&
           ((_possessiveForm == nil && o->_possessiveForm == nil) || [_possessiveForm isEqualToString:o->_possessiveForm]) &&
           ((_possessiveAdjectiveForm == nil && o->_possessiveAdjectiveForm == nil) ||
            [_possessiveAdjectiveForm isEqualToString:o->_possessiveAdjectiveForm]) &&
           ((_reflexiveForm == nil && o->_reflexiveForm == nil) || [_reflexiveForm isEqualToString:o->_reflexiveForm]);
}

- (NSUInteger)hash {
    NSUInteger h = [_subjectForm hash];
    h = h * 31 + [_objectForm hash];
    h = h * 31 + [_possessiveForm hash];
    h = h * 31 + [_possessiveAdjectiveForm hash];
    h = h * 31 + [_reflexiveForm hash];
    return h;
}

- (NSString *)description {
    return [NSString stringWithFormat:
            @"<%@: %p> { subject: '%@', object: '%@', possessive: '%@', possessive adjective: '%@', reflexive: '%@' }",
            NSStringFromClass([self class]), self,
            _subjectForm ?: @"(null)", _objectForm ?: @"(null)",
            _possessiveForm ?: @"(null)", _possessiveAdjectiveForm ?: @"(null)",
            _reflexiveForm ?: @"(null)"];
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_subjectForm forKey:@"NS.subjectForm"];
    [coder encodeObject:_objectForm forKey:@"NS.objectForm"];
    [coder encodeObject:_possessiveForm forKey:@"NS.possessiveForm"];
    [coder encodeObject:_possessiveAdjectiveForm forKey:@"NS.possessiveAdjectiveForm"];
    [coder encodeObject:_reflexiveForm forKey:@"NS.reflexiveForm"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _subjectForm = F42CopyString([coder decodeObjectForKey:@"NS.subjectForm"]);
        _objectForm = F42CopyString([coder decodeObjectForKey:@"NS.objectForm"]);
        _possessiveForm = F42CopyString([coder decodeObjectForKey:@"NS.possessiveForm"]);
        _possessiveAdjectiveForm = F42CopyString([coder decodeObjectForKey:@"NS.possessiveAdjectiveForm"]);
        _reflexiveForm = F42CopyString([coder decodeObjectForKey:@"NS.reflexiveForm"]);
    }
    return self;
}

@end
