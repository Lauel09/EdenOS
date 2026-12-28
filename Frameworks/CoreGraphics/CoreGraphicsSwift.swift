// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift bindings compiled directly into CoreGraphics.framework.

@_exported import CoreFoundation
@_exported import CoreGraphics

@_silgen_name("CGContextShowGlyphsAtPositions")
private func _c_CGContextShowGlyphsAtPositions(
    _ c: CGContext,
    _ glyphs: UnsafePointer<CGGlyph>,
    _ positions: UnsafePointer<CGPoint>,
    _ count: Int
)

@_silgen_name("CGContextFillPath")
private func _c_CGContextFillPath(_ c: CGContext)

@_silgen_name("CGContextEOFillPath")
private func _c_CGContextEOFillPath(_ c: CGContext)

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

@_silgen_name("CGPathAddArc")
private func _c_CGPathAddArc(
    _ path: CGMutablePath,
    _ m: UnsafePointer<CGAffineTransform>?,
    _ x: CGFloat,
    _ y: CGFloat,
    _ radius: CGFloat,
    _ startAngle: CGFloat,
    _ endAngle: CGFloat,
    _ clockwise: Bool
)

@_silgen_name("CGPathAddLineToPoint")
private func _c_CGPathAddLineToPoint(
    _ path: CGMutablePath,
    _ m: UnsafePointer<CGAffineTransform>?,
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

@_silgen_name("CGPathAddQuadCurveToPoint")
private func _c_CGPathAddQuadCurveToPoint(
    _ path: CGMutablePath,
    _ m: UnsafePointer<CGAffineTransform>?,
    _ cpx: CGFloat,
    _ cpy: CGFloat,
    _ x: CGFloat,
    _ y: CGFloat
)

@_silgen_name("CGPathAddLines")
private func _c_CGPathAddLines(
    _ path: CGMutablePath,
    _ m: UnsafePointer<CGAffineTransform>?,
    _ points: UnsafePointer<CGPoint>,
    _ count: Int
)

@_silgen_name("CGPathCreateCopyByStrokingPath")
private func _c_CGPathCreateCopyByStrokingPath(
    _ path: CGPath,
    _ m: UnsafePointer<CGAffineTransform>?,
    _ lineWidth: CGFloat,
    _ lineCap: CGLineCap,
    _ lineJoin: CGLineJoin,
    _ miterLimit: CGFloat
) -> Unmanaged<CGPath>?

@_silgen_name("CGPathCreateMutable")
private func _c_CGPathCreateMutable() -> Unmanaged<CGMutablePath>

@_silgen_name("CGPathContainsPoint")
private func _c_CGPathContainsPoint(
    _ path: CGPath,
    _ m: UnsafePointer<CGAffineTransform>?,
    _ point: CGPoint,
    _ eoFill: Bool
) -> Bool

@_silgen_name("CGRectEqualToRect")
private func _c_CGRectEqualToRect(_ rect1: CGRect, _ rect2: CGRect) -> Bool

@_silgen_name("CGRectStandardize")
private func _c_CGRectStandardize(_ rect: CGRect) -> CGRect

public enum CGPathFillRule: Int, Sendable {
    case winding
    case evenOdd
}

extension CGRect: @retroactive Equatable {
    public static func == (lhs: CGRect, rhs: CGRect) -> Bool {
        return _c_CGRectEqualToRect(_c_CGRectStandardize(lhs), _c_CGRectStandardize(rhs))
    }
}

extension CGRect: @retroactive Hashable {
    public func hash(into hasher: inout Hasher) {
        let r = _c_CGRectStandardize(self)
        hasher.combine(Double(r.origin.x))
        hasher.combine(Double(r.origin.y))
        hasher.combine(Double(r.size.width))
        hasher.combine(Double(r.size.height))
    }
}

extension CGContext {
    public func showGlyphs(_ glyphs: [CGGlyph], at positions: [CGPoint]) {
        precondition(glyphs.count == positions.count, "glyphs and positions must have the same count")
        guard !glyphs.isEmpty else { return }
        glyphs.withUnsafeBufferPointer { gBuf in
            positions.withUnsafeBufferPointer { pBuf in
                if let gBase = gBuf.baseAddress, let pBase = pBuf.baseAddress {
                    _c_CGContextShowGlyphsAtPositions(self, gBase, pBase, gBuf.count)
                }
            }
        }
    }

    public func fillPath(using rule: CGPathFillRule = .winding) {
        switch rule {
        case .winding:
            _c_CGContextFillPath(self)
        case .evenOdd:
            _c_CGContextEOFillPath(self)
        }
    }
}

extension CGMutablePath {
    public func addPath(_ path: CGPath, transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathAddPath(self, t, path)
        }
    }

    public func move(to point: CGPoint, transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathMoveToPoint(self, t, point.x, point.y)
        }
    }

    public func addArc(
        center: CGPoint,
        radius: CGFloat,
        startAngle: CGFloat,
        endAngle: CGFloat,
        clockwise: Bool,
        transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    ) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathAddArc(self, t, center.x, center.y, radius, startAngle, endAngle, clockwise)
        }
    }

    public func addLine(to point: CGPoint, transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathAddLineToPoint(self, t, point.x, point.y)
        }
    }

    public func addCurve(
        to end: CGPoint,
        control1: CGPoint,
        control2: CGPoint,
        transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    ) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathAddCurveToPoint(
                self, t,
                control1.x, control1.y,
                control2.x, control2.y,
                end.x, end.y
            )
        }
    }

    public func addQuadCurve(
        to end: CGPoint,
        control: CGPoint,
        transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    ) {
        withUnsafePointer(to: transform) { t in
            _c_CGPathAddQuadCurveToPoint(
                self, t,
                control.x, control.y,
                end.x, end.y
            )
        }
    }

    public func addLines(between points: [CGPoint], transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)) {
        points.withUnsafeBufferPointer { buf in
            if let base = buf.baseAddress, !buf.isEmpty {
                withUnsafePointer(to: transform) { t in
                    _c_CGPathAddLines(self, t, base, buf.count)
                }
            }
        }
    }
}

extension CGPath {
    public func contains(
        _ point: CGPoint,
        using rule: CGPathFillRule = .winding,
        transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    ) -> Bool {
        return withUnsafePointer(to: transform) { t in
            _c_CGPathContainsPoint(self, t, point, rule == .evenOdd)
        }
    }

    public func copy(
        strokingWithWidth lineWidth: CGFloat,
        lineCap: CGLineCap,
        lineJoin: CGLineJoin,
        miterLimit: CGFloat,
        transform: CGAffineTransform = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    ) -> CGPath {
        return withUnsafePointer(to: transform) { t in
            if let stroked = _c_CGPathCreateCopyByStrokingPath(
                self, t, lineWidth, lineCap, lineJoin, miterLimit
            ) {
                return stroked.takeRetainedValue()
            }
            return _c_CGPathCreateMutable().takeRetainedValue()
        }
    }
}
