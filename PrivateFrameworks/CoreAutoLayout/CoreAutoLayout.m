/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreAutoLayout.m -- Objective-C CoreAutoLayout implementation backed by
 * upstream starwing/amoeba (via cal_amoeba_bridge.c).
 *
 * Implements:
 *   - NSISVariable, NSISLinearExpression, NSISEngine
 *   - NSLayoutAnchor, NSLayoutXAxisAnchor, NSLayoutYAxisAnchor, NSLayoutDimension
 *   - _NSDistanceLayoutDimension, NSLayoutPoint, NSLayoutRect
 *   - NSLayoutConstraint (RTL Leading/Trailing, real First/LastBaseline, VFL, NSCoding)
 *   - NSContentSizeLayoutConstraint, NSIBPrototypingLayoutConstraint,
 *     NSAutoresizingMaskLayoutConstraint
 */

#import "CoreAutoLayout.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Internal C bridge to starwing/amoeba (cal_amoeba_bridge.c) ---- */

#define CAL_ZERO_TOL          1e-9
#define CAL_PRIORITY_REQUIRED 1000.0f
#define CAL_VAR_NONE          0u
#define CAL_CONSTRAINT_NONE   0u

typedef struct cal_solver cal_solver_t;
typedef uint32_t cal_var_t;
typedef uint32_t cal_constraint_t;

typedef enum {
    CAL_OK = 0,
    CAL_ERR_UNSATISFIABLE = 1,
    CAL_ERR_UNBOUNDED = 2,
    CAL_ERR_INVALID = 3,
    CAL_ERR_NOMEM = 4
} cal_status_t;

typedef enum {
    CAL_LEQ = -1,
    CAL_EQ  =  0,
    CAL_GEQ =  1
} cal_rel_t;

typedef struct {
    cal_var_t var;
    double    coeff;
} cal_term_t;

extern cal_solver_t *cal_solver_create(void);
extern void          cal_solver_destroy(cal_solver_t *s);
extern void          cal_solver_reset(cal_solver_t *s);
extern cal_var_t     cal_var_create(cal_solver_t *s);
extern int           cal_var_exists(const cal_solver_t *s, cal_var_t v);
extern double        cal_var_value(cal_solver_t *s, cal_var_t v);
extern cal_status_t  cal_add_constraint(cal_solver_t *s,
                                        const cal_term_t *terms,
                                        size_t term_count,
                                        double constant,
                                        cal_rel_t rel,
                                        float priority,
                                        cal_constraint_t *out_cid);
extern cal_status_t  cal_remove_constraint(cal_solver_t *s, cal_constraint_t cid);
extern cal_status_t  cal_update_constant(cal_solver_t *s, cal_constraint_t cid, double new_constant);
extern cal_status_t  cal_set_priority(cal_solver_t *s, cal_constraint_t cid, float new_priority);
extern cal_status_t  cal_add_edit_var(cal_solver_t *s, cal_var_t v, float priority);
extern cal_status_t  cal_suggest_value(cal_solver_t *s, cal_var_t v, double value);
extern cal_status_t  cal_remove_edit_var(cal_solver_t *s, cal_var_t v);
extern cal_status_t  cal_add_stay(cal_solver_t *s, cal_var_t v, float priority, cal_constraint_t *out_cid);
extern cal_status_t  cal_optimize(cal_solver_t *s);
extern uint64_t      cal_pivot_count(const cal_solver_t *s);
extern size_t        cal_constraint_count(const cal_solver_t *s);
extern const char   *cal_last_error(const cal_solver_t *s);

const double CoreAutoLayoutVersionNumber = 34.0;
const unsigned char CoreAutoLayoutVersionString[] = "@(#)PROGRAM:CoreAutoLayout  PROJECT:CoreAutoLayout-34\n";
const double NSISEpsilon = 1e-8;
NSString *const NSLayoutErrorDomain = @"NSLayoutErrorDomain";

/* Standard Aqua symbolic spacings */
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
    double          _constant;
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
    if (variable && fabs(coefficient) > CAL_ZERO_TOL) {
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
    if (fabs(_constant) <= CAL_ZERO_TOL) _constant = 0.0;
}

