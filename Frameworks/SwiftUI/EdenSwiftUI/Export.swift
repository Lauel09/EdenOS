// SPDX-License-Identifier: MPL-2.0
// Export.swift — Canonical SwiftUI module re-exports and AppKit Color/Image bridges.

@_exported import SwiftUICore
@_exported import Combine
@_exported import Observation
@_exported import CoreGraphics
import AppKit

extension Color {
    public init(nsColor: NSColor) {
        if let rgb = nsColor.usingColorSpace(.sRGB) ?? nsColor.usingColorSpace(.deviceRGB) {
            self.init(
                red: Double(rgb.redComponent),
                green: Double(rgb.greenComponent),
                blue: Double(rgb.blueComponent),
                opacity: Double(rgb.alphaComponent)
            )
        } else {
            self.init(red: 0.5, green: 0.5, blue: 0.5, opacity: 1.0)
        }
    }
}

public func nsColorFromResolved(_ rgba: ResolvedRGBA) -> NSColor {
    NSColor(srgbRed: rgba.red, green: rgba.green, blue: rgba.blue, alpha: rgba.alpha)
}
