/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreAutoLayout.m -- Clean-room Objective-C CoreAutoLayout implementation.
 *
 * Wires NSISEngine / NSISVariable / NSISLinearExpression to the C11
 * lexicographic Cassowary simplex solver (cassowary.c), and implements
 * NSLayoutAnchor, NSLayoutXAxisAnchor, NSLayoutYAxisAnchor, NSLayoutDimension,
 * and NSLayoutConstraint (incl. VFL parser, NIBArchive NSCoding, live
 * constant updates, and deterministic infeasibility logging).
 */

#import "CoreAutoLayout.h"
#include "cassowary.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const double CoreAutoLayoutVersionNumber = 34.0;
const unsigned char CoreAutoLayoutVersionString[] = "@(#)PROGRAM:CoreAutoLayout  PROJECT:CoreAutoLayout-34\n";
const double NSISEpsilon = 1e-8;
NSString *const NSLayoutErrorDomain = @"NSLayoutErrorDomain";

/* Standard Aqua symbolic spacings (Docs/specs/macos-compat-audit.md §2.3.C) */
static const CGFloat kCALStandardSiblingSpacing   = 8.0;
static const CGFloat kCALStandardSuperviewSpacing = 20.0;

/* ========================================================================= */
/* NSISVariable                                                              */
/* ========================================================================= */

@interface NSISVariable ()
@property (nonatomic, readwrite, copy) NSString *name;
@property (nonatomic, readwrite) NSISVariableValueRestriction valueRestriction;
@property (nonatomic, readwrite) uint32_t variableID;
@end

@implementation NSISVariable

static uint32_t gNextVarID = 1;

+ (instancetype)variableWithName:(NSString *)name
                valueRestriction:(NSISVariableValueRestriction)restriction {
    NSISVariable *v = [[self alloc] init];
    v.name = name ? [name copy] : @"v";
    v.valueRestriction = restriction;
    v.variableID = __sync_fetch_and_add(&gNextVarID, 1);
    return v;
}

+ (instancetype)variableWithName:(NSString *)name {
    return [self variableWithName:name valueRestriction:NSISVariableRestrictionNone];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<NSISVariable:%u %@>", _variableID, _name];
}

@end

/* ========================================================================= */
/* NSISLinearExpression                                                      */
/* ========================================================================= */

@implementation NSISLinearExpression {
    NSMutableArray *_vars;
    NSMutableArray *_coeffs;
    double                          _constant;
}

@synthesize constant = _constant;

- (instancetype)init {
    self = [super init];
    if (self) {
        _vars = [[NSMutableArray alloc] init];
        _coeffs = [[NSMutableArray alloc] init];
        _constant = 0.0;
    }
    return self;
}

+ (instancetype)expression {
    return [[self alloc] init];
}

+ (instancetype)expressionWithVariable:(NSISVariable *)variable
                           coefficient:(double)coefficient
                              constant:(double)constant {
    NSISLinearExpression *e = [[self alloc] init];
    e.constant = constant;
    if (variable && fabs(coefficient) > CAS_ZERO_TOL) {
        [e addVariable:variable coefficient:coefficient];
    }
    return e;
}

- (id)copyWithZone:(NSZone *)zone {
    NSISLinearExpression *c = [[[self class] allocWithZone:zone] init];
    c->_constant = _constant;
    [c->_vars addObjectsFromArray:_vars];
    [c->_coeffs addObjectsFromArray:_coeffs];
    return c;
}

- (void)incrementConstant:(double)delta {
    _constant += delta;
    if (fabs(_constant) <= CAS_ZERO_TOL) _constant = 0.0;
}

- (void)addVariable:(NSISVariable *)variable coefficient:(double)coefficient {
    if (!variable || fabs(coefficient) <= CAS_ZERO_TOL) return;
    NSUInteger count = _vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        if (_vars[i] == variable) {
            double nc = [_coeffs[i] doubleValue] + coefficient;
            if (fabs(nc) <= CAS_ZERO_TOL) {
                [_vars removeObjectAtIndex:i];
                [_coeffs removeObjectAtIndex:i];
            } else {
                _coeffs[i] = @(nc);
            }
            return;
        }
    }
    [_vars addObject:variable];
    [_coeffs addObject:@(coefficient)];
}

- (void)addExpression:(NSISLinearExpression *)other times:(double)multiplier {
    if (!other || fabs(multiplier) <= CAS_ZERO_TOL) return;
    [self incrementConstant:other->_constant * multiplier];
    NSUInteger count = other->_vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        [self addVariable:other->_vars[i]
              coefficient:[other->_coeffs[i] doubleValue] * multiplier];
    }
}

- (void)multiplyBy:(double)factor {
    if (fabs(factor) <= CAS_ZERO_TOL) {
        _constant = 0.0;
        [_vars removeAllObjects];
        [_coeffs removeAllObjects];
        return;
    }
    _constant *= factor;
    NSUInteger count = _coeffs.count;
    for (NSUInteger i = 0; i < count; i++) {
        _coeffs[i] = @([_coeffs[i] doubleValue] * factor);
    }
}

- (double)coefficientForVariable:(NSISVariable *)variable {
    NSUInteger count = _vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        if (_vars[i] == variable) return [_coeffs[i] doubleValue];
    }
    return 0.0;
}

- (NSUInteger)variableCount {
    return _vars.count;
}

- (void)enumerateVariablesAndCoefficientsUsingBlock:(void (^)(NSISVariable *, double, BOOL *))block {
    if (!block) return;
    BOOL stop = NO;
    NSUInteger count = _vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        block(_vars[i], [_coeffs[i] doubleValue], &stop);
        if (stop) break;
    }
}

@end

/* ========================================================================= */
/* Per-item variable bundle (internal)                                       */
/* ========================================================================= */

@interface _CALItemVars : NSObject {
@public
    NSISVariable *minX;
    NSISVariable *minY;
    NSISVariable *width;
    NSISVariable *height;
}
@end

@implementation _CALItemVars
@end

/* ========================================================================= */
/* NSISEngine                                                                */
/* ========================================================================= */

@implementation NSISEngine {
    cas_solver_t                    *_solver;
    NSMapTable     *_varToCas;
    NSMapTable     *_markerToCid;
    NSMapTable     *_itemVars;
    NSMutableArray *_infeasibilityLog;
    BOOL                             _logsInfeasibilityToStderr;
}

