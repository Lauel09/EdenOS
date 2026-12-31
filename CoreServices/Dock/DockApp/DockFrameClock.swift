/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockFrameClock.swift -- vsync-paced frame source for the Dock.
 *
 * Wraps CADisplayLink.  Input and workspace events never draw anything: they
 * update DockCore state and call wake(); the link then ticks once per vblank
 * on the main run loop until the controller reports that everything settled,
 * at which point pause() stops the underlying CVDisplayLink.  An idle Dock
 * therefore schedules no wakeups at all.
 */

import Foundation
import QuartzCore

final class DockFrameClock: NSObject {

    /// Called on the main run loop once per vblank while the clock is awake.
    /// `now` is the vblank-aligned media time in seconds, `dt` the elapsed
    /// time since the previous tick (clamped to a sane range).
    var onFrame: ((_ now: Double, _ dt: Double) -> Void)?

    private var link: CADisplayLink?
    private var lastTimestamp: Double = 0
    private var lastFallbackNow: Double = 0
    private(set) var isRunning = false
    private(set) var tickCount: UInt64 = 0

    override init() {
        super.init()
        let link = DockHost.createDisplayLink(withTarget: self, selector: #selector(handleTick(_:))) as! CADisplayLink
        link.isPaused = true
        link.add(to: .main, forMode: .common)
        self.link = link
        lastFallbackNow = CACurrentMediaTime()
    }

    deinit {
        link?.invalidate()
        link = nil
    }

    /// Wake the clock.  Idempotent; safe to call from any input/event handler.
    func wake() {
        guard !isRunning, let link = link else { return }
        lastTimestamp = 0
        lastFallbackNow = CACurrentMediaTime()
        link.isPaused = false
        isRunning = true
    }

    /// Stop vblank delivery until the next wake().
    func pause() {
        guard isRunning, let link = link else { return }
        link.isPaused = true
        isRunning = false
    }

    /// Current media time (seconds).
    static func now() -> Double {
        CACurrentMediaTime()
    }

    @objc private func handleTick(_ sender: CADisplayLink) {
        let fallbackNow = CACurrentMediaTime()
        var now = sender.timestamp
        if !now.isFinite || now <= 0 {
            now = fallbackNow
        }
        var dt = lastTimestamp > 0 ? now - lastTimestamp : 0
        if dt <= 0 || !dt.isFinite {
            // First wake after a pause: use wall time so springs do not jump
            // and animations restart from their current value.
            dt = min(max(fallbackNow - lastFallbackNow, 0), 1.0 / 30.0)
        }
        dt = min(dt, 1.0 / 20.0)
        lastTimestamp = now
        lastFallbackNow = now
        tickCount &+= 1
        onFrame?(now, dt)
    }
}
