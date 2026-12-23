/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreAutoLayout.h -- Apple-compatible Auto Layout math core backed by
 * upstream starwing/amoeba (MIT, AM_USE_DOUBLE).
 *
 * Public API and ABI surface for PrivateFrameworks/CoreAutoLayout.framework:
 *   - NSISVariable, NSISLinearExpression, NSISEngine (Cassowary simplex solver)
 *   - NSLayoutAnchor, NSLayoutXAxisAnchor, NSLayoutYAxisAnchor, NSLayoutDimension
 *   - _NSDistanceLayoutDimension, NSLayoutPoint, NSLayoutRect
 *   - NSLayoutConstraint, NSContentSizeLayoutConstraint,
 *     NSIBPrototypingLayoutConstraint, NSAutoresizingMaskLayoutConstraint
 *
 * Enum values, priority constants, and method signatures match the macOS SDK
 * (SDK: AppKit/NSLayoutConstraint.h, AppKit/NSLayoutAnchor.h, CoreAutoLayout.tbd).
 */

#ifndef EDEN_COREAUTOLAYOUT_H
#define EDEN_COREAUTOLAYOUT_H

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSException.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSCharacterSet.h>

#ifndef NS_ASSUME_NONNULL_BEGIN
#define NS_ASSUME_NONNULL_BEGIN _Pragma("clang assume_nonnull begin")
#define NS_ASSUME_NONNULL_END   _Pragma("clang assume_nonnull end")
#endif

#ifndef NS_ENUM
#define NS_ENUM(_type, _name) enum _name : _type _name; enum _name : _type
#endif

#ifndef NS_OPTIONS
#define NS_OPTIONS(_type, _name) enum _name : _type _name; enum _name : _type
#endif

#if defined(__cplusplus)
#define CAL_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CAL_EXTERN extern __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

/* ---- Constants & Version ---- */

CAL_EXTERN const double CoreAutoLayoutVersionNumber;
CAL_EXTERN const unsigned char CoreAutoLayoutVersionString[];
CAL_EXTERN const double NSISEpsilon;
CAL_EXTERN NSString *const NSLayoutErrorDomain;

/* ---- Priorities (SDK: AppKit/NSLayoutConstraint.h) ---- */

typedef float NSLayoutPriority;

static const NSLayoutPriority NSLayoutPriorityRequired                  = 1000.0f;
static const NSLayoutPriority NSLayoutPriorityDefaultHigh               = 750.0f;
static const NSLayoutPriority NSLayoutPriorityDragThatCanResizeWindow   = 510.0f;
static const NSLayoutPriority NSLayoutPriorityWindowSizeStayPut         = 500.0f;
static const NSLayoutPriority NSLayoutPriorityDragThatCannotResizeWindow = 490.0f;
static const NSLayoutPriority NSLayoutPriorityDefaultLow                = 250.0f;
static const NSLayoutPriority NSLayoutPriorityFittingSizeCompression    = 50.0f;

static const CGFloat NSViewNoIntrinsicMetric = -1.0;

typedef NS_ENUM(NSInteger, NSLayoutConstraintOrientation) {
    NSLayoutConstraintOrientationHorizontal = 0,
    NSLayoutConstraintOrientationVertical   = 1
};

typedef NS_ENUM(NSInteger, NSLayoutRelation) {
    NSLayoutRelationLessThanOrEqual    = -1,
    NSLayoutRelationEqual              = 0,
    NSLayoutRelationGreaterThanOrEqual = 1
};

typedef NS_ENUM(NSInteger, NSLayoutAttribute) {
    NSLayoutAttributeNotAnAttribute = 0,
    NSLayoutAttributeLeft           = 1,
    NSLayoutAttributeRight          = 2,
    NSLayoutAttributeTop            = 3,
    NSLayoutAttributeBottom         = 4,
    NSLayoutAttributeLeading        = 5,
    NSLayoutAttributeTrailing       = 6,
    NSLayoutAttributeWidth          = 7,
    NSLayoutAttributeHeight         = 8,
    NSLayoutAttributeCenterX        = 9,
    NSLayoutAttributeCenterY        = 10,
    NSLayoutAttributeLastBaseline   = 11,
    NSLayoutAttributeBaseline       = NSLayoutAttributeLastBaseline,
    NSLayoutAttributeFirstBaseline  = 12
};