@synthesize logsInfeasibilityToStderr = _logsInfeasibilityToStderr;

- (instancetype)init {
    self = [super init];
    if (self) {
        _solver = cas_solver_create();
        _varToCas = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality
                                          valueOptions:NSPointerFunctionsStrongMemory];
        _markerToCid = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality
                                             valueOptions:NSPointerFunctionsStrongMemory];
        _itemVars = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsWeakMemory | NSPointerFunctionsObjectPointerPersonality
                                          valueOptions:NSPointerFunctionsStrongMemory];
        _infeasibilityLog = [[NSMutableArray alloc] init];
        _logsInfeasibilityToStderr = YES;
    }
    return self;
}

- (void)dealloc {
    if (_solver) {
        cas_solver_destroy(_solver);
        _solver = NULL;
    }
}

- (void)reset {
    cas_solver_reset(_solver);
    [_varToCas removeAllObjects];
    [_markerToCid removeAllObjects];
    [_itemVars removeAllObjects];
    [_infeasibilityLog removeAllObjects];
}

- (uint64_t)pivotCount {
    return cas_pivot_count(_solver);
}

- (NSUInteger)constraintCount {
    return (NSUInteger)cas_constraint_count(_solver);
}

- (NSArray *)unsatisfiabilityLog {
    return [_infeasibilityLog copy];
}

- (cas_var_t)_ensureCasVar:(NSISVariable *)variable {
    if (!variable) return CAS_VAR_NONE;
    NSNumber *boxed = [_varToCas objectForKey:variable];
    if (boxed) return (cas_var_t)[boxed unsignedIntValue];
    cas_var_t cv = cas_var_create(_solver);
    if (cv == CAS_VAR_NONE) return CAS_VAR_NONE;
    [_varToCas setObject:@(cv) forKey:variable];
    if (variable.valueRestriction == NSISVariableRestrictionNonNegative) {
        cas_term_t t = { cv, 1.0 };
        cas_add_constraint(_solver, &t, 1, 0.0, CAS_GEQ, CAS_PRIORITY_REQUIRED, NULL);
    }
    return cv;
}

- (NSISVariable *)createVariableWithName:(NSString *)name {
    return [self createVariableWithName:name valueRestriction:NSISVariableRestrictionNone];
}

- (NSISVariable *)createVariableWithName:(NSString *)name
                        valueRestriction:(NSISVariableValueRestriction)restriction {
    NSISVariable *v = [NSISVariable variableWithName:name valueRestriction:restriction];
    [self _ensureCasVar:v];
    return v;
}

- (double)valueForVariable:(NSISVariable *)variable {
    double val = 0.0;
    [self hasValue:&val forVariable:variable];
    return val;
}

- (BOOL)hasValue:(double *)outValue forVariable:(NSISVariable *)variable {
    if (!variable) return NO;
    NSNumber *boxed = [_varToCas objectForKey:variable];
    if (!boxed) {
        if (outValue) *outValue = 0.0;
        return NO;
    }
    cas_var_t cv = (cas_var_t)[boxed unsignedIntValue];
    if (!cas_var_exists(_solver, cv)) return NO;
    if (outValue) *outValue = cas_var_value(_solver, cv);
    return YES;
}

- (void)_recordInfeasibility:(NSString *)reason marker:(id)marker {
    NSString *entry = [NSString stringWithFormat:@"CoreAutoLayout: unsatisfiable constraint (%@): %@",
                       marker ? [marker description] : @"<unnamed>", reason];
    [_infeasibilityLog addObject:entry];
    if (_logsInfeasibilityToStderr) {
        fprintf(stderr, "%s\n", [entry UTF8String]);
    }
}

- (BOOL)tryToAddConstraintWithMarker:(id)marker
                          expression:(NSISLinearExpression *)expression
                            relation:(NSLayoutRelation)relation
                            priority:(NSLayoutPriority)priority
         mutuallyExclusiveConstraints:(NSMutableArray * _Nullable * _Nullable)outConflicts {
    if (!marker || !expression) return NO;
    if (priority <= 0.0f) return NO;

    NSUInteger n = [expression variableCount];
    cas_term_t *terms = n ? (cas_term_t *)calloc(n, sizeof(cas_term_t)) : NULL;
    __block size_t idx = 0;
    [expression enumerateVariablesAndCoefficientsUsingBlock:^(NSISVariable *var, double coeff, BOOL *stop) {
        (void)stop;
        cas_var_t cv = [self _ensureCasVar:var];
        if (cv != CAS_VAR_NONE) {
            terms[idx].var = cv;
            terms[idx].coeff = coeff;
            idx++;
        }
    }];

    cas_rel_t crel = (relation == NSLayoutRelationLessThanOrEqual) ? CAS_LEQ
                   : (relation == NSLayoutRelationGreaterThanOrEqual) ? CAS_GEQ
                   : CAS_EQ;
    cas_constraint_t cid = CAS_CONSTRAINT_NONE;
    cas_status_t st = cas_add_constraint(_solver, terms, idx, expression.constant, crel, priority, &cid);
    free(terms);

    if (st != CAS_OK) {
        NSString *err = [NSString stringWithUTF8String:cas_last_error(_solver)];
        if (err.length == 0) err = [NSString stringWithFormat:@"solver status %d", (int)st];
        [self _recordInfeasibility:err marker:marker];
        if (outConflicts) {
            NSMutableArray *conflicts = [NSMutableArray arrayWithObject:marker];
            *outConflicts = conflicts;
        }
        return NO;
    }

    [_markerToCid setObject:@(cid) forKey:marker];
    return YES;
}

- (BOOL)tryToAddConstraintWithMarker:(id)marker
                          expression:(NSISLinearExpression *)expression
                            priority:(NSLayoutPriority)priority {
    return [self tryToAddConstraintWithMarker:marker
                                   expression:expression
                                     relation:NSLayoutRelationEqual
                                     priority:priority
                 mutuallyExclusiveConstraints:NULL];
}

- (BOOL)removeConstraintWithMarker:(id)marker {
    if (!marker) return NO;
    NSNumber *boxed = [_markerToCid objectForKey:marker];
    if (!boxed) return NO;
    cas_constraint_t cid = (cas_constraint_t)[boxed unsignedIntValue];
    [_markerToCid removeObjectForKey:marker];
    return cas_remove_constraint(_solver, cid) == CAS_OK;
}