- (void)addVariable:(NSISVariable *)variable coefficient:(double)coefficient {
    if (!variable || fabs(coefficient) <= CAL_ZERO_TOL) return;
    NSUInteger count = _vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        if (_vars[i] == variable) {
            double nc = [_coeffs[i] doubleValue] + coefficient;
            if (fabs(nc) <= CAL_ZERO_TOL) {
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
    if (!other || fabs(multiplier) <= CAL_ZERO_TOL) return;
    [self incrementConstant:other->_constant * multiplier];
    NSUInteger count = other->_vars.count;
    for (NSUInteger i = 0; i < count; i++) {
        [self addVariable:other->_vars[i]
              coefficient:[other->_coeffs[i] doubleValue] * multiplier];
    }
}

- (void)multiplyBy:(double)factor {
    if (fabs(factor) <= CAL_ZERO_TOL) {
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
    cal_var_t     cvMinX;
    cal_var_t     cvMinY;
    cal_var_t     cvWidth;
    cal_var_t     cvHeight;
}
@end

@implementation _CALItemVars
@end

@interface _CALConstraintMeta : NSObject {
@public
    cal_constraint_t cid;
    NSLayoutPriority priority;
    NSMutableArray  *vars;
}
@end

@implementation _CALConstraintMeta
@end

/* ========================================================================= */
/* NSISEngine                                                                */
/* ========================================================================= */

@implementation NSISEngine {
    cal_solver_t   *_solver;
    NSMapTable     *_varToCal;
    NSMapTable     *_markerToMeta;
    NSMapTable     *_editVars;
    NSMapTable     *_itemVars;
    NSMutableArray *_infeasibilityLog;
    BOOL            _logsInfeasibilityToStderr;
}

@synthesize logsInfeasibilityToStderr = _logsInfeasibilityToStderr;

- (instancetype)init {
    self = [super init];
    if (self) {
        _solver = cal_solver_create();
        _varToCal = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality
                                          valueOptions:NSPointerFunctionsStrongMemory];
        _markerToMeta = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality
                                              valueOptions:NSPointerFunctionsStrongMemory];
        _editVars = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality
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
        cal_solver_destroy(_solver);
        _solver = NULL;
    }
}

- (void)reset {
    cal_solver_reset(_solver);
    [_varToCal removeAllObjects];
    [_markerToMeta removeAllObjects];
    [_editVars removeAllObjects];
    [_itemVars removeAllObjects];
    [_infeasibilityLog removeAllObjects];
}

- (uint64_t)pivotCount {
    return cal_pivot_count(_solver);
}

- (NSUInteger)constraintCount {
    return (NSUInteger)cal_constraint_count(_solver);
}

- (NSArray *)unsatisfiabilityLog {
    return [_infeasibilityLog copy];
}

- (cal_var_t)_ensureCalVar:(NSISVariable *)variable {
    if (!variable) return CAL_VAR_NONE;
    NSNumber *boxed = [_varToCal objectForKey:variable];
    if (boxed) return (cal_var_t)[boxed unsignedIntValue];
    cal_var_t cv = cal_var_create(_solver);
    if (cv == CAL_VAR_NONE) return CAL_VAR_NONE;
    [_varToCal setObject:@(cv) forKey:variable];
    if (variable.valueRestriction == NSISVariableRestrictionNonNegative) {
        cal_term_t t = { cv, 1.0 };
        cal_add_constraint(_solver, &t, 1, 0.0, CAL_GEQ, CAL_PRIORITY_REQUIRED, NULL);
    }
    return cv;
}

- (NSISVariable *)createVariableWithName:(NSString *)name {
    return [self createVariableWithName:name valueRestriction:NSISVariableRestrictionNone];
}

- (NSISVariable *)createVariableWithName:(NSString *)name
                        valueRestriction:(NSISVariableValueRestriction)restriction {
    NSISVariable *v = [NSISVariable variableWithName:name valueRestriction:restriction];
    [self _ensureCalVar:v];
    return v;
}

- (double)valueForVariable:(NSISVariable *)variable {
    double val = 0.0;
    [self hasValue:&val forVariable:variable];
    return val;
}

- (BOOL)hasValue:(double *)outValue forVariable:(NSISVariable *)variable {
    if (!variable) return NO;
    NSNumber *boxed = [_varToCal objectForKey:variable];
    if (!boxed) {
        if (outValue) *outValue = 0.0;
        return NO;
    }
    cal_var_t cv = (cal_var_t)[boxed unsignedIntValue];
    if (!cal_var_exists(_solver, cv)) return NO;
    if (outValue) *outValue = cal_var_value(_solver, cv);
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

    /* If marker already installed, replace cleanly */
    if ([_markerToMeta objectForKey:marker]) {
        [self removeConstraintWithMarker:marker];
    }

    NSUInteger n = [expression variableCount];
    cal_term_t *terms = n ? (cal_term_t *)calloc(n, sizeof(cal_term_t)) : NULL;
    NSMutableArray *exprVars = [NSMutableArray arrayWithCapacity:n];
    __block size_t idx = 0;
    [expression enumerateVariablesAndCoefficientsUsingBlock:^(NSISVariable *var, double coeff, BOOL *stop) {
        (void)stop;
        cal_var_t cv = [self _ensureCalVar:var];
        if (cv != CAL_VAR_NONE) {
            terms[idx].var = cv;
            terms[idx].coeff = coeff;
            idx++;
            [exprVars addObject:var];
        }
    }];

    cal_rel_t crel = (relation == NSLayoutRelationLessThanOrEqual) ? CAL_LEQ
                   : (relation == NSLayoutRelationGreaterThanOrEqual) ? CAL_GEQ
                   : CAL_EQ;
    cal_constraint_t cid = CAL_CONSTRAINT_NONE;
    cal_status_t st = cal_add_constraint(_solver, terms, idx, expression.constant, crel, priority, &cid);
    free(terms);

    if (st != CAL_OK) {
        NSString *err = [NSString stringWithUTF8String:cal_last_error(_solver)];
        if (err.length == 0) err = [NSString stringWithFormat:@"solver status %d", (int)st];
        [self _recordInfeasibility:err marker:marker];
        if (outConflicts) {
            NSMutableArray *conflicts = [NSMutableArray arrayWithObject:marker];
            /* Collect required constraints touching the same variables */
            NSEnumerator *keyEnum = [_markerToMeta keyEnumerator];
            id existingMarker = nil;
            while ((existingMarker = [keyEnum nextObject]) != nil) {
                _CALConstraintMeta *meta = [_markerToMeta objectForKey:existingMarker];
                if (!meta || meta->priority < NSLayoutPriorityRequired) continue;
                BOOL shares = NO;
                for (NSISVariable *v in exprVars) {
                    if ([meta->vars indexOfObjectIdenticalTo:v] != NSNotFound) {
                        shares = YES;
                        break;
                    }
                }
                if (shares) {
                    [conflicts addObject:existingMarker];
                }
            }
            *outConflicts = conflicts;
        }
        return NO;
    }

    _CALConstraintMeta *meta = [[_CALConstraintMeta alloc] init];
    meta->cid = cid;
    meta->priority = priority;
    meta->vars = exprVars;
    [_markerToMeta setObject:meta forKey:marker];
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
    _CALConstraintMeta *meta = [_markerToMeta objectForKey:marker];
    if (!meta) return NO;
    cal_constraint_t cid = meta->cid;
    [_markerToMeta removeObjectForKey:marker];
    return cal_remove_constraint(_solver, cid) == CAL_OK;
}

- (BOOL)updateConstant:(double)newConstant forConstraintWithMarker:(id)marker {
    if (!marker) return NO;
    _CALConstraintMeta *meta = [_markerToMeta objectForKey:marker];
    if (!meta) return NO;
    cal_status_t st = cal_update_constant(_solver, meta->cid, newConstant);
    if (st != CAL_OK) {
        NSString *err = [NSString stringWithUTF8String:cal_last_error(_solver)];
        [self _recordInfeasibility:err marker:marker];
        return NO;
    }
    return YES;
}

- (BOOL)updatePriority:(NSLayoutPriority)newPriority forConstraintWithMarker:(id)marker {
    if (!marker) return NO;
    _CALConstraintMeta *meta = [_markerToMeta objectForKey:marker];
    if (!meta) return NO;
    cal_status_t st = cal_set_priority(_solver, meta->cid, newPriority);
    if (st != CAL_OK) {
        NSString *err = [NSString stringWithUTF8String:cal_last_error(_solver)];
        [self _recordInfeasibility:err marker:marker];
        return NO;
    }
    meta->priority = newPriority;
    return YES;
}

- (BOOL)addEditVariable:(NSISVariable *)variable priority:(NSLayoutPriority)priority {
    cal_var_t cv = [self _ensureCalVar:variable];
    if (cv == CAL_VAR_NONE) return NO;
    if (cal_add_edit_var(_solver, cv, priority) == CAL_OK) {
        [_editVars setObject:@(priority) forKey:variable];
        return YES;
    }
    return NO;
}

- (BOOL)suggestValue:(double)value forEditVariable:(NSISVariable *)variable {
    cal_var_t cv = [self _ensureCalVar:variable];
    if (cv == CAL_VAR_NONE) return NO;
    return cal_suggest_value(_solver, cv, value) == CAL_OK;
}

- (BOOL)removeEditVariable:(NSISVariable *)variable {
    if (!variable) return NO;
    NSNumber *boxed = [_varToCal objectForKey:variable];
    [_editVars removeObjectForKey:variable];
    if (!boxed) return NO;
    return cal_remove_edit_var(_solver, (cal_var_t)[boxed unsignedIntValue]) == CAL_OK;
}

- (BOOL)hasEditVariable:(NSISVariable *)variable {
    if (!variable) return NO;
    return [_editVars objectForKey:variable] != nil;
}

- (BOOL)addStayVariable:(NSISVariable *)variable
               priority:(NSLayoutPriority)priority
                 marker:(id)marker {
    if (!variable || !marker) return NO;
    if ([_markerToMeta objectForKey:marker]) {
        [self removeConstraintWithMarker:marker];
    }
    cal_var_t cv = [self _ensureCalVar:variable];
    if (cv == CAL_VAR_NONE) return NO;
    cal_constraint_t cid = CAL_CONSTRAINT_NONE;
    cal_status_t st = cal_add_stay(_solver, cv, priority, &cid);
    if (st != CAL_OK) return NO;
    _CALConstraintMeta *meta = [[_CALConstraintMeta alloc] init];
    meta->cid = cid;
    meta->priority = priority;
    meta->vars = [NSMutableArray arrayWithObject:variable];
    [_markerToMeta setObject:meta forKey:marker];
    return YES;
}

- (BOOL)optimize {
    return cal_optimize(_solver) == CAL_OK;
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
    iv->cvMinX   = [self _ensureCalVar:iv->minX];
    iv->cvMinY   = [self _ensureCalVar:iv->minY];
    iv->cvWidth  = [self _ensureCalVar:iv->width];
    iv->cvHeight = [self _ensureCalVar:iv->height];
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
    _CALItemVars *iv = [_itemVars objectForKey:item];
    if (iv != nil) {
        return NSMakeRect((CGFloat)cal_var_value(_solver, iv->cvMinX),
                          (CGFloat)cal_var_value(_solver, iv->cvMinY),
                          (CGFloat)cal_var_value(_solver, iv->cvWidth),
                          (CGFloat)cal_var_value(_solver, iv->cvHeight));
    }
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
    NSISLinearExpression *expr = [constraint nsis_linearExpressionInEngine:self];
    double newConst = expr ? expr.constant : -(double)constraint.constant;
    return [self updateConstant:newConst forConstraintWithMarker:constraint];
}

- (BOOL)updatePriorityForLayoutConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return NO;
    if ([constraint isKindOfClass:[NSContentSizeLayoutConstraint class]]) {
        NSContentSizeLayoutConstraint *csc = (NSContentSizeLayoutConstraint *)constraint;
        NSString *hugKey = [NSString stringWithFormat:@"csc-hug-%p", csc];
        NSString *compKey = [NSString stringWithFormat:@"csc-comp-%p", csc];
        BOOL ok1 = (csc.huggingPriority > 0.0)
                   ? [self updatePriority:(NSLayoutPriority)csc.huggingPriority forConstraintWithMarker:hugKey]
                   : NO;
        BOOL ok2 = (csc.compressionResistancePriority > 0.0)
                   ? [self updatePriority:(NSLayoutPriority)csc.compressionResistancePriority forConstraintWithMarker:compKey]
                   : NO;
        return ok1 || ok2;
    }
    return [self updatePriority:constraint.priority forConstraintWithMarker:constraint];
}

