/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockVisibility.swift -- visibility / full-screen / Spaces policy.
 *
 * The policy decides whether the Dock is shown, hidden for full screen, or
 * force-hidden.  The session adapters feed it the facts (active-space changes,
 * full-screen frontmost window heuristic, screen lock notifications), and the
 * policy maps them to a render decision.
 */

import Foundation

public struct VisibilityInput: Equatable {
    /// Active space reports suppressesDock (full-screen spaces).
    public var suppressesDockForSpace: Bool = false
    /// DockGlobals.fullScreen: a full-screen UI mode is active.
    public var uiModeFullscreen: Bool = false
    /// Exposé / Mission Control is capturing events (Dock stays visible).
    public var exposeCapturing: Bool = false
    /// Screen is locked / shield is active.
    public var screenLocked: Bool = false
    /// Reasons that force the Dock hidden regardless of overrides.
    public var forceHiddenReasons: Set<String> = []
    /// Explicit show overrides (pointer at the reveal edge, Exposé, ...).
    public var showOverrideFlags: Set<String> = []
    /// The bar is on the main/active display.
    public var displayIsMain: Bool = true
    /// A persistent override (e.g. debug show) keeps the Dock forced visible.
    public var dockForcedVisible: Bool = false

    public init() {}
}

public struct VisibilityDecision: Equatable {
    public var showsDock: Bool
    public var hiddenForFullscreen: Bool
    public var reason: String
    /// True when the policy system is holding the bar hidden and the edge
    /// reveal strip is the only way back in.
    public var edgeRevealAvailable: Bool

    public init(showsDock: Bool, hiddenForFullscreen: Bool, reason: String, edgeRevealAvailable: Bool = false) {
        self.showsDock = showsDock
        self.hiddenForFullscreen = hiddenForFullscreen
        self.reason = reason
        self.edgeRevealAvailable = edgeRevealAvailable
    }
}

public enum DockVisibilityPolicy {
    public static let reasonScreenLocked = "screen-locked"
    public static let reasonScreenSaver = "screen-saver"
    public static let reasonSuspend = "system-suspended"
    public static let reasonSessionInactive = "session-inactive"

    public static let overrideExpose = "expose"
    public static let overridePointerEdge = "pointer-edge"
    public static let overrideForcedVisible = "forced-visible"

    public static func evaluate(_ input: VisibilityInput) -> VisibilityDecision {
        let forcedVisible = input.dockForcedVisible || !input.showOverrideFlags.isEmpty

        if input.screenLocked {
            return VisibilityDecision(showsDock: false, hiddenForFullscreen: false,
                                      reason: reasonScreenLocked)
        }
        if !input.forceHiddenReasons.isEmpty {
            // A force-hidden reason always wins, even over Exposé overrides.
            let reason = input.forceHiddenReasons.sorted().first ?? "forced"
            return VisibilityDecision(showsDock: false, hiddenForFullscreen: false, reason: reason)
        }
        let fullscreen = input.suppressesDockForSpace || input.uiModeFullscreen
        if fullscreen && !forcedVisible {
            return VisibilityDecision(showsDock: false, hiddenForFullscreen: true,
                                      reason: "fullscreen", edgeRevealAvailable: true)
        }
        if input.exposeCapturing {
            return VisibilityDecision(showsDock: true, hiddenForFullscreen: false, reason: "expose")
        }
        return VisibilityDecision(showsDock: true, hiddenForFullscreen: fullscreen,
                                  reason: fullscreen ? "forced-visible" : "shown",
                                  edgeRevealAvailable: fullscreen)
    }
}

/// Mutable session-side state that produces a VisibilityInput.  Adapters call
/// the setters in response to notifications; the controller evaluates after
/// every change.
public final class DockVisibilityState {
    public private(set) var suppressesDockForSpace = false
    public private(set) var uiModeFullscreen = false
    public private(set) var exposeCapturing = false
    public private(set) var screenLocked = false
    public private(set) var forceHiddenReasons: Set<String> = []
    public private(set) var showOverrideFlags: Set<String> = []
    public var displayIsMain = true
    public var dockForcedVisible = false

    public init() {}

    public func setSpaceSuppressesDock(_ value: Bool) { suppressesDockForSpace = value }
    public func setUIModeFullscreen(_ value: Bool) { uiModeFullscreen = value }
    public func setExposeCapturing(_ value: Bool) { exposeCapturing = value }
    public func setScreenLocked(_ value: Bool) { screenLocked = value }
    public func forceHidden(reason: String) { forceHiddenReasons.insert(reason) }
    public func removeForceHidden(reason: String) { forceHiddenReasons.remove(reason) }
    public func setShowOverride(_ flag: String, _ on: Bool) {
        if on { showOverrideFlags.insert(flag) } else { showOverrideFlags.remove(flag) }
    }
    public func clearShowOverrides() { showOverrideFlags.removeAll() }

    public func makeInput() -> VisibilityInput {
        var input = VisibilityInput()
        input.suppressesDockForSpace = suppressesDockForSpace
        input.uiModeFullscreen = uiModeFullscreen
        input.exposeCapturing = exposeCapturing
        input.screenLocked = screenLocked
        input.forceHiddenReasons = forceHiddenReasons
        input.showOverrideFlags = showOverrideFlags
        input.displayIsMain = displayIsMain
        input.dockForcedVisible = dockForcedVisible
        return input
    }

    public func evaluate() -> VisibilityDecision {
        DockVisibilityPolicy.evaluate(makeInput())
    }
}