- (BOOL)updateConstant:(double)newConstant forConstraintWithMarker:(id)marker {
    if (!marker) return NO;
    NSNumber *boxed = [_markerToCid objectForKey:marker];
    if (!boxed) return NO;
    cas_constraint_t cid = (cas_constraint_t)[boxed unsignedIntValue];
    cas_status_t st = cas_update_constant(_solver, cid, newConstant);
    if (st != CAS_OK) {
        NSString *err = [NSString stringWithUTF8String:cas_last_error(_solver)];
        [self _recordInfeasibility:err marker:marker];
        return NO;
    }
    return YES;
}

- (BOOL)addEditVariable:(NSISVariable *)variable priority:(NSLayoutPriority)priority {
    cas_var_t cv = [self _ensureCasVar:variable];
    if (cv == CAS_VAR_NONE) return NO;
    return cas_add_edit_var(_solver, cv, priority) == CAS_OK;
}

- (BOOL)suggestValue:(double)value forEditVariable:(NSISVariable *)variable {
    cas_var_t cv = [self _ensureCasVar:variable];
    if (cv == CAS_VAR_NONE) return NO;
    return cas_suggest_value(_solver, cv, value) == CAS_OK;
}

- (BOOL)removeEditVariable:(NSISVariable *)variable {
    NSNumber *boxed = [_varToCas objectForKey:variable];
    if (!boxed) return NO;
    return cas_remove_edit_var(_solver, (cas_var_t)[boxed unsignedIntValue]) == CAS_OK;
}

- (BOOL)addStayVariable:(NSISVariable *)variable
               priority:(NSLayoutPriority)priority
                 marker:(id)marker {
    if (!variable || !marker) return NO;
    cas_var_t cv = [self _ensureCasVar:variable];
    if (cv == CAS_VAR_NONE) return NO;
    cas_constraint_t cid = CAS_CONSTRAINT_NONE;
    cas_status_t st = cas_add_stay(_solver, cv, priority, &cid);
    if (st != CAS_OK) return NO;
    [_markerToCid setObject:@(cid) forKey:marker];
    return YES;
}

- (BOOL)optimize {
    return cas_optimize(_solver) == CAS_OK;
}

/* ---- Per-item geometry variables ---- */

- (_CALItemVars *)_varsForItem:(id)item {
    if (!item) return nil;
    _CALItemVars *iv = [_itemVars objectForKey:item];
    if (iv) return iv;
    iv = [[_CALItemVars alloc] init];
    NSString *tag = [NSString stringWithFormat:@"%p", item];
    iv->minX   = [self createVariableWithName:[tag stringByAppendingString:@".minX"]];
    iv->minY   = [self createVariableWithName:[tag stringByAppendingString:@".minY"]];
    iv->width  = [self createVariableWithName:[tag stringByAppendingString:@".width"]
                             valueRestriction:NSISVariableRestrictionNonNegative];
    iv->height = [self createVariableWithName:[tag stringByAppendingString:@".height"]
                             valueRestriction:NSISVariableRestrictionNonNegative];
    [_itemVars setObject:iv forKey:item];
    return iv;
}

- (NSISVariable *)minXVariableForItem:(id)item {
    if ([item respondsToSelector:@selector(nsis_minXVariableInEngine:)]) {
        return [item nsis_minXVariableInEngine:self];
    }
    return [self _varsForItem:item]->minX;
}

- (NSISVariable *)minYVariableForItem:(id)item {
    if ([item respondsToSelector:@selector(nsis_minYVariableInEngine:)]) {
        return [item nsis_minYVariableInEngine:self];
    }
    return [self _varsForItem:item]->minY;
}

- (NSISVariable *)widthVariableForItem:(id)item {
    if ([item respondsToSelector:@selector(nsis_widthVariableInEngine:)]) {
        return [item nsis_widthVariableInEngine:self];
    }
    return [self _varsForItem:item]->width;
}

- (NSISVariable *)heightVariableForItem:(id)item {
    if ([item respondsToSelector:@selector(nsis_heightVariableInEngine:)]) {
        return [item nsis_heightVariableInEngine:self];
    }
    return [self _varsForItem:item]->height;
}