typedef NS_OPTIONS(NSUInteger, NSLayoutFormatOptions) {
    NSLayoutFormatAlignAllLeft           = (1UL << NSLayoutAttributeLeft),
    NSLayoutFormatAlignAllRight          = (1UL << NSLayoutAttributeRight),
    NSLayoutFormatAlignAllTop            = (1UL << NSLayoutAttributeTop),
    NSLayoutFormatAlignAllBottom         = (1UL << NSLayoutAttributeBottom),
    NSLayoutFormatAlignAllLeading        = (1UL << NSLayoutAttributeLeading),
    NSLayoutFormatAlignAllTrailing       = (1UL << NSLayoutAttributeTrailing),
    NSLayoutFormatAlignAllCenterX        = (1UL << NSLayoutAttributeCenterX),
    NSLayoutFormatAlignAllCenterY        = (1UL << NSLayoutAttributeCenterY),
    NSLayoutFormatAlignAllLastBaseline   = (1UL << NSLayoutAttributeLastBaseline),
    NSLayoutFormatAlignAllBaseline       = NSLayoutFormatAlignAllLastBaseline,
    NSLayoutFormatAlignAllFirstBaseline  = (1UL << NSLayoutAttributeFirstBaseline),
    NSLayoutFormatAlignmentMask          = 0xFFFFUL,

    NSLayoutFormatDirectionLeadingToTrailing = 0UL << 16,
    NSLayoutFormatDirectionLeftToRight       = 1UL << 16,
    NSLayoutFormatDirectionRightToLeft       = 2UL << 16,
    NSLayoutFormatDirectionMask              = 3UL << 16
};

/* ---- Solver Core: NSISVariable, NSISLinearExpression, NSISEngine ---- */

@class NSISEngine, NSISLinearExpression, NSLayoutConstraint, NSLayoutAnchor;

typedef NS_ENUM(NSInteger, NSISVariableValueRestriction) {
    NSISVariableRestrictionNone        = 0,
    NSISVariableRestrictionNonNegative = 1
};

CAL_EXTERN
@interface NSISVariable : NSObject

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly) NSISVariableValueRestriction valueRestriction;
@property (nonatomic, readonly) uint32_t variableID;

+ (instancetype)variableWithName:(NSString *)name
                valueRestriction:(NSISVariableValueRestriction)restriction;
+ (instancetype)variableWithName:(NSString *)name;

@end

CAL_EXTERN
@interface NSISLinearExpression : NSObject <NSCopying>

@property (nonatomic, assign) double constant;

+ (instancetype)expression;
+ (instancetype)expressionWithVariable:(NSISVariable *)variable
                           coefficient:(double)coefficient
                              constant:(double)constant;

- (void)incrementConstant:(double)delta;
- (void)addVariable:(NSISVariable *)variable coefficient:(double)coefficient;
- (void)addExpression:(NSISLinearExpression *)other times:(double)multiplier;
- (void)multiplyBy:(double)factor;
- (double)coefficientForVariable:(NSISVariable *)variable;
- (NSUInteger)variableCount;
- (void)enumerateVariablesAndCoefficientsUsingBlock:(void (^)(NSISVariable *variable, double coefficient, BOOL *stop))block;

@end

/*
 * Optional protocol for layout items (NSView, NSLayoutGuide, or lightweight
 * layout containers) to supply their minX/minY/width/height NSISVariables,
 * layout direction, and baseline offsets.
 */
@protocol NSLayoutItem <NSObject>
@optional
- (NSISVariable *)nsis_minXVariableInEngine:(NSISEngine *)engine;
- (NSISVariable *)nsis_minYVariableInEngine:(NSISEngine *)engine;
- (NSISVariable *)nsis_widthVariableInEngine:(NSISEngine *)engine;
- (NSISVariable *)nsis_heightVariableInEngine:(NSISEngine *)engine;
- (NSInteger)userInterfaceLayoutDirection;
- (CGFloat)firstBaselineOffsetFromTop;
- (CGFloat)lastBaselineOffsetFromBottom;
@end

CAL_EXTERN
@interface NSISEngine : NSObject

@property (nonatomic, readonly) uint64_t pivotCount;
@property (nonatomic, readonly) NSUInteger constraintCount;
@property (nonatomic, readonly, copy) NSArray *unsatisfiabilityLog;
@property (nonatomic, assign) BOOL logsInfeasibilityToStderr;

