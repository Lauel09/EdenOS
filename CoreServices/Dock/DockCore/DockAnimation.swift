/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockAnimation.swift -- time-stepped animation primitives for DockCore.
 *
 * Nothing here owns a timer.  DockFrameClock (driven by CADisplayLink on the
 * main run loop) calls step(now:) once per vblank while anything is moving;
 * when every value has settled the clock pauses the display link, so an idle
 * Dock burns no CPU.  All state is plain value types and deterministic.
 */

import Foundation

// MARK: - Easing

public enum DockEasing: Equatable {
    case linear
    case easeOutCubic
    case easeInOutSine
    case easeOutQuint
    case easeIn

    public func apply(_ t: Double) -> Double {
        let x = min(max(t, 0), 1)
        switch self {
        case .linear:
            return x
        case .easeIn:
            return x * x * x
        case .easeOutCubic:
            let inv = 1 - x
            return 1 - inv * inv * inv
        case .easeInOutSine:
            return 0.5 - 0.5 * cos(Double.pi * x)
        case .easeOutQuint:
            let inv = 1 - x
            return 1 - inv * inv * inv * inv * inv
        }
    }
}

// MARK: - Timed value (magnification ramp, auto-hide, label blend, stack reveal)

public struct AnimatedValue: Equatable {
    public private(set) var value: Double
    public private(set) var from: Double
    public private(set) var target: Double
    public private(set) var start: Double
    public private(set) var duration: Double
    public var easing: DockEasing
    public private(set) var active: Bool

    public init(_ value: Double = 0) {
        self.value = value
        self.from = value
        self.target = value
        self.start = 0
        self.duration = 0
        self.easing = .easeOutCubic
        self.active = false
    }

    public var isSettled: Bool { !active }

    /// Jump to a value with no animation.
    public mutating func snap(to newValue: Double) {
        value = newValue
        from = newValue
        target = newValue
        active = false
        duration = 0
    }

    /// Start (or retarget) a transition.  `duration <= 0` snaps immediately.
    public mutating func animate(to newTarget: Double, now: Double, duration newDuration: Double,
                                 easing newEasing: DockEasing = .easeOutCubic) {
        if abs(newTarget - target) < 1e-9 && (active || abs(value - newTarget) < 1e-9) {
            // Same destination already in flight: keep the existing curve.
            if active || abs(value - target) < 1e-9 { return }
        }
        if newDuration <= 0 || abs(newTarget - value) < 1e-9 {
            snap(to: newTarget)
            return
        }
        from = value
        target = newTarget
        start = now
        duration = newDuration
        easing = newEasing
        active = true
    }

    /// Advance to absolute media time `now`.  Returns true while animating.
    @discardableResult
    public mutating func step(to now: Double) -> Bool {
        guard active else { return false }
        let elapsed = now - start
        if elapsed <= 0 { return true }
        if elapsed >= duration {
            value = target
            active = false
            return false
        }
        let t = easing.apply(elapsed / duration)
        value = from + (target - from) * t
        return true
    }

    /// Reverse direction from the current value with a proportional duration.
    public mutating func retarget(to newTarget: Double, now: Double, fullDuration: Double,
                                  easing newEasing: DockEasing = .easeOutCubic) {
        let span = abs(target - from)
        let remaining = span > 1e-9 ? abs(newTarget - value) / span : 1
        let d = max(0.02, fullDuration * min(max(remaining, 0), 1))
        animate(to: newTarget, now: now, duration: d, easing: newEasing)
    }
}

// MARK: - Spring value (press scale, hover lift, stack item emphasis)

public struct SpringValue: Equatable {
    public var value: Double
    public var target: Double
    public var velocity: Double = 0
    public var stiffness: Double = 340
    public var damping: Double = 26
    public var mass: Double = 1.0
    public var epsilon: Double = 0.001

    public init(_ value: Double = 0, stiffness: Double = 340, damping: Double = 26) {
        self.value = value
        self.target = value
        self.stiffness = stiffness
        self.damping = damping
    }

    public var isSettled: Bool {
        abs(value - target) <= epsilon && abs(velocity) <= epsilon * 12
    }

    public mutating func snap(to newValue: Double) {
        value = newValue
        target = newValue
        velocity = 0
    }

    /// Advance by `dt` seconds using fixed 4 ms substeps for unconditional stability.
    @discardableResult
    public mutating func step(dt: Double) -> Bool {
        guard dt > 0, !isSettled else {
            if isSettled {
                value = target
                velocity = 0
            }
            return false
        }
        let total = min(dt, 0.05)
        let substeps = max(1, Int(ceil(total / 0.004)))
        let h = total / Double(substeps)
        for _ in 0..<substeps {
            let accel = (-stiffness * (value - target) - damping * velocity) / mass
            velocity += accel * h
            value += velocity * h
        }
        if isSettled {
            value = target
            velocity = 0
            return false
        }
        return true
    }
}

// MARK: - Bounce (Tile _bounce* launch feedback)

