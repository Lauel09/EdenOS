/* ravynOS NSMassFormatter: API per macOS SDK Foundation/NSMassFormatter.h. */
#import <Foundation/NSFormatter.h>

@class NSNumberFormatter;

typedef NSInteger NSMassFormatterUnit;
enum {
    NSMassFormatterUnitGram = 11,
    NSMassFormatterUnitKilogram = 14,
    NSMassFormatterUnitOunce = (6 << 8) + 1,
    NSMassFormatterUnitPound = (6 << 8) + 2,
    NSMassFormatterUnitStone = (6 << 8) + 3
};

@interface NSMassFormatter : NSFormatter {
    NSNumberFormatter *_numberFormatter;
    NSFormattingUnitStyle _unitStyle;
    BOOL _forPersonMassUse;
}

@property (null_resettable, copy) NSNumberFormatter *numberFormatter;
@property NSFormattingUnitStyle unitStyle;
@property (getter = isForPersonMassUse) BOOL forPersonMassUse;

- (NSString *)stringFromValue:(double)value unit:(NSMassFormatterUnit)unit;
- (NSString *)stringFromKilograms:(double)numberInKilograms;
- (NSString *)unitStringFromValue:(double)value unit:(NSMassFormatterUnit)unit;
- (NSString *)unitStringFromKilograms:(double)numberInKilograms usedUnit:(NSMassFormatterUnit *)unitp;
- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error;

@end