- (instancetype)init;
- (void)reset;

/* Variable registration & lookup */
- (NSISVariable *)createVariableWithName:(NSString *)name;
- (NSISVariable *)createVariableWithName:(NSString *)name
                        valueRestriction:(NSISVariableValueRestriction)restriction;
- (double)valueForVariable:(NSISVariable *)variable;
- (BOOL)hasValue:(double *)outValue forVariable:(NSISVariable *)variable;

/*
 * Add/remove linear constraints: expression {<=, ==, >=} 0 at priority (1..1000).
 * Marker is an arbitrary opaque key (typically the NSLayoutConstraint or an NSISVariable).
 * Returns YES on success; on required infeasibility rolls back atomically, logs
 * deterministically, populates outConflicts if non-NULL, and returns NO.
 */
- (BOOL)tryToAddConstraintWithMarker:(id)marker
                          expression:(NSISLinearExpression *)expression
                            relation:(NSLayoutRelation)relation
                            priority:(NSLayoutPriority)priority
         mutuallyExclusiveConstraints:(NSMutableArray * _Nullable * _Nullable)outConflicts;

- (BOOL)tryToAddConstraintWithMarker:(id)marker
                          expression:(NSISLinearExpression *)expression
                            priority:(NSLayoutPriority)priority;

- (BOOL)removeConstraintWithMarker:(id)marker;
- (BOOL)updateConstant:(double)newConstant forConstraintWithMarker:(id)marker;
- (BOOL)updatePriority:(NSLayoutPriority)newPriority forConstraintWithMarker:(id)marker;

/* Edit variables & stay constraints */
- (BOOL)addEditVariable:(NSISVariable *)variable priority:(NSLayoutPriority)priority;
- (BOOL)suggestValue:(double)value forEditVariable:(NSISVariable *)variable;
- (BOOL)removeEditVariable:(NSISVariable *)variable;
- (BOOL)hasEditVariable:(NSISVariable *)variable;
- (BOOL)addStayVariable:(NSISVariable *)variable
               priority:(NSLayoutPriority)priority
                 marker:(id)marker;

/* Optimization */
- (BOOL)optimize;

/* High-level NSLayoutConstraint wiring */
- (BOOL)addLayoutConstraint:(NSLayoutConstraint *)constraint;
- (BOOL)removeLayoutConstraint:(NSLayoutConstraint *)constraint;
- (BOOL)updateConstantForLayoutConstraint:(NSLayoutConstraint *)constraint;
- (BOOL)updatePriorityForLayoutConstraint:(NSLayoutConstraint *)constraint;

/* Default per-item variable storage (minX, minY, width, height) for any object */
- (NSISVariable *)minXVariableForItem:(id)item;
- (NSISVariable *)minYVariableForItem:(id)item;
- (NSISVariable *)widthVariableForItem:(id)item;
- (NSISVariable *)heightVariableForItem:(id)item;
- (NSRect)solvedFrameForItem:(id)item;

@end

/* ---- NSLayoutAnchor hierarchy (SDK: AppKit/NSLayoutAnchor.h) ---- */

@class NSLayoutDimension;

CAL_EXTERN
@interface NSLayoutAnchor<AnchorType> : NSObject <NSCopying, NSCoding>

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly, nullable, weak) id item;
@property (nonatomic, readonly) NSLayoutAttribute attribute;
@property (nonatomic, readonly) BOOL hasAmbiguousLayout;
@property (nonatomic, readonly, copy) NSArray *constraintsAffectingLayout;

+ (instancetype)anchorWithItem:(nullable id)item
                     attribute:(NSLayoutAttribute)attribute
                          name:(nullable NSString *)name;

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor;
- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor;

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c;
- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c;

@end

@class NSLayoutXAxisAnchor, NSLayoutYAxisAnchor, NSLayoutDimension;

CAL_EXTERN
@interface NSLayoutXAxisAnchor : NSLayoutAnchor<NSLayoutXAxisAnchor *>

- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutXAxisAnchor *)otherAnchor;
- (NSLayoutConstraint *)constraintEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier;
- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier;

@end

CAL_EXTERN
@interface NSLayoutYAxisAnchor : NSLayoutAnchor<NSLayoutYAxisAnchor *>

- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutYAxisAnchor *)otherAnchor;
- (NSLayoutConstraint *)constraintEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier;
- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier;

@end

CAL_EXTERN
@interface NSLayoutDimension : NSLayoutAnchor<NSLayoutDimension *>

- (NSLayoutConstraint *)constraintEqualToConstant:(CGFloat)c;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToConstant:(CGFloat)c;
- (NSLayoutConstraint *)constraintLessThanOrEqualToConstant:(CGFloat)c;

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m;
- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m;

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c;
- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c;
- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c;

@end

/* ---- _NSDistanceLayoutDimension, NSLayoutPoint, NSLayoutRect (CoreAutoLayout.tbd) ---- */

CAL_EXTERN
@interface _NSDistanceLayoutDimension : NSLayoutDimension

@property (nonatomic, readonly, strong) NSLayoutAnchor *minuend;
@property (nonatomic, readonly, strong) NSLayoutAnchor *subtrahend;

+ (instancetype)distanceFromAnchor:(NSLayoutAnchor *)subtrahend toAnchor:(NSLayoutAnchor *)minuend;

@end

CAL_EXTERN
@interface NSLayoutPoint : NSObject <NSCopying, NSCoding>

@property (nonatomic, readonly, strong) NSLayoutXAxisAnchor *xAxisAnchor;
@property (nonatomic, readonly, strong) NSLayoutYAxisAnchor *yAxisAnchor;

+ (instancetype)layoutPointWithXAxisAnchor:(NSLayoutXAxisAnchor *)xAxisAnchor
                               yAxisAnchor:(NSLayoutYAxisAnchor *)yAxisAnchor;
- (NSLayoutPoint *)pointByOffsettingWithXOffset:(CGFloat)xOffset yOffset:(CGFloat)yOffset;
- (NSPoint)valueInItem:(id)item;
- (NSArray *)constraintsEqualToLayoutPoint:(NSLayoutPoint *)otherPoint;

@end

CAL_EXTERN
@interface NSLayoutRect : NSObject <NSCopying, NSCoding>

@property (nonatomic, readonly, strong) NSLayoutXAxisAnchor *leadingAnchor;
@property (nonatomic, readonly, strong) NSLayoutYAxisAnchor *topAnchor;
@property (nonatomic, readonly, strong) NSLayoutXAxisAnchor *trailingAnchor;
@property (nonatomic, readonly, strong) NSLayoutYAxisAnchor *bottomAnchor;
@property (nonatomic, readonly, strong) NSLayoutDimension *widthAnchor;
@property (nonatomic, readonly, strong) NSLayoutDimension *heightAnchor;
@property (nonatomic, readonly, strong) NSLayoutXAxisAnchor *centerXAnchor;
@property (nonatomic, readonly, strong) NSLayoutYAxisAnchor *centerYAnchor;
@property (nonatomic, readonly, strong) NSLayoutPoint *topLeadingPoint;
@property (nonatomic, readonly, strong) NSLayoutPoint *bottomTrailingPoint;
@property (nonatomic, readonly, strong) NSLayoutPoint *centerPoint;

+ (instancetype)layoutRectWithLeadingAnchor:(NSLayoutXAxisAnchor *)leadingAnchor
                                  topAnchor:(NSLayoutYAxisAnchor *)topAnchor
                                widthAnchor:(NSLayoutDimension *)widthAnchor
                               heightAnchor:(NSLayoutDimension *)heightAnchor;

+ (instancetype)layoutRectWithLeadingAnchor:(NSLayoutXAxisAnchor *)leadingAnchor
                                  topAnchor:(NSLayoutYAxisAnchor *)topAnchor
                             trailingAnchor:(NSLayoutXAxisAnchor *)trailingAnchor
                               bottomAnchor:(NSLayoutYAxisAnchor *)bottomAnchor;

- (NSRect)valueInItem:(id)item;
- (NSArray *)constraintsEqualToLayoutRect:(NSLayoutRect *)otherRect;
- (NSArray *)constraintsContainingLayoutRect:(NSLayoutRect *)otherRect;

@end

/* ---- NSLayoutConstraint (SDK: AppKit/NSLayoutConstraint.h) ---- */