public struct BounceAnimation: Equatable {
    public var tileID: UInt32
    public var start: Double
    public var height: Double
    /// Hops: (duration, height factor).  Three decreasing hops.
    public static let hops: [(duration: Double, factor: Double)] = [
        (0.50, 1.0), (0.28, 0.55), (0.22, 0.28),
    ]

    public var totalDuration: Double {
        Self.hops.reduce(0) { $0 + $1.duration }
    }

    public init(tileID: UInt32, start: Double, height: Double = 26) {
        self.tileID = tileID
        self.start = start
        self.height = height
    }

    /// Upward offset at `now` (positive = away from the screen edge), 0 when done.
    public func offset(at now: Double) -> Double {
        var t = now - start
        if t <= 0 { return 0 }
        for hop in Self.hops {
            if t < hop.duration {
                let u = t / hop.duration
                // Parabolic arc: 4u(1-u) peaks at 1 in the middle of the hop.
                return height * hop.factor * 4 * u * (1 - u)
            }
            t -= hop.duration
        }
        return 0
    }

    public func isActive(at now: Double) -> Bool {
        now < start + totalDuration
    }
}

// MARK: - Per-bar animation state

public struct DockBarAnimations {
    /// 0 = rest, 1 = fully magnified.
    public var magnification = AnimatedValue(0)
    /// 1 = shown, 0 = hidden off-screen.
    public var autoHide = AnimatedValue(1)
    /// Shared hover label opacity blend.
    public var labelBlend = AnimatedValue(0)
    /// Expanded stack reveal (fan / grid).
    public var stackReveal = AnimatedValue(0)

    /// Per-tile press springs (target 0.94 while held, 1.0 otherwise).
    public var pressScales: [UInt32: SpringValue] = [:]
    /// Active launch bounces keyed by tile ID.
    public var bounces: [UInt32: BounceAnimation] = [:]

    public init() {}

    public mutating func pressScale(for tileID: UInt32) -> Double {
        pressScales[tileID]?.value ?? 1
    }

    public mutating func setPressed(tileID: UInt32?, now: Double) {
        // Release every tile that is no longer held.
        for (id, var spring) in pressScales where id != tileID {
            spring.target = 1.0
            pressScales[id] = spring
        }
        guard let id = tileID else { return }
        var spring = pressScales[id] ?? SpringValue(1.0, stiffness: 420, damping: 30)
        spring.target = 0.94
        if abs(spring.value - 1.0) < 0.002 { spring.value = 1.0 }
        pressScales[id] = spring
        _ = now
    }

    public mutating func clearPress() {
        for (id, var spring) in pressScales {
            spring.target = 1.0
            pressScales[id] = spring
        }
    }

    public mutating func startBounce(tileID: UInt32, now: Double, height: Double = 26) {
        bounces[tileID] = BounceAnimation(tileID: tileID, start: now, height: height)
    }

    public func bounceOffsets(at now: Double) -> [UInt32: CGFloat] {
        var out: [UInt32: CGFloat] = [:]
        for (id, b) in bounces where b.isActive(at: now) {
            out[id] = CGFloat(b.offset(at: now))
        }
        return out
    }

    public func pressScaleMap() -> [UInt32: CGFloat] {
        var out: [UInt32: CGFloat] = [:]
        for (id, spring) in pressScales where abs(spring.value - 1.0) > 0.0005 {
            out[id] = CGFloat(spring.value)
        }
        return out
    }

    /// Steps every property; returns true while anything still needs vblanks.
    @discardableResult
    public mutating func step(now: Double, dt: Double) -> Bool {
        var active = false
        if magnification.step(to: now) { active = true }
        if autoHide.step(to: now) { active = true }
        if labelBlend.step(to: now) { active = true }
        if stackReveal.step(to: now) { active = true }

        for (id, var spring) in pressScales {
            if spring.step(dt: dt) {
                active = true
                pressScales[id] = spring
            } else if spring.target == 1.0 {
                // Settled back at rest: drop the entry.
                pressScales.removeValue(forKey: id)
            } else {
                pressScales[id] = spring
            }
        }
        for id in bounces.keys {
            if let b = bounces[id], !b.isActive(at: now) {
                bounces.removeValue(forKey: id)
            } else {
                active = true
            }
        }
        return active
    }

    /// True when no animation is in flight (used to pause CADisplayLink).
    public var isIdle: Bool {
        !magnification.active && !autoHide.active && !labelBlend.active && !stackReveal.active &&
            bounces.isEmpty && pressScales.values.allSatisfy { $0.isSettled }
    }
}

// MARK: - Auto-hide timing

public enum DockAutoHideTiming {
    /// Hide animation duration in seconds: a logarithmic curve of the travel
    /// distance; the modifier preference scales it linearly.
    public static func hideDuration(travel: Double, modifier: Double) -> Double {
        let clampedTravel = max(1, travel)
        let base = 0.16 + 0.10 * log(1 + clampedTravel / 40)
        return max(0.05, base * max(0.1, modifier))
    }

    /// Show animation is slightly quicker than hiding.
    public static func showDuration(travel: Double, modifier: Double) -> Double {
        hideDuration(travel: travel, modifier: modifier) * 0.72
    }
}
