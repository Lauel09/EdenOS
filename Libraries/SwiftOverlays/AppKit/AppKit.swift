// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin AppKit Swift overlay for EdenOS (arm64 + x86_64).

@_exported import AppKit
import CoreGraphics
import Foundation

public func NSApplicationMain(
  _ argc: Int32,
  _ argv: UnsafeMutablePointer<UnsafeMutablePointer<CChar>?>
) -> Int32 {
  return argv.withMemoryRebound(to: UnsafePointer<CChar>.self, capacity: Int(argc)) { ptr in
    return __NSApplicationMain(argc, ptr)
  }
}

extension NSColor: _ExpressibleByColorLiteral {
  @nonobjc
  public required convenience init(
    _colorLiteralRed red: Float,
    green: Float,
    blue: Float,
    alpha: Float
  ) {
    self.init(
      srgbRed: CGFloat(red),
      green: CGFloat(green),
      blue: CGFloat(blue),
      alpha: CGFloat(alpha)
    )
  }
}

extension NSImage: _ExpressibleByImageLiteral {
  @nonobjc
  public required convenience init(imageLiteralResourceName name: String) {
    if let img = NSImage(named: name),
      let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil)
    {
      self.init(cgImage: cg, size: img.size)
    } else {
      self.init(size: NSSize(width: 0, height: 0))
    }
  }
}

extension NSGradient {
  public convenience init?(colorsAndLocations objects: (NSColor, CGFloat)...) {
    var colors: [NSColor] = []
    var locations: [CGFloat] = []
    colors.reserveCapacity(objects.count)
    locations.reserveCapacity(objects.count)
    for (c, loc) in objects {
      colors.append(c)
      locations.append(loc)
    }
    self.init(colors: colors, atLocations: locations, colorSpace: .genericRGB)
  }
}

extension Sequence where Element == (CGRect, NSColor) {
  public func fill(using operation: NSCompositingOperation = .copy) {
    for (rect, color) in self {
      color.setFill()
      __NSRectFillUsingOperation(rect, operation)
    }
  }
}

extension NSEdgeInsets: @retroactive Equatable {
  public static func == (lhs: NSEdgeInsets, rhs: NSEdgeInsets) -> Bool {
    return lhs.top == rhs.top
      && lhs.left == rhs.left
      && lhs.bottom == rhs.bottom
      && lhs.right == rhs.right
  }
}
