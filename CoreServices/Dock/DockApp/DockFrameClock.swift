/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockFrameClock.swift -- 60 Hz main-runloop frame source for the Dock.
 *
 * Drives ticks directly on CFRunLoopGetMain() via a repeating CFRunLoopTimer
 * while awake, avoiding cross-thread CVDisplayLink -> NSRunLoop delivery hops
 * that drop vblanks under heavy HID input.  When the controller reports that
 * everything settled, pause() invalidates the timer so an idle Dock schedules
 * zero wakeups.
 */

import Foundation
import CoreFoundation
import QuartzCore

final class DockFrameClock: NSObject {

    /// Called on the main run loop once per frame while the clock is awake.
    /// `now` is media time in seconds, `dt` the elapsed time since the
    /// previous tick (clamped to a sane range).
    var onFrame: ((_ now: Double, _ dt: Double) -> Void)?

    private var timer: CFRunLoopTimer?
    private var lastTimestamp: Double = 0
    private var lastFallbackNow: Double = 0
    private(set) var isRunning = false
    private(set) var tickCount: UInt64 = 0

    override init() {
        super.init()
        lastFallbackNow = CACurrentMediaTime()
    }

    deinit {
        pause()
    }

    /// Wake the clock.  Idempotent; safe to call from any input/event handler.
    func wake() {
        guard !isRunning else { return }
        lastTimestamp = 0
        lastFallbackNow = CACurrentMediaTime()
        let interval: CFTimeInterval = 1.0 / 60.0
        let t = CFRunLoopTimerCreateWithHandler(
            kCFAllocatorDefault,
            CFAbsoluteTimeGetCurrent(),
            interval,
            0,
            0
        ) { [weak self] _ in
            self?.handleTick()
        }
        if let t = t {
            CFRunLoopAddTimer(CFRunLoopGetMain(), t, .commonModes)
            self.timer = t
            isRunning = true
        }
    }

    /// Stop frame delivery until the next wake().
    func pause() {
        guard isRunning else { return }
        if let t = timer {
            CFRunLoopTimerInvalidate(t)
            timer = nil
        }
        isRunning = false
    }

    /// Current media time (seconds).
    static func now() -> Double {
        CACurrentMediaTime()
    }

    private func handleTick() {
        let now = CACurrentMediaTime()
        var dt = lastTimestamp > 0 ? now - lastTimestamp : 0
        if dt <= 0 || !dt.isFinite {
            // First wake after a pause: use wall time so springs do not jump
            // and animations restart from their current value.
            dt = min(max(now - lastFallbackNow, 0), 1.0 / 30.0)
        }
        dt = min(dt, 1.0 / 20.0)
        lastTimestamp = now
        lastFallbackNow = now
        tickCount &+= 1
        onFrame?(now, dt)
    }
}
