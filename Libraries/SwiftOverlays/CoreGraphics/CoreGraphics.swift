// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin CoreGraphics Swift overlay for EdenOS (arm64 + x86_64).

@_exported import CoreFoundation
@_exported import CoreGraphics

extension CGColor {
  public var components: [CGFloat]? {
    let n = numberOfComponents
    guard n > 0, let ptr = __unsafeComponents else { return nil }
    return Array(UnsafeBufferPointer(start: ptr, count: n))
  }

  public class var white: CGColor {
    return CGColor(gray: 1.0, alpha: 1.0)
  }

  public class var black: CGColor {
    return CGColor(gray: 0.0, alpha: 1.0)
  }

  public class var clear: CGColor {
    return CGColor(gray: 0.0, alpha: 0.0)
  }
}

extension CGContext {
  public func move(to point: CGPoint) {
    __moveTo(x: point.x, y: point.y)
  }

  public func addLine(to point: CGPoint) {
    __addLineTo(x: point.x, y: point.y)
  }

  public func addLines(between points: [CGPoint]) {
    points.withUnsafeBufferPointer { buf in
      if let base = buf.baseAddress, !buf.isEmpty {
        __addLines(between: base, count: buf.count)
      }
    }
  }

  public func addRects(_ rects: [CGRect]) {
    rects.withUnsafeBufferPointer { buf in
      if let base = buf.baseAddress, !buf.isEmpty {
        __addRects(base, count: buf.count)
      }
    }
  }

  public func setLineDash(phase: CGFloat, lengths: [CGFloat]) {
    lengths.withUnsafeBufferPointer { buf in
      __setLineDash(phase: phase, lengths: buf.baseAddress, count: buf.count)
    }
  }
}