@end

/* ========================================================================= */
/* Helpers: RTL direction & baseline resolution                              */
/* ========================================================================= */

static id cal_view_for_item(id item) {
    if (!item) return nil;
    SEL owningSel = NSSelectorFromString(@"owningView");
    if ([item respondsToSelector:owningSel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        id ov = [item performSelector:owningSel];
#pragma clang diagnostic pop
        if (ov) return ov;
    }
    return item;
}

static BOOL cal_is_descendant(id child, id ancestor) {
    if (!child || !ancestor) return NO;
    id cur = cal_view_for_item(child);
    id anc = cal_view_for_item(ancestor);
    SEL svSel = NSSelectorFromString(@"superview");
    while (cur) {
        if (cur == anc) return YES;
        if (![cur respondsToSelector:svSel]) break;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        cur = [cur performSelector:svSel];
#pragma clang diagnostic pop
    }
    return NO;
}

static id cal_common_ancestor(id item1, id item2) {
    id v1 = cal_view_for_item(item1);
    id v2 = cal_view_for_item(item2);
    if (!v1) return v2;
    if (!v2 || v1 == v2) return v1;
    SEL svSel = NSSelectorFromString(@"superview");
    id a = v1;
    while (a) {
        id b = v2;
        while (b) {
            if (a == b) return a;
            if (![b respondsToSelector:svSel]) break;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
            b = [b performSelector:svSel];
#pragma clang diagnostic pop
        }
        if (![a respondsToSelector:svSel]) break;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        a = [a performSelector:svSel];
#pragma clang diagnostic pop
    }
    return v1;
}

static BOOL cal_item_is_rtl(id item) {
    id v = cal_view_for_item(item);
    if (!v) return NO;
    if ([v respondsToSelector:@selector(userInterfaceLayoutDirection)]) {
        return [(id<NSLayoutItem>)v userInterfaceLayoutDirection] == 1;
    }
    return NO;
}

static BOOL cal_attr_is_directional(NSLayoutAttribute attr) {
    return (attr == NSLayoutAttributeLeading || attr == NSLayoutAttributeTrailing);
}

static BOOL cal_constraint_is_rtl(id firstItem, NSLayoutAttribute attr1,
                                  id secondItem, NSLayoutAttribute attr2) {
    if (!cal_attr_is_directional(attr1) && !cal_attr_is_directional(attr2)) {
        return NO;
    }
    id ctx = nil;
    if (firstItem && secondItem) {
        if (cal_is_descendant(firstItem, secondItem)) {
            ctx = secondItem;
        } else if (cal_is_descendant(secondItem, firstItem)) {
            ctx = firstItem;
        } else {
            ctx = cal_common_ancestor(firstItem, secondItem);
        }
    } else {
        ctx = firstItem ?: secondItem;
    }
    return cal_item_is_rtl(ctx);
}

static void add_attribute_to_expr(NSISLinearExpression *expr,
                                  NSISEngine *engine,
                                  id item,
                                  NSLayoutAttribute attr,
                                  double scale,
                                  BOOL rtlMirror) {
    if (!item || attr == NSLayoutAttributeNotAnAttribute || fabs(scale) <= CAL_ZERO_TOL) return;
    switch (attr) {
        case NSLayoutAttributeLeft:
            [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeRight:
            [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine widthVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeLeading:
            if (rtlMirror) {
                /* Mirrored x-axis: leading_rtl = -(minX + width) */
                [expr addVariable:[engine minXVariableForItem:item] coefficient:-scale];
                [expr addVariable:[engine widthVariableForItem:item] coefficient:-scale];
            } else {
                [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
            }
            break;
        case NSLayoutAttributeTrailing:
            if (rtlMirror) {
                /* Mirrored x-axis: trailing_rtl = -minX */
                [expr addVariable:[engine minXVariableForItem:item] coefficient:-scale];
            } else {
                [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
                [expr addVariable:[engine widthVariableForItem:item] coefficient:scale];
            }
            break;
        case NSLayoutAttributeTop:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeFirstBaseline: {
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            if ([item respondsToSelector:@selector(firstBaselineOffsetFromTop)]) {
                double off = (double)[(id<NSLayoutItem>)item firstBaselineOffsetFromTop];
                [expr incrementConstant:off * scale];
            }
            break;
        }
        case NSLayoutAttributeBottom:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine heightVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeLastBaseline: {
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine heightVariableForItem:item] coefficient:scale];
            if ([item respondsToSelector:@selector(lastBaselineOffsetFromBottom)]) {
                double off = (double)[(id<NSLayoutItem>)item lastBaselineOffsetFromBottom];
                [expr incrementConstant:-off * scale];
            }
            break;
        }
        case NSLayoutAttributeWidth:
            [expr addVariable:[engine widthVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeHeight:
            [expr addVariable:[engine heightVariableForItem:item] coefficient:scale];
            break;
        case NSLayoutAttributeCenterX:
            if (rtlMirror) {
                [expr addVariable:[engine minXVariableForItem:item] coefficient:-scale];
                [expr addVariable:[engine widthVariableForItem:item] coefficient:-0.5 * scale];
            } else {
                [expr addVariable:[engine minXVariableForItem:item] coefficient:scale];
                [expr addVariable:[engine widthVariableForItem:item] coefficient:0.5 * scale];
            }
            break;
        case NSLayoutAttributeCenterY:
            [expr addVariable:[engine minYVariableForItem:item] coefficient:scale];
            [expr addVariable:[engine heightVariableForItem:item] coefficient:0.5 * scale];
            break;
        default:
            break;
    }
}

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
    return [_NSDistanceLayoutDimension distanceFromAnchor:self toAnchor:otherAnchor];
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
    return [_NSDistanceLayoutDimension distanceFromAnchor:self toAnchor:otherAnchor];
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
/* _NSDistanceLayoutDimension                                                */
/* ========================================================================= */

@implementation _NSDistanceLayoutDimension {
    NSLayoutAnchor *_minuend;
    NSLayoutAnchor *_subtrahend;
}

@synthesize minuend = _minuend;
@synthesize subtrahend = _subtrahend;

+ (instancetype)distanceFromAnchor:(NSLayoutAnchor *)subtrahend toAnchor:(NSLayoutAnchor *)minuend {
    _NSDistanceLayoutDimension *d = [[self alloc] init];
    d->_minuend = minuend;
    d->_subtrahend = subtrahend;
    d.item = minuend.item;
    d.attribute = minuend.attribute;
    d.name = @"distance";
    return d;
}

- (NSLayoutConstraint *)constraintEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_minuend.item
                                        attribute:_minuend.attribute
                                        relatedBy:NSLayoutRelationEqual
                                           toItem:_subtrahend.item
                                        attribute:_subtrahend.attribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintGreaterThanOrEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_minuend.item
                                        attribute:_minuend.attribute
                                        relatedBy:NSLayoutRelationGreaterThanOrEqual
                                           toItem:_subtrahend.item
                                        attribute:_subtrahend.attribute
                                       multiplier:1.0
                                         constant:c];
}

- (NSLayoutConstraint *)constraintLessThanOrEqualToConstant:(CGFloat)c {
    return [NSLayoutConstraint constraintWithItem:_minuend.item
                                        attribute:_minuend.attribute
                                        relatedBy:NSLayoutRelationLessThanOrEqual
                                           toItem:_subtrahend.item
                                        attribute:_subtrahend.attribute
                                       multiplier:1.0
                                         constant:c];
}

@end

/* ========================================================================= */
/* NSLayoutPoint & NSLayoutRect                                              */
/* ========================================================================= */

@implementation NSLayoutPoint {
    NSLayoutXAxisAnchor *_xAxisAnchor;
    NSLayoutYAxisAnchor *_yAxisAnchor;
}

@synthesize xAxisAnchor = _xAxisAnchor;
@synthesize yAxisAnchor = _yAxisAnchor;

+ (instancetype)layoutPointWithXAxisAnchor:(NSLayoutXAxisAnchor *)xAxisAnchor
                               yAxisAnchor:(NSLayoutYAxisAnchor *)yAxisAnchor {
    NSLayoutPoint *p = [[self alloc] init];
    p->_xAxisAnchor = xAxisAnchor;
    p->_yAxisAnchor = yAxisAnchor;
    return p;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[self class] layoutPointWithXAxisAnchor:_xAxisAnchor yAxisAnchor:_yAxisAnchor];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _xAxisAnchor = [coder decodeObjectForKey:@"NSLayoutPoint_x"];
        _yAxisAnchor = [coder decodeObjectForKey:@"NSLayoutPoint_y"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_xAxisAnchor) [coder encodeObject:_xAxisAnchor forKey:@"NSLayoutPoint_x"];
    if (_yAxisAnchor) [coder encodeObject:_yAxisAnchor forKey:@"NSLayoutPoint_y"];
}

- (NSLayoutPoint *)pointByOffsettingWithXOffset:(CGFloat)xOffset yOffset:(CGFloat)yOffset {
    (void)xOffset; (void)yOffset;
    return [self copy];
}

- (NSPoint)valueInItem:(id)item {
    (void)item;
    return NSZeroPoint;
}

- (NSArray *)constraintsEqualToLayoutPoint:(NSLayoutPoint *)otherPoint {
    if (!otherPoint || !_xAxisAnchor || !_yAxisAnchor) return @[];
    return @[
        [_xAxisAnchor constraintEqualToAnchor:otherPoint.xAxisAnchor],
        [_yAxisAnchor constraintEqualToAnchor:otherPoint.yAxisAnchor]
    ];
}

@end

@implementation NSLayoutRect {
    NSLayoutXAxisAnchor *_leadingAnchor;
    NSLayoutYAxisAnchor *_topAnchor;
    NSLayoutXAxisAnchor *_trailingAnchor;
    NSLayoutYAxisAnchor *_bottomAnchor;
    NSLayoutDimension   *_widthAnchor;
    NSLayoutDimension   *_heightAnchor;
    NSLayoutXAxisAnchor *_centerXAnchor;
    NSLayoutYAxisAnchor *_centerYAnchor;
}

@synthesize leadingAnchor = _leadingAnchor;
@synthesize topAnchor = _topAnchor;
@synthesize trailingAnchor = _trailingAnchor;
@synthesize bottomAnchor = _bottomAnchor;
@synthesize widthAnchor = _widthAnchor;
@synthesize heightAnchor = _heightAnchor;
@synthesize centerXAnchor = _centerXAnchor;
@synthesize centerYAnchor = _centerYAnchor;

+ (instancetype)layoutRectWithLeadingAnchor:(NSLayoutXAxisAnchor *)leadingAnchor
                                  topAnchor:(NSLayoutYAxisAnchor *)topAnchor
                                widthAnchor:(NSLayoutDimension *)widthAnchor
                               heightAnchor:(NSLayoutDimension *)heightAnchor {
    NSLayoutRect *r = [[self alloc] init];
    r->_leadingAnchor = leadingAnchor;
    r->_topAnchor = topAnchor;
    r->_widthAnchor = widthAnchor;
    r->_heightAnchor = heightAnchor;
    id item = leadingAnchor.item ?: topAnchor.item;
    r->_trailingAnchor = [NSLayoutXAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeTrailing name:@"trailing"];
    r->_bottomAnchor = [NSLayoutYAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeBottom name:@"bottom"];
    r->_centerXAnchor = [NSLayoutXAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeCenterX name:@"centerX"];
    r->_centerYAnchor = [NSLayoutYAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeCenterY name:@"centerY"];
    return r;
}

+ (instancetype)layoutRectWithLeadingAnchor:(NSLayoutXAxisAnchor *)leadingAnchor
                                  topAnchor:(NSLayoutYAxisAnchor *)topAnchor
                             trailingAnchor:(NSLayoutXAxisAnchor *)trailingAnchor
                               bottomAnchor:(NSLayoutYAxisAnchor *)bottomAnchor {
    NSLayoutRect *r = [[self alloc] init];
    r->_leadingAnchor = leadingAnchor;
    r->_topAnchor = topAnchor;
    r->_trailingAnchor = trailingAnchor;
    r->_bottomAnchor = bottomAnchor;
    id item = leadingAnchor.item ?: topAnchor.item;
    r->_widthAnchor = [NSLayoutDimension anchorWithItem:item attribute:NSLayoutAttributeWidth name:@"width"];
    r->_heightAnchor = [NSLayoutDimension anchorWithItem:item attribute:NSLayoutAttributeHeight name:@"height"];
    r->_centerXAnchor = [NSLayoutXAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeCenterX name:@"centerX"];
    r->_centerYAnchor = [NSLayoutYAxisAnchor anchorWithItem:item attribute:NSLayoutAttributeCenterY name:@"centerY"];
    return r;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[self class] layoutRectWithLeadingAnchor:_leadingAnchor
                                           topAnchor:_topAnchor
                                         widthAnchor:_widthAnchor
                                        heightAnchor:_heightAnchor];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _leadingAnchor = [coder decodeObjectForKey:@"NSLayoutRect_leading"];
        _topAnchor = [coder decodeObjectForKey:@"NSLayoutRect_top"];
        _widthAnchor = [coder decodeObjectForKey:@"NSLayoutRect_width"];
        _heightAnchor = [coder decodeObjectForKey:@"NSLayoutRect_height"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_leadingAnchor) [coder encodeObject:_leadingAnchor forKey:@"NSLayoutRect_leading"];
    if (_topAnchor) [coder encodeObject:_topAnchor forKey:@"NSLayoutRect_top"];
    if (_widthAnchor) [coder encodeObject:_widthAnchor forKey:@"NSLayoutRect_width"];
    if (_heightAnchor) [coder encodeObject:_heightAnchor forKey:@"NSLayoutRect_height"];
}

- (NSLayoutPoint *)topLeadingPoint {
    return [NSLayoutPoint layoutPointWithXAxisAnchor:_leadingAnchor yAxisAnchor:_topAnchor];
}

- (NSLayoutPoint *)bottomTrailingPoint {
    return [NSLayoutPoint layoutPointWithXAxisAnchor:_trailingAnchor yAxisAnchor:_bottomAnchor];
}

- (NSLayoutPoint *)centerPoint {
    return [NSLayoutPoint layoutPointWithXAxisAnchor:_centerXAnchor yAxisAnchor:_centerYAnchor];
}

- (NSRect)valueInItem:(id)item {
    (void)item;
    return NSZeroRect;
}

- (NSArray *)constraintsEqualToLayoutRect:(NSLayoutRect *)otherRect {
    if (!otherRect) return @[];
    NSMutableArray *res = [NSMutableArray arrayWithCapacity:4];
    if (_leadingAnchor && otherRect.leadingAnchor) [res addObject:[_leadingAnchor constraintEqualToAnchor:otherRect.leadingAnchor]];
    if (_topAnchor && otherRect.topAnchor)         [res addObject:[_topAnchor constraintEqualToAnchor:otherRect.topAnchor]];
    if (_widthAnchor && otherRect.widthAnchor)     [res addObject:[_widthAnchor constraintEqualToAnchor:otherRect.widthAnchor]];
    if (_heightAnchor && otherRect.heightAnchor)   [res addObject:[_heightAnchor constraintEqualToAnchor:otherRect.heightAnchor]];
    return res;
}

- (NSArray *)constraintsContainingLayoutRect:(NSLayoutRect *)otherRect {
    if (!otherRect) return @[];
    NSMutableArray *res = [NSMutableArray arrayWithCapacity:4];
    if (_leadingAnchor && otherRect.leadingAnchor)   [res addObject:[otherRect.leadingAnchor constraintGreaterThanOrEqualToAnchor:_leadingAnchor]];
    if (_topAnchor && otherRect.topAnchor)           [res addObject:[otherRect.topAnchor constraintGreaterThanOrEqualToAnchor:_topAnchor]];
    if (_trailingAnchor && otherRect.trailingAnchor) [res addObject:[_trailingAnchor constraintGreaterThanOrEqualToAnchor:otherRect.trailingAnchor]];
    if (_bottomAnchor && otherRect.bottomAnchor)     [res addObject:[_bottomAnchor constraintGreaterThanOrEqualToAnchor:otherRect.bottomAnchor]];
    return res;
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
    __weak id         _firstItem;
    __weak id         _secondItem;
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

- (nullable id)firstItem {
    return _firstItem;
}

- (nullable id)secondItem {
    return _secondItem;
}

- (void)_edenSetActiveFlag:(BOOL)active {
    _active = active;
}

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
        id decodedFirst  = [coder decodeObjectForKey:@"NSFirstItem"];
        id decodedSecond = [coder decodeObjectForKey:@"NSSecondItem"];
        _firstItem       = decodedFirst;
        _firstAttribute  = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSFirstAttribute"];
        _relation        = (NSLayoutRelation)[coder decodeIntegerForKey:@"NSRelation"];
        _secondItem      = decodedSecond;
        _secondAttribute = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSSecondAttribute"];
        _multiplier      = [coder containsValueForKey:@"NSMultiplier"]
                           ? (CGFloat)[coder decodeDoubleForKey:@"NSMultiplier"] : 1.0;
        double rawConst = 0.0;
        if ([coder containsValueForKey:@"NSConstantV2"]) {
            rawConst = [coder decodeDoubleForKey:@"NSConstantV2"];
        } else if ([coder containsValueForKey:@"NSConstant"]) {
            rawConst = [coder decodeDoubleForKey:@"NSConstant"];
        }
        if ([coder containsValueForKey:@"NSSymbolicConstant"]) {
            NSString *sym = [coder decodeObjectForKey:@"NSSymbolicConstant"];
            if ([sym isEqualToString:@"NSSpace"]) {
                BOOL isSuperview = (decodedFirst && decodedSecond &&
                                    (cal_is_descendant(decodedFirst, decodedSecond) ||
                                     cal_is_descendant(decodedSecond, decodedFirst)));
                CGFloat baseSpace = isSuperview ? kCALStandardSuperviewSpacing
                                                : kCALStandardSiblingSpacing;
                double symMult = [coder containsValueForKey:@"NSSymbolicConstantMultiplier"]
                                 ? [coder decodeDoubleForKey:@"NSSymbolicConstantMultiplier"] : 1.0;
                _constant = (CGFloat)(baseSpace * symMult);
            } else {
                _constant = (CGFloat)rawConst;
            }
        } else {
            _constant = (CGFloat)rawConst;
        }
        _priority = [coder containsValueForKey:@"NSPriority"]
                    ? [coder decodeFloatForKey:@"NSPriority"] : NSLayoutPriorityRequired;
        if (_priority <= 0.0f) _priority = NSLayoutPriorityRequired;
        _shouldBeArchived = [coder containsValueForKey:@"NSShouldBeArchived"]
                            ? [coder decodeBoolForKey:@"NSShouldBeArchived"] : YES;
        _identifier = [[coder decodeObjectForKey:@"NSIdentifier"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    id first = _firstItem;
    id second = _secondItem;
    if (first) [coder encodeConditionalObject:first forKey:@"NSFirstItem"];
    [coder encodeInteger:_firstAttribute forKey:@"NSFirstAttribute"];
    [coder encodeInteger:_relation forKey:@"NSRelation"];
    if (second) [coder encodeConditionalObject:second forKey:@"NSSecondItem"];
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
    if (fabsf(_priority - priority) <= 1e-6f) return;
    _priority = priority;
    NSISEngine *eng = _engine;
    if (eng) {
        [eng updatePriorityForLayoutConstraint:self];
        SEL dirtySel = NSSelectorFromString(@"_edenConstraintConstantDidChange:");
        id first = _firstItem;
        id second = _secondItem;
        id target = cal_view_for_item(first) ?: cal_view_for_item(second);
        if (target && [target respondsToSelector:dirtySel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
            [target performSelector:dirtySel withObject:self];
#pragma clang diagnostic pop
        }
    }
}

- (void)setConstant:(CGFloat)constant {
    if (fabs((double)(_constant - constant)) <= CAL_ZERO_TOL) return;
    _constant = constant;
    NSISEngine *eng = _engine;
    if (eng) {
        [eng updateConstantForLayoutConstraint:self];
    }
    /* Notify owning view subtree that layout needs to be re-applied */
    SEL dirtySel = NSSelectorFromString(@"_edenConstraintConstantDidChange:");
    id first = _firstItem;
    id second = _secondItem;
    id target = cal_view_for_item(first) ?: cal_view_for_item(second);
    if (target && [target respondsToSelector:dirtySel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:dirtySel withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)setActive:(BOOL)active {
    if (_active == active) return;
    _active = active;
    NSISEngine *eng = _engine;
    if (eng) {
        if (active) {
            [eng addLayoutConstraint:self];
        } else {
            [eng removeLayoutConstraint:self];
        }
    }
    SEL hookSel = active ? NSSelectorFromString(@"_edenInstallConstraint:")
                         : NSSelectorFromString(@"_edenUninstallConstraint:");
    id target = nil;
    id first = _firstItem;
    id second = _secondItem;
    id v1 = cal_view_for_item(first);
    id v2 = cal_view_for_item(second);
    if (v1 && [v1 respondsToSelector:hookSel]) {
        target = v1;
    } else if (v2 && [v2 respondsToSelector:hookSel]) {
        target = v2;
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
    id first = _firstItem;
    id second = _secondItem;
    if (!engine || !first || _firstAttribute == NSLayoutAttributeNotAnAttribute) return nil;
    NSISLinearExpression *expr = [NSISLinearExpression expression];
    BOOL rtlMirror = cal_constraint_is_rtl(first, _firstAttribute, second, _secondAttribute);
    /* firstItem.firstAttr - multiplier * secondItem.secondAttr - constant {==,<=,>=} 0 */
    add_attribute_to_expr(expr, engine, first, _firstAttribute, 1.0, rtlMirror);
    if (second && _secondAttribute != NSLayoutAttributeNotAnAttribute) {
        add_attribute_to_expr(expr, engine, second, _secondAttribute, -(double)_multiplier, rtlMirror);
    }
    [expr incrementConstant:-(double)_constant];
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
    if (!vertical) {
        NSUInteger dir = opts & NSLayoutFormatDirectionMask;
        if (dir == NSLayoutFormatDirectionLeftToRight) {
            leadAttr = NSLayoutAttributeLeft;
            trailAttr = NSLayoutAttributeRight;
        } else if (dir == NSLayoutFormatDirectionRightToLeft) {
            leadAttr = NSLayoutAttributeRight;
            trailAttr = NSLayoutAttributeLeft;
        }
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
/* SDK ABI Subclasses                                                        */
/* ========================================================================= */

@implementation NSIBPrototypingLayoutConstraint
@end

@implementation NSAutoresizingMaskLayoutConstraint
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