- (NSRect)solvedFrameForItem:(id)item {
    if (!item) return NSZeroRect;
    double x = [self valueForVariable:[self minXVariableForItem:item]];
    double y = [self valueForVariable:[self minYVariableForItem:item]];
    double w = [self valueForVariable:[self widthVariableForItem:item]];
    double h = [self valueForVariable:[self heightVariableForItem:item]];
    return NSMakeRect((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
}

/* ---- High-level NSLayoutConstraint wiring ---- */

- (BOOL)addLayoutConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return NO;
    if ([constraint isKindOfClass:[NSContentSizeLayoutConstraint class]]) {
        NSContentSizeLayoutConstraint *csc = (NSContentSizeLayoutConstraint *)constraint;
        NSISLinearExpression *expr = [csc nsis_linearExpressionInEngine:self];
        if (!expr) return NO;
        BOOL ok = YES;
        NSString *hugKey = [NSString stringWithFormat:@"csc-hug-%p", csc];
        NSString *compKey = [NSString stringWithFormat:@"csc-comp-%p", csc];
        if (csc.huggingPriority > 0.0) {
            ok = [self tryToAddConstraintWithMarker:hugKey
                                         expression:expr
                                           relation:NSLayoutRelationLessThanOrEqual
                                           priority:(NSLayoutPriority)csc.huggingPriority
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
        if (csc.compressionResistancePriority > 0.0) {
            ok = [self tryToAddConstraintWithMarker:compKey
                                         expression:expr
                                           relation:NSLayoutRelationGreaterThanOrEqual
                                           priority:(NSLayoutPriority)csc.compressionResistancePriority
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
        if (ok) {
            csc.engine = self;
        }
        return ok;
    }
    NSISLinearExpression *expr = [constraint nsis_linearExpressionInEngine:self];
    if (!expr) return NO;
    BOOL ok = [self tryToAddConstraintWithMarker:constraint
                                      expression:expr
                                        relation:constraint.relation
                                        priority:constraint.priority
                    mutuallyExclusiveConstraints:NULL];
    if (ok) {
        constraint.engine = self;
    }
    return ok;
}

- (BOOL)removeLayoutConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return NO;
    if ([constraint isKindOfClass:[NSContentSizeLayoutConstraint class]]) {
        NSString *hugKey = [NSString stringWithFormat:@"csc-hug-%p", constraint];
        NSString *compKey = [NSString stringWithFormat:@"csc-comp-%p", constraint];
        BOOL ok1 = [self removeConstraintWithMarker:hugKey];
        BOOL ok2 = [self removeConstraintWithMarker:compKey];
        if (constraint.engine == self) {
            constraint.engine = nil;
        }
        return ok1 || ok2;
    }
    BOOL ok = [self removeConstraintWithMarker:constraint];
    if (constraint.engine == self) {
        constraint.engine = nil;
    }
    return ok;
}

- (BOOL)updateConstantForLayoutConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return NO;
    if ([constraint isKindOfClass:[NSContentSizeLayoutConstraint class]]) {
        NSString *hugKey = [NSString stringWithFormat:@"csc-hug-%p", constraint];
        NSString *compKey = [NSString stringWithFormat:@"csc-comp-%p", constraint];
        BOOL ok1 = [self updateConstant:-(double)constraint.constant forConstraintWithMarker:hugKey];
        BOOL ok2 = [self updateConstant:-(double)constraint.constant forConstraintWithMarker:compKey];
        return ok1 || ok2;
    }
    /* Normalized expression is: first - multiplier * second - constant {==,<=,>=} 0 */
    return [self updateConstant:-(double)constraint.constant forConstraintWithMarker:constraint];
}

@end

/* ========================================================================= */
/* NSLayoutAnchor hierarchy                                                  */
/* ========================================================================= */

@interface NSLayoutAnchor ()
@property (nonatomic, readwrite, copy) NSString *name;
@property (nonatomic, readwrite, nullable, weak) id item;
@property (nonatomic, readwrite) NSLayoutAttribute attribute;
@end

@implementation NSLayoutAnchor

+ (instancetype)anchorWithItem:(nullable id)item
                     attribute:(NSLayoutAttribute)attribute
                          name:(nullable NSString *)name {
    NSLayoutAnchor *a = [[self alloc] init];
    a.item = item;
    a.attribute = attribute;
    a.name = name ? [name copy] : @"";
    return a;
}

- (id)copyWithZone:(NSZone *)zone {
    NSLayoutAnchor *a = [[[self class] allocWithZone:zone] init];
    a.item = _item;
    a.attribute = _attribute;
    a.name = _name;
    return a;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _item = [coder decodeObjectForKey:@"NSLayoutAnchor_item"];
        _attribute = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSLayoutAnchor_attr"];
        _name = [[coder decodeObjectForKey:@"NSLayoutAnchor_name"] copy] ?: @"";
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_item) [coder encodeConditionalObject:_item forKey:@"NSLayoutAnchor_item"];
    [coder encodeInteger:_attribute forKey:@"NSLayoutAnchor_attr"];
    if (_name.length > 0) [coder encodeObject:_name forKey:@"NSLayoutAnchor_name"];
}

- (BOOL)hasAmbiguousLayout {
    return NO;
}

- (NSArray *)constraintsAffectingLayout {
    return @[];
}

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor *)anchor {
    return [self constraintEqualToAnchor:anchor constant:0.0];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor *)anchor {
    return [self constraintGreaterThanOrEqualToAnchor:anchor constant:0.0];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor *)anchor {
    return [self constraintLessThanOrEqualToAnchor:anchor constant:0.0];
}

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor *)anchor constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_item
                                        attribute:_attribute
                                        relatedBy:NSLayoutRelationEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor *)anchor constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_item
                                        attribute:_attribute
                                        relatedBy:NSLayoutRelationGreaterThanOrEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor *)anchor constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_item
                                        attribute:_attribute
                                        relatedBy:NSLayoutRelationLessThanOrEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:1.0
                                         constant:c];
}

@end

@implementation NSLayoutXAxisAnchor

- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutXAxisAnchor *)otherAnchor {
    (void)otherAnchor;
    return [NSLayoutDimension anchorWithItem:self.item
                                   attribute:NSLayoutAttributeWidth
                                        name:@"offset"];
}

