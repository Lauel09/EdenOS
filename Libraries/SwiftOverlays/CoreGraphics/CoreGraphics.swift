// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin CoreGraphics Swift overlay for EdenOS (arm64 + x86_64).

@_exported import CoreFoundation
@_exported import CoreGraphics

@_silgen_name("CGContextGetTextPosition")
private func _c_CGContextGetTextPosition(_ c: CGContext) -> CGPoint

@_silgen_name("CGContextSetTextPosition")
private func _c_CGContextSetTextPosition(_ c: CGContext, _ x: CGFloat, _ y: CGFloat)

@_silgen_name("CGContextClip")
private func _c_CGContextClip(_ c: CGContext)

@_silgen_name("CGContextEOClip")
private func _c_CGContextEOClip(_ c: CGContext)

@_silgen_name("CGContextDrawImage")
private func _c_CGContextDrawImage(_ c: CGContext, _ rect: CGRect, _ image: CGImage)

@_silgen_name("CGContextDrawTiledImage")
private func _c_CGContextDrawTiledImage(_ c: CGContext, _ rect: CGRect, _ image: CGImage)

@_silgen_name("CGContextAddCurveToPoint")
private func _c_CGContextAddCurveToPoint(
  _ c: CGContext,
  _ cp1x: CGFloat,
  _ cp1y: CGFloat,
  _ cp2x: CGFloat,
  _ cp2y: CGFloat,
  _ x: CGFloat,
  _ y: CGFloat
)

@_silgen_name("CGContextAddArc")
private func _c_CGContextAddArc(
  _ c: CGContext,
  _ x: CGFloat,
  _ y: CGFloat,
  _ radius: CGFloat,
  _ startAngle: CGFloat,
  _ endAngle: CGFloat,
  _ clockwise: Int32
)

@_silgen_name("CGPathAddQuadCurveToPoint")
private func _c_CGPathAddQuadCurveToPoint(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ cpx: CGFloat,
  _ cpy: CGFloat,
  _ x: CGFloat,
  _ y: CGFloat
)

@_silgen_name("CGPathAddCurveToPoint")
private func _c_CGPathAddCurveToPoint(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ cp1x: CGFloat,
  _ cp1y: CGFloat,
  _ cp2x: CGFloat,
  _ cp2y: CGFloat,
  _ x: CGFloat,
  _ y: CGFloat
)

@_silgen_name("CGPathAddPath")
private func _c_CGPathAddPath(
  _ path1: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ path2: CGPath
)

@_silgen_name("CGPathMoveToPoint")
private func _c_CGPathMoveToPoint(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ x: CGFloat,
  _ y: CGFloat
)

@_silgen_name("CGPathAddArcToPoint")
private func _c_CGPathAddArcToPoint(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ x1: CGFloat,
  _ y1: CGFloat,
  _ x2: CGFloat,
  _ y2: CGFloat,
  _ radius: CGFloat
)

@_silgen_name("CGPathAddLineToPoint")
private func _c_CGPathAddLineToPoint(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ x: CGFloat,
  _ y: CGFloat
)

@_silgen_name("CGPathAddRect")
private func _c_CGPathAddRect(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ rect: CGRect
)

@_silgen_name("CGPathAddLines")
private func _c_CGPathAddLines(
  _ path: CGMutablePath,
  _ m: UnsafePointer<CGAffineTransform>?,
  _ points: UnsafePointer<CGPoint>,
  _ count: Int
)

@_silgen_name("CGAffineTransformEqualToTransform")
private func _c_CGAffineTransformEqualToTransform(
  _ t1: CGAffineTransform,
  _ t2: CGAffineTransform
) -> Bool

@_silgen_name("CGSizeEqualToSize")
private func _c_CGSizeEqualToSize(_ size1: CGSize, _ size2: CGSize) -> Bool

public enum CGPathFillRule : Int, Sendable {
  case winding
  case evenOdd
}

extension CGSize : @retroactive Equatable {
  public static func == (lhs: CGSize, rhs: CGSize) -> Bool {
    return _c_CGSizeEqualToSize(lhs, rhs)
  }
}

extension CGAffineTransform : @retroactive Equatable {
  public static var identity: CGAffineTransform {
    return CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
  }

  public static func == (lhs: CGAffineTransform, rhs: CGAffineTransform) -> Bool {
    return _c_CGAffineTransformEqualToTransform(lhs, rhs)
  }
}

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
  public var textPosition: CGPoint {
    get {
      return _c_CGContextGetTextPosition(self)
    }
    set {
      _c_CGContextSetTextPosition(self, newValue.x, newValue.y)
    }
  }

  public func clip(using rule: CGPathFillRule = .winding) {
    switch rule {
    case .winding:
      _c_CGContextClip(self)
    case .evenOdd:
      _c_CGContextEOClip(self)
    }
  }

  public func draw(_ image: CGImage, in rect: CGRect, byTiling: Bool = false) {
    if byTiling {
      _c_CGContextDrawTiledImage(self, rect, image)
    } else {
      _c_CGContextDrawImage(self, rect, image)
    }
  }

  public func addCurve(to end: CGPoint, control1: CGPoint, control2: CGPoint) {
    _c_CGContextAddCurveToPoint(
      self,
      control1.x,
      control1.y,
      control2.x,
      control2.y,
      end.x,
      end.y
    )
  }

  public func addArc(
    center: CGPoint,
    radius: CGFloat,
    startAngle: CGFloat,
    endAngle: CGFloat,
    clockwise: Bool
  ) {
    _c_CGContextAddArc(
      self,
      center.x,
      center.y,
      radius,
      startAngle,
      endAngle,
      clockwise ? 1 : 0
    )
  }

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

extension CGMutablePath {
  public func addPath(_ path: CGPath, transform: CGAffineTransform = .identity) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddPath(self, t, path)
    }
  }

  public func move(to point: CGPoint, transform: CGAffineTransform = .identity) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathMoveToPoint(self, t, point.x, point.y)
    }
  }

  public func addArc(
    tangent1End: CGPoint,
    tangent2End: CGPoint,
    radius: CGFloat,
    transform: CGAffineTransform = .identity
  ) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddArcToPoint(
        self,
        t,
        tangent1End.x,
        tangent1End.y,
        tangent2End.x,
        tangent2End.y,
        radius
      )
    }
  }

  public func addLine(to point: CGPoint, transform: CGAffineTransform = .identity) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddLineToPoint(self, t, point.x, point.y)
    }
  }

  public func addQuadCurve(
    to point: CGPoint,
    control: CGPoint,
    transform: CGAffineTransform = .identity
  ) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddQuadCurveToPoint(self, t, control.x, control.y, point.x, point.y)
    }
  }

  public func addCurve(
    to point: CGPoint,
    control1: CGPoint,
    control2: CGPoint,
    transform: CGAffineTransform
  ) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddCurveToPoint(
        self,
        t,
        control1.x,
        control1.y,
        control2.x,
        control2.y,
        point.x,
        point.y
      )
    }
  }

  public func addRect(_ rect: CGRect, transform: CGAffineTransform = .identity) {
    withUnsafePointer(to: transform) { t in
      _c_CGPathAddRect(self, t, rect)
    }
  }

  public func addLines(between points: [CGPoint], transform: CGAffineTransform = .identity) {
    points.withUnsafeBufferPointer { buf in
      if let base = buf.baseAddress, !buf.isEmpty {
        withUnsafePointer(to: transform) { t in
          _c_CGPathAddLines(self, t, base, buf.count)
        }
      }
    }
  }
}
