/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CASpringAnimation.h>
#include <float.h>
#include <math.h>

static const double kCASpringSettleEpsilon = 0.001;

@implementation CASpringAnimation

- (void)_initSpringDefaults {
    _mass = 1.0;
    _stiffness = 100.0;
    _damping = 10.0;
    _initialVelocity = 0.0;
    _allowsOverdamping = NO;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        [self _initSpringDefaults];
    }
    return self;
}

- (instancetype)initWithKeyPath:(NSString *)keyPath {
    self = [super initWithKeyPath:keyPath];
    if (self != nil) {
        [self _initSpringDefaults];
    }
    return self;
}

- (instancetype)initWithPerceptualDuration:(CFTimeInterval)perceptualDuration
                                    bounce:(CGFloat)bounce {
    self = [self init];
    if (self != nil) {
        double p = perceptualDuration > 0.0 ? perceptualDuration : 0.5;
        double b = (double)bounce;
        if (b < -1.0) {
            b = -1.0;
        } else if (b > 1.0) {
            b = 1.0;
        }
        double omega0 = (2.0 * M_PI) / p;
        double zeta = (b >= 0.0) ? (1.0 - b) : (1.0 / (1.0 + b));
        _mass = 1.0;
        _stiffness = omega0 * omega0;
        _damping = 2.0 * zeta * omega0;
        _allowsOverdamping = YES;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    CASpringAnimation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_mass = _mass;
        copy->_stiffness = _stiffness;
        copy->_damping = _damping;
        copy->_initialVelocity = _initialVelocity;
        copy->_allowsOverdamping = _allowsOverdamping;
    }
    return copy;
}

- (CGFloat)mass {
    return _mass;
}

- (void)setMass:(CGFloat)mass {
    _mass = mass;
}

- (CGFloat)stiffness {
    return _stiffness;
}

- (void)setStiffness:(CGFloat)stiffness {
    _stiffness = stiffness;
}

- (CGFloat)damping {
    return _damping;
}

- (void)setDamping:(CGFloat)damping {
    _damping = damping;
}

- (CGFloat)initialVelocity {
    return _initialVelocity;
}

- (void)setInitialVelocity:(CGFloat)initialVelocity {
    _initialVelocity = initialVelocity;
}

- (BOOL)allowsOverdamping {
    return _allowsOverdamping;
}

- (void)setAllowsOverdamping:(BOOL)allowsOverdamping {
    _allowsOverdamping = allowsOverdamping;
}

- (CFTimeInterval)perceptualDuration {
    double m = _mass > 0.0 ? (double)_mass : 1.0;
    double k = _stiffness > 0.0 ? (double)_stiffness : 100.0;
    return (2.0 * M_PI) / sqrt(k / m);
}

- (CGFloat)bounce {
    double m = _mass > 0.0 ? (double)_mass : 1.0;
    double k = _stiffness > 0.0 ? (double)_stiffness : 100.0;
    double c = _damping >= 0.0 ? (double)_damping : 0.0;
    double omega0 = sqrt(k / m);
    double zeta = c / (2.0 * m * omega0);
    if (zeta <= 1.0) {
        return (CGFloat)(1.0 - zeta);
    }
    return (CGFloat)((1.0 / zeta) - 1.0);
}

- (CFTimeInterval)settlingDuration {
    double m = (double)_mass;
    double k = (double)_stiffness;
    double c = (double)_damping;
    double v0 = (double)_initialVelocity;

    if (m <= 0.0 || k <= 0.0) {
        return 0.0;
    }
    if (c <= 0.0) {
        return (CFTimeInterval)FLT_MAX;
    }

    double beta = c / (2.0 * m);
    double omega0 = sqrt(k / m);

    if (beta < omega0) {
        /* Underdamped: envelope bound matches CoreAnimation's closed-form formula. */
        double wd = sqrt(omega0 * omega0 - beta * beta);
        double amp = 1.0 + fabs(beta - v0) / wd;
        double t = log(amp / kCASpringSettleEpsilon) / beta;
        return t > 0.0 ? t : 0.0;
    }

    if (!_allowsOverdamping || fabs(beta - omega0) < 1e-12) {
        /* Critically damped (or overdamped clamped to critical): step by 0.1s. */
        double b = omega0;
        double coeff = b - v0;
        double t = 0.0;
        for (int step = 1; step <= 10000; step++) {
            t = 0.1 * (double)step;
            double y = (1.0 + coeff * t) * exp(-b * t);
            if (fabs(y) < kCASpringSettleEpsilon) {
                return t;
            }
        }
        return t;
    }

    /* Overdamped with allowsOverdamping == YES */
    double gamma = sqrt(beta * beta - omega0 * omega0);
    double r1 = -beta + gamma;
    double r2 = -beta - gamma;
    double denom = r1 - r2;
    double c1 = (-v0 - r2) / denom;
    double c2 = (r1 + v0) / denom;
    double t = 0.0;
    for (int step = 1; step <= 10000; step++) {
        t = 0.1 * (double)step;
        double y = c1 * exp(r1 * t) + c2 * exp(r2 * t);
        if (fabs(y) < kCASpringSettleEpsilon) {
            return t;
        }
    }
    return t;
}

@end