- (NSLayoutConstraint *)constraintEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor
                                                       multiplier:(CGFloat)multiplier {
    return [self constraintEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor
                                                                    multiplier:(CGFloat)multiplier {
    return [self constraintGreaterThanOrEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor
                                                                 multiplier:(CGFloat)multiplier {
    return [self constraintLessThanOrEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

@end

@implementation NSLayoutYAxisAnchor

- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutYAxisAnchor *)otherAnchor {
    (void)otherAnchor;
    return [NSLayoutDimension anchorWithItem:self.item
                                   attribute:NSLayoutAttributeHeight
                                        name:@"offset"];
}

- (NSLayoutConstraint *)constraintEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor
                                                       multiplier:(CGFloat)multiplier {
    return [self constraintEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor
                                                                    multiplier:(CGFloat)multiplier {
    return [self constraintGreaterThanOrEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor
                                                                 multiplier:(CGFloat)multiplier {
    return [self constraintLessThanOrEqualToAnchor:anchor constant:kCALStandardSiblingSpacing * multiplier];
}

@end

@implementation NSLayoutDimension

- (NSLayoutConstraint *)constraintEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationEqual
                                           toItem:nil
                                        attribute:NSLayoutAttributeNotAnAttribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationGreaterThanOrEqual
                                           toItem:nil
                                        attribute:NSLayoutAttributeNotAnAttribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationLessThanOrEqual
                                           toItem:nil
                                        attribute:NSLayoutAttributeNotAnAttribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m {
    return [self constraintEqualToAnchor:anchor multiplier:m constant:0.0];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m {
    return [self constraintGreaterThanOrEqualToAnchor:anchor multiplier:m constant:0.0];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m {
    return [self constraintLessThanOrEqualToAnchor:anchor multiplier:m constant:0.0];
}

- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:m
                                         constant:c];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationGreaterThanOrEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:m
                                         constant:c];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:self.item
                                        attribute:self.attribute
                                        relatedBy:NSLayoutRelationLessThanOrEqual
                                           toItem:anchor.item
                                        attribute:anchor.attribute
                                       multiplier:m
                                         constant:c];
}

@end

/* ========================================================================= */
/* NSLayoutConstraint                                                        */
/* ========================================================================= */

NSDictionary *_NSDictionaryOfVariableBindings(
    NSString *commaSeparatedKeysString, id _Nullable firstValue, ...) {
    NSMutableDictionary *dict = [NSMutableDictionary dictionary];
    if (!commaSeparatedKeysString) return dict;

    NSArray *rawKeys = [commaSeparatedKeysString componentsSeparatedByString:@","];
    va_list ap;
    va_start(ap, firstValue);
    id val = firstValue;
    for (NSUInteger i = 0; i < rawKeys.count; i++) {
        NSString *key = [rawKeys[i] stringByTrimmingCharactersInSet:
                         [NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if (val && key.length > 0) {
            dict[key] = val;
        }
        if (i + 1 < rawKeys.count) {
            val = va_arg(ap, id);
        }
    }
    va_end(ap);
    return [dict copy];
}

static void add_attribute_to_expr(NSISLinearExpression *expr,
                                  NSISEngine *engine,
                                  id item,
                                  NSLayoutAttribute attr,
                                  double scale) {
    if (!item || attr == NSLayoutAttributeNotAnAttribute || fabs(scale) <= CAS_ZERO_TOL) return;
    switch (attr) {
        case NSLayoutAttributeLeft:
        case NSLayoutAttributeLeading:
            [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeRight:
        case NSLayoutAttributeTrailing:
            [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine widthVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeTop:
        case NSLayoutAttributeFirstBaseline:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeBottom:
        case NSLayoutAttributeLastBaseline:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine heightVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeWidth:
            [expr addVariable:[engine widthVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeHeight:
            [expr addVariable:[engine heightVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeCenterX:
            [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine widthVariableForItem:item] coefficient:0.5 * scale];
            break;
        case NSLayoutAttributeCenterY:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine heightVariableForItem:item] coefficient:0.5 * scale];
            break;
        default:
            break;
    }
}

static NSLayoutAnchor *make_anchor_for_attr(id item, NSLayoutAttribute attr) {
    if (!item || attr == NSLayoutAttributeNotAnAttribute) return nil;
    switch (attr) {
        case NSLayoutAttributeLeft:
        case NSLayoutAttributeRight:
        case NSLayoutAttributeLeading:
        case NSLayoutAttributeTrailing:
        case NSLayoutAttributeCenterX:
            return [NSLayoutXAxisAnchor anchorWithItem:item attribute:attr name:nil];
        case NSLayoutAttributeTop:
        case NSLayoutAttributeBottom:
        case NSLayoutAttributeCenterY:
        case NSLayoutAttributeFirstBaseline:
        case NSLayoutAttributeLastBaseline:
            return [NSLayoutYAxisAnchor anchorWithItem:item attribute:attr name:nil];
        case NSLayoutAttributeWidth:
        case NSLayoutAttributeHeight:
            return [NSLayoutDimension anchorWithItem:item attribute:attr name:nil];
        default:
            return [NSLayoutAnchor anchorWithItem:item attribute:attr name:nil];
    }
}

@implementation NSLayoutConstraint {
    __unsafe_unretained id _firstItem;
    __unsafe_unretained id _secondItem;
    NSLayoutAttribute _firstAttribute;
    NSLayoutAttribute _secondAttribute;
    NSLayoutRelation  _relation;
    CGFloat           _multiplier;
    CGFloat           _constant;
    NSLayoutPriority  _priority;
    BOOL              _shouldBeArchived;
    BOOL              _active;
    NSString         *_identifier;
    __weak NSISEngine *_engine;
}

@synthesize firstItem        = _firstItem;
@synthesize secondItem       = _secondItem;
@synthesize firstAttribute   = _firstAttribute;
@synthesize secondAttribute  = _secondAttribute;
@synthesize relation         = _relation;
@synthesize multiplier       = _multiplier;
@synthesize constant         = _constant;
@synthesize priority         = _priority;
@synthesize shouldBeArchived = _shouldBeArchived;
@synthesize active           = _active;
@synthesize identifier       = _identifier;
@synthesize engine           = _engine;

- (instancetype)_initWithItem:(id)view1
                    attribute:(NSLayoutAttribute)attr1
                    relatedBy:(NSLayoutRelation)relation
                       toItem:(nullable id)view2
                    attribute:(NSLayoutAttribute)attr2
                   multiplier:(CGFloat)multiplier
                     constant:(CGFloat)c {
    self = [super init];
    if (!self) return nil;
    _firstItem       = view1;
    _firstAttribute  = attr1;
    _relation        = relation;
    _secondItem      = view2;
    _secondAttribute = attr2;
    _multiplier      = multiplier;
    _constant        = c;
    _priority        = NSLayoutPriorityRequired;
    return self;
}

+ (instancetype)constraintWithItem:(id)view1
                         attribute:(NSLayoutAttribute)attr1
                         relatedBy:(NSLayoutRelation)relation
                            toItem:(nullable id)view2
                         attribute:(NSLayoutAttribute)attr2
                        multiplier:(CGFloat)multiplier
                          constant:(CGFloat)c {
    return [[self alloc] _initWithItem:view1
                             attribute:attr1
                             relatedBy:relation
                                toItem:view2
                             attribute:attr2
                            multiplier:multiplier
                              constant:c];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _firstItem       = [coder decodeObjectForKey:@"NSFirstItem"];
        _firstAttribute  = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSFirstAttribute"];
        _relation        = (NSLayoutRelation)[coder decodeIntegerForKey:@"NSRelation"];
        _secondItem      = [coder decodeObjectForKey:@"NSSecondItem"];
        _secondAttribute = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSSecondAttribute"];
        _multiplier      = [coder containsValueForKey:@"NSMultiplier"]
                           ? (CGFloat)[coder decodeDoubleForKey:@"NSMultiplier"] : 1.0;
        if ([coder containsValueForKey:@"NSSymbolicConstant"]) {
            NSString *sym = [coder decodeObjectForKey:@"NSSymbolicConstant"];
            if ([sym isEqualToString:@"NSSpace"]) {
                _constant = kCALStandardSiblingSpacing;
            } else {
                _constant = (CGFloat)[coder decodeDoubleForKey:@"NSConstant"];
            }
        } else {
            _constant = (CGFloat)[coder decodeDoubleForKey:@"NSConstant"];
        }
        _priority = [coder containsValueForKey:@"NSPriority"]
                    ? [coder decodeFloatForKey:@"NSPriority"] : NSLayoutPriorityRequired;
        if (_priority <= 0.0f) _priority = NSLayoutPriorityRequired;
        _shouldBeArchived = YES;
        _identifier = [[coder decodeObjectForKey:@"NSIdentifier"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_firstItem) [coder encodeConditionalObject:_firstItem forKey:@"NSFirstItem"];
    [coder encodeInteger:_firstAttribute forKey:@"NSFirstAttribute"];
    [coder encodeInteger:_relation forKey:@"NSRelation"];
    if (_secondItem) [coder encodeConditionalObject:_secondItem forKey:@"NSSecondItem"];
    [coder encodeInteger:_secondAttribute forKey:@"NSSecondAttribute"];
    [coder encodeDouble:(double)_multiplier forKey:@"NSMultiplier"];
    [coder encodeDouble:(double)_constant forKey:@"NSConstant"];
    [coder encodeFloat:_priority forKey:@"NSPriority"];
    if (_identifier) [coder encodeObject:_identifier forKey:@"NSIdentifier"];
}

- (NSLayoutAnchor *)firstAnchor {
    return make_anchor_for_attr(_firstItem, _firstAttribute);
}

- (nullable NSLayoutAnchor *)secondAnchor {
    return make_anchor_for_attr(_secondItem, _secondAttribute);
}

- (void)setPriority:(NSLayoutPriority)priority {
    if (priority <= 0.0f || priority > NSLayoutPriorityRequired) {
        [NSException raise:NSInvalidArgumentException
                    format:@"NSLayoutConstraint priority must be in (0, 1000], got %g", priority];
    }
    if (_engine && ((_priority >= NSLayoutPriorityRequired) != (priority >= NSLayoutPriorityRequired))) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Cannot change priority between required and optional on an installed constraint"];
    }
    _priority = priority;
}

- (void)setConstant:(CGFloat)constant {
    if (fabs((double)(_constant - constant)) <= CAS_ZERO_TOL) return;
    _constant = constant;
    NSISEngine *eng = _engine;
    if (eng) {
        [eng updateConstantForLayoutConstraint:self];
    }
}

- (void)setActive:(BOOL)active {
    if (_active == active) return;
    _active = active;
    if (_engine) {
        if (active) {
            [_engine addLayoutConstraint:self];
        } else {
            [_engine removeLayoutConstraint:self];
        }
    }
    SEL hookSel = active ? NSSelectorFromString(@"_edenInstallConstraint:")
                         : NSSelectorFromString(@"_edenUninstallConstraint:");
    id target = nil;
    if (_firstItem && [_firstItem respondsToSelector:hookSel]) {
        target = _firstItem;
    } else if (_secondItem && [_secondItem respondsToSelector:hookSel]) {
        target = _secondItem;
    }
    if (target) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:hookSel withObject:self];
#pragma clang diagnostic pop
    }
}

+ (void)activateConstraints:(NSArray *)constraints {
    for (NSLayoutConstraint *c in constraints) {
        c.active = YES;
    }
}

+ (void)deactivateConstraints:(NSArray *)constraints {
    for (NSLayoutConstraint *c in constraints) {
        c.active = NO;
    }
}

- (nullable NSISLinearExpression *)nsis_linearExpressionInEngine:(NSISEngine *)engine {
    if (!engine || !_firstItem || _firstAttribute == NSLayoutAttributeNotAnAttribute) return nil;
    NSISLinearExpression *expr = [NSISLinearExpression expression];
    /* firstItem.firstAttr - multiplier * secondItem.secondAttr - constant {==,<=,>=} 0 */
    add_attribute_to_expr(expr, engine, _firstItem, _firstAttribute, 1.0);
    if (_secondItem && _secondAttribute != NSLayoutAttributeNotAnAttribute) {
        add_attribute_to_expr(expr, engine, _secondItem, _secondAttribute, -(double)_multiplier);
    }
    expr.constant = -(double)_constant;
    return expr;
}

/* ---- Visual Format Language (VFL) parser ---- */

static double vfl_parse_number(const char **pp, NSDictionary *metrics, BOOL *ok) {
    const char *p = *pp;
    if (isdigit((unsigned char)*p) || *p == '.' || *p == '-') {
        char *end = NULL;
        double v = strtod(p, &end);
        if (end != p) {
            *pp = end;
            *ok = YES;
            return v;
        }
    }
    if (isalpha((unsigned char)*p) || *p == '_') {
        const char *start = p;
        while (isalnum((unsigned char)*p) || *p == '_') p++;
        NSString *name = [[NSString alloc] initWithBytes:start length:(NSUInteger)(p - start) encoding:NSUTF8StringEncoding];
        id mv = metrics[name];
        if (mv && [mv respondsToSelector:@selector(doubleValue)]) {
            *pp = p;
            *ok = YES;
            return [mv doubleValue];
        }
    }
    *ok = NO;
    return 0.0;
}

+ (NSArray *)constraintsWithVisualFormat:(NSString *)format
                                 options:(NSLayoutFormatOptions)opts
                                 metrics:(nullable NSDictionary *)metrics
                                   views:(NSDictionary *)views {
    NSMutableArray *out = [NSMutableArray array];
    if (!format || format.length == 0 || !views) return out;

    const char *p = [format UTF8String];
    BOOL vertical = NO;
    if ((p[0] == 'H' || p[0] == 'V') && p[1] == ':') {
        vertical = (p[0] == 'V');
        p += 2;
    }

    NSLayoutAttribute leadAttr  = vertical ? NSLayoutAttributeTop : NSLayoutAttributeLeading;
    NSLayoutAttribute trailAttr = vertical ? NSLayoutAttributeBottom : NSLayoutAttributeTrailing;
    NSLayoutAttribute sizeAttr  = vertical ? NSLayoutAttributeHeight : NSLayoutAttributeWidth;
    if (!vertical && (opts & NSLayoutFormatDirectionMask) == NSLayoutFormatDirectionLeftToRight) {
        leadAttr = NSLayoutAttributeLeft;
        trailAttr = NSLayoutAttributeRight;
    }

    id superview = views[@"|"];
    id prevView = nil;
    BOOL prevIsSuperview = NO;
    BOOL hasPendingGap = NO;
    CGFloat pendingGap = kCALStandardSiblingSpacing;
    NSLayoutRelation pendingRel = NSLayoutRelationEqual;
    NSLayoutPriority pendingPrio = NSLayoutPriorityRequired;

    while (*p) {
        if (*p == '|') {
            if (!prevView && !prevIsSuperview) {
                prevIsSuperview = YES;
            } else if (prevView && superview) {
                CGFloat gap = hasPendingGap ? pendingGap : 0.0;
                NSLayoutConstraint *c = [NSLayoutConstraint constraintWithItem:superview
                                                                     attribute:trailAttr
                                                                     relatedBy:pendingRel
                                                                        toItem:prevView
                                                                     attribute:trailAttr
                                                                    multiplier:1.0
                                                                      constant:gap];
                c.priority = pendingPrio;
                [out addObject:c];
            }
            hasPendingGap = NO;
            p++;
        } else if (*p == '-') {
            p++;
            hasPendingGap = YES;
            pendingRel = NSLayoutRelationEqual;
            pendingPrio = NSLayoutPriorityRequired;
            if (*p == '[' || *p == '|') {
                pendingGap = (prevIsSuperview || *p == '|')
                             ? kCALStandardSuperviewSpacing
                             : kCALStandardSiblingSpacing;
            } else {
                if (*p == '(') p++;
                if (p[0] == '>' && p[1] == '=') { pendingRel = NSLayoutRelationGreaterThanOrEqual; p += 2; }
                else if (p[0] == '<' && p[1] == '=') { pendingRel = NSLayoutRelationLessThanOrEqual; p += 2; }
                else if (p[0] == '=' && p[1] == '=') { pendingRel = NSLayoutRelationEqual; p += 2; }
                BOOL ok = NO;
                double val = vfl_parse_number(&p, metrics, &ok);
                pendingGap = ok ? (CGFloat)val : kCALStandardSiblingSpacing;
                if (*p == '@') {
                    p++;
                    BOOL pok = NO;
                    double pv = vfl_parse_number(&p, metrics, &pok);
                    if (pok && pv > 0.0 && pv <= 1000.0) pendingPrio = (NSLayoutPriority)pv;
                }
                if (*p == ')') p++;
                if (*p == '-') p++;
            }
        } else if (*p == '[') {
            p++;
            const char *start = p;
            while (*p && *p != ']' && *p != '(') p++;
            NSString *vname = [[NSString alloc] initWithBytes:start length:(NSUInteger)(p - start) encoding:NSUTF8StringEncoding];
            id view = views[vname];

            if (view && *p == '(') {
                p++;
                while (*p && *p != ')') {
                    NSLayoutRelation rel = NSLayoutRelationEqual;
                    if (p[0] == '>' && p[1] == '=') { rel = NSLayoutRelationGreaterThanOrEqual; p += 2; }
                    else if (p[0] == '<' && p[1] == '=') { rel = NSLayoutRelationLessThanOrEqual; p += 2; }
                    else if (p[0] == '=' && p[1] == '=') { rel = NSLayoutRelationEqual; p += 2; }

                    NSLayoutPriority prio = NSLayoutPriorityRequired;
                    BOOL numOk = NO;
                    double val = vfl_parse_number(&p, metrics, &numOk);
                    if (numOk) {
                        if (*p == '@') {
                            p++;
                            BOOL pok = NO;
                            double pv = vfl_parse_number(&p, metrics, &pok);
                            if (pok && pv > 0.0 && pv <= 1000.0) prio = (NSLayoutPriority)pv;
                        }
                        NSLayoutConstraint *sc = [NSLayoutConstraint constraintWithItem:view
                                                                              attribute:sizeAttr
                                                                              relatedBy:rel
                                                                                 toItem:nil
                                                                              attribute:NSLayoutAttributeNotAnAttribute
                                                                             multiplier:1.0
                                                                               constant:(CGFloat)val];
                        sc.priority = prio;
                        [out addObject:sc];
                    } else {
                        const char *refStart = p;
                        while (*p && *p != ',' && *p != ')' && *p != '@') p++;
                        NSString *refName = [[NSString alloc] initWithBytes:refStart
                                                                     length:(NSUInteger)(p - refStart)
                                                                   encoding:NSUTF8StringEncoding];
                        id refView = views[refName];
                        if (*p == '@') {
                            p++;
                            BOOL pok = NO;
                            double pv = vfl_parse_number(&p, metrics, &pok);
                            if (pok && pv > 0.0 && pv <= 1000.0) prio = (NSLayoutPriority)pv;
                        }
                        if (refView) {
                            NSLayoutConstraint *sc = [NSLayoutConstraint constraintWithItem:view
                                                                                  attribute:sizeAttr
                                                                                  relatedBy:rel
                                                                                     toItem:refView
                                                                                  attribute:sizeAttr
                                                                                 multiplier:1.0
                                                                                   constant:0.0];
                            sc.priority = prio;
                            [out addObject:sc];
                        }
                    }
                    if (*p == ',') p++;
                }
                if (*p == ')') p++;
            }
            if (*p == ']') p++;

            if (view) {
                CGFloat gap = hasPendingGap ? pendingGap : 0.0;
                if (prevView) {
                    NSLayoutConstraint *c = [NSLayoutConstraint constraintWithItem:view
                                                                         attribute:leadAttr
                                                                         relatedBy:pendingRel
                                                                            toItem:prevView
                                                                         attribute:trailAttr
                                                                        multiplier:1.0
                                                                          constant:gap];
                    c.priority = pendingPrio;
                    [out addObject:c];

                    /* Alignment options across siblings */
                    NSUInteger alignMask = opts & NSLayoutFormatAlignmentMask;
                    for (NSLayoutAttribute a = NSLayoutAttributeLeft; a <= NSLayoutAttributeFirstBaseline; a++) {
                        if (alignMask & (1UL << a)) {
                            [out addObject:[NSLayoutConstraint constraintWithItem:view
                                                                        attribute:a
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:prevView
                                                                        attribute:a
                                                                       multiplier:1.0
                                                                         constant:0.0]];
                        }
                    }
                } else if (prevIsSuperview && superview) {
                    NSLayoutConstraint *c = [NSLayoutConstraint constraintWithItem:view
                                                                         attribute:leadAttr
                                                                         relatedBy:pendingRel
                                                                            toItem:superview
                                                                         attribute:leadAttr
                                                                        multiplier:1.0
                                                                          constant:gap];
                    c.priority = pendingPrio;
                    [out addObject:c];
                }
                prevView = view;
                prevIsSuperview = NO;
                hasPendingGap = NO;
                pendingRel = NSLayoutRelationEqual;
                pendingPrio = NSLayoutPriorityRequired;
            }
        } else {
            p++;
        }
    }

    return [out copy];
}

- (NSString *)description {
    const char *relStr = (_relation == NSLayoutRelationLessThanOrEqual) ? "<="
                       : (_relation == NSLayoutRelationGreaterThanOrEqual) ? ">="
                       : "==";
    return [NSString stringWithFormat:@"<NSLayoutConstraint:%p item1=%p.%ld %s item2=%p.%ld*%g + %g @%g%@>",
            self, _firstItem, (long)_firstAttribute, relStr,
            _secondItem, (long)_secondAttribute, (double)_multiplier, (double)_constant,
            (double)_priority,
            _identifier ? [NSString stringWithFormat:@" '%@'", _identifier] : @""];
}

@end

/* ========================================================================= */
/* NSContentSizeLayoutConstraint & Intrinsic Content Size                    */
/* ========================================================================= */

@implementation NSContentSizeLayoutConstraint {
    double _huggingPriority;
    double _compressionResistancePriority;
}

@synthesize huggingPriority = _huggingPriority;
@synthesize compressionResistancePriority = _compressionResistancePriority;

- (instancetype)initWithLayoutItem:(id)item
                             value:(double)value
                   huggingPriority:(double)huggingPriority
     compressionResistancePriority:(double)compressionResistancePriority
                       orientation:(NSLayoutConstraintOrientation)orientation {
    NSLayoutAttribute attr = (orientation == NSLayoutConstraintOrientationHorizontal)
        ? NSLayoutAttributeWidth : NSLayoutAttributeHeight;
    self = [super _initWithItem:item
                      attribute:attr
                      relatedBy:NSLayoutRelationEqual
                         toItem:nil
                      attribute:NSLayoutAttributeNotAnAttribute
                     multiplier:1.0
                       constant:(CGFloat)value];
    if (!self) return nil;
    _huggingPriority = huggingPriority;
    _compressionResistancePriority = compressionResistancePriority;
    return self;
}

@end

@implementation NSISEngine (IntrinsicContentSize)

- (NSArray *)constraintsForIntrinsicContentSize:(NSSize)size
                                         ofItem:(id)item
                      horizontalHuggingPriority:(NSLayoutPriority)hHug
                        verticalHuggingPriority:(NSLayoutPriority)vHug
          horizontalCompressionResistancePriority:(NSLayoutPriority)hComp
            verticalCompressionResistancePriority:(NSLayoutPriority)vComp {
    if (!item) return @[];
    NSMutableArray *list = [NSMutableArray arrayWithCapacity:2];
    if (size.width != NSViewNoIntrinsicMetric && size.width >= 0.0) {
        NSContentSizeLayoutConstraint *hc =
            [[NSContentSizeLayoutConstraint alloc] initWithLayoutItem:item
                                                                value:(double)size.width
                                                      huggingPriority:(double)hHug
                                        compressionResistancePriority:(double)hComp
                                                          orientation:NSLayoutConstraintOrientationHorizontal];
        [list addObject:hc];
    }
    if (size.height != NSViewNoIntrinsicMetric && size.height >= 0.0) {
        NSContentSizeLayoutConstraint *vc =
            [[NSContentSizeLayoutConstraint alloc] initWithLayoutItem:item
                                                                value:(double)size.height
                                                      huggingPriority:(double)vHug
                                        compressionResistancePriority:(double)vComp
                                                          orientation:NSLayoutConstraintOrientationVertical];
        [list addObject:vc];
    }
    return [list copy];
}

- (BOOL)addIntrinsicContentSize:(NSSize)size
                        forItem:(id)item
      horizontalHuggingPriority:(NSLayoutPriority)hHug
        verticalHuggingPriority:(NSLayoutPriority)vHug
horizontalCompressionResistancePriority:(NSLayoutPriority)hComp
  verticalCompressionResistancePriority:(NSLayoutPriority)vComp {
    if (!item) return NO;
    [self removeIntrinsicContentSizeForItem:item];
    BOOL ok = YES;
    NSString *tag = [NSString stringWithFormat:@"intrinsic-%p", item];
    if (size.width != NSViewNoIntrinsicMetric && size.width >= 0.0) {
        NSISVariable *wVar = [self widthVariableForItem:item];
        NSISLinearExpression *expr = [NSISLinearExpression expressionWithVariable:wVar
                                                                      coefficient:1.0
                                                                         constant:-(double)size.width];
        if (hHug > 0.0f) {
            ok = [self tryToAddConstraintWithMarker:[tag stringByAppendingString:@"-whug"]
                                         expression:expr
                                           relation:NSLayoutRelationLessThanOrEqual
                                           priority:hHug
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
        if (hComp > 0.0f) {
            ok = [self tryToAddConstraintWithMarker:[tag stringByAppendingString:@"-wcomp"]
                                         expression:expr
                                           relation:NSLayoutRelationGreaterThanOrEqual
                                           priority:hComp
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
    }
    if (size.height != NSViewNoIntrinsicMetric && size.height >= 0.0) {
        NSISVariable *hVar = [self heightVariableForItem:item];
        NSISLinearExpression *expr = [NSISLinearExpression expressionWithVariable:hVar
                                                                      coefficient:1.0
                                                                         constant:-(double)size.height];
        if (vHug > 0.0f) {
            ok = [self tryToAddConstraintWithMarker:[tag stringByAppendingString:@"-hhug"]
                                         expression:expr
                                           relation:NSLayoutRelationLessThanOrEqual
                                           priority:vHug
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
        if (vComp > 0.0f) {
            ok = [self tryToAddConstraintWithMarker:[tag stringByAppendingString:@"-hcomp"]
                                         expression:expr
                                           relation:NSLayoutRelationGreaterThanOrEqual
                                           priority:vComp
                       mutuallyExclusiveConstraints:NULL] && ok;
        }
    }
    return ok;
}

- (void)removeIntrinsicContentSizeForItem:(id)item {
    if (!item) return;
    NSString *tag = [NSString stringWithFormat:@"intrinsic-%p", item];
    [self removeConstraintWithMarker:[tag stringByAppendingString:@"-whug"]];
    [self removeConstraintWithMarker:[tag stringByAppendingString:@"-wcomp"]];
    [self removeConstraintWithMarker:[tag stringByAppendingString:@"-hhug"]];
    [self removeConstraintWithMarker:[tag stringByAppendingString:@"-hcomp"]];
}

@end