#ifndef NSDictionaryOfVariableBindings
#define NSDictionaryOfVariableBindings(...) \
    _NSDictionaryOfVariableBindings(@"" # __VA_ARGS__, __VA_ARGS__, nil)
#endif

CAL_EXTERN NSDictionary *_NSDictionaryOfVariableBindings(
    NSString *commaSeparatedKeysString, id _Nullable firstValue, ...);

CAL_EXTERN
@interface NSLayoutConstraint : NSObject <NSCoding>

@property (nonatomic, assign) NSLayoutPriority priority;
@property (nonatomic, assign) BOOL shouldBeArchived;
@property (nonatomic, readonly, nullable, assign) id firstItem;
@property (nonatomic, readonly, nullable, assign) id secondItem;
@property (nonatomic, readonly) NSLayoutAttribute firstAttribute;
@property (nonatomic, readonly) NSLayoutAttribute secondAttribute;
@property (nonatomic, readonly, copy) NSLayoutAnchor *firstAnchor;
@property (nonatomic, readonly, copy, nullable) NSLayoutAnchor *secondAnchor;
@property (nonatomic, readonly) NSLayoutRelation relation;
@property (nonatomic, readonly) CGFloat multiplier;
@property (nonatomic, assign) CGFloat constant;
@property (nonatomic, assign, getter=isActive) BOOL active;
@property (nonatomic, copy, nullable) NSString *identifier;

/* Attached solver engine (non-owning weak reference while installed) */
@property (nonatomic, weak, nullable) NSISEngine *engine;

+ (instancetype)constraintWithItem:(id)view1
                         attribute:(NSLayoutAttribute)attr1
                         relatedBy:(NSLayoutRelation)relation
                            toItem:(nullable id)view2
                         attribute:(NSLayoutAttribute)attr2
                        multiplier:(CGFloat)multiplier
                          constant:(CGFloat)c;

+ (NSArray *)constraintsWithVisualFormat:(NSString *)format
                                 options:(NSLayoutFormatOptions)opts
                                 metrics:(nullable NSDictionary *)metrics
                                   views:(NSDictionary *)views;

+ (void)activateConstraints:(NSArray *)constraints;
+ (void)deactivateConstraints:(NSArray *)constraints;

/* Build the normalized linear expression (lhs - rhs = 0) inside `engine` */
- (nullable NSISLinearExpression *)nsis_linearExpressionInEngine:(NSISEngine *)engine;

@end

/* ---- SDK ABI Subclasses: NSIBPrototypingLayoutConstraint, NSAutoresizingMaskLayoutConstraint ---- */

CAL_EXTERN
@interface NSIBPrototypingLayoutConstraint : NSLayoutConstraint
@end

CAL_EXTERN
@interface NSAutoresizingMaskLayoutConstraint : NSLayoutConstraint
@end

/* ---- Intrinsic Content Size (Hugging & Compression Resistance) ---- */

CAL_EXTERN
@interface NSContentSizeLayoutConstraint : NSLayoutConstraint

@property (nonatomic, readonly) double huggingPriority;
@property (nonatomic, readonly) double compressionResistancePriority;

- (instancetype)initWithLayoutItem:(id)item
                             value:(double)value
                   huggingPriority:(double)huggingPriority
     compressionResistancePriority:(double)compressionResistancePriority
                       orientation:(NSLayoutConstraintOrientation)orientation;

@end

@interface NSISEngine (IntrinsicContentSize)

- (NSArray *)constraintsForIntrinsicContentSize:(NSSize)size
                                         ofItem:(id)item
                      horizontalHuggingPriority:(NSLayoutPriority)hHug
                        verticalHuggingPriority:(NSLayoutPriority)vHug
          horizontalCompressionResistancePriority:(NSLayoutPriority)hComp
            verticalCompressionResistancePriority:(NSLayoutPriority)vComp;

- (BOOL)addIntrinsicContentSize:(NSSize)size
                        forItem:(id)item
      horizontalHuggingPriority:(NSLayoutPriority)hHug
        verticalHuggingPriority:(NSLayoutPriority)vHug
horizontalCompressionResistancePriority:(NSLayoutPriority)hComp
  verticalCompressionResistancePriority:(NSLayoutPriority)vComp;

- (void)removeIntrinsicContentSizeForItem:(id)item;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_COREAUTOLAYOUT_H */
