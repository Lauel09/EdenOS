// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for APP-COTEDITOR-CG-SWIFT-1 (CotEditor 7.2.1):
// Exercises all 13 CoreGraphics Swift symbols directly on host macOS and EdenOS.

import CoreGraphics
import Foundation

private var gChecks = 0
private var gFails = 0

private func record(_ name: String, _ ok: Bool, _ detail: String) {
    gChecks += 1
    if !ok { gFails += 1 }
    print("CHECK \(name): \(detail) ok=\(ok ? 1 : 0)")
}

@inline(never)
private func genericEquatableCheck<T: Equatable>(_ a: T, _ b: T) -> Bool {
    return a == b
}

@inline(never)
private func genericHashableCheck<T: Hashable>(_ items: [T]) -> Int {
    return Set(items).count
}

private func makeBitmapContext(width: Int, height: Int) -> (CGContext, [UInt8])? {
    let bytesPerRow = width * 4
    let data = UnsafeMutablePointer<UInt8>.allocate(capacity: bytesPerRow * height)
    data.initialize(repeating: 0, count: bytesPerRow * height)
    let cs = CGColorSpaceCreateDeviceRGB()
    let bitmapInfo = CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue)
    guard let ctx = CGContext(
        data: data,
        width: width,
        height: height,
        bitsPerComponent: 8,
        bytesPerRow: bytesPerRow,
        space: cs,
        bitmapInfo: bitmapInfo.rawValue
    ) else {
        data.deallocate()
        return nil
    }
    // Caller reads through ctx.data directly.
    return (ctx, [])
}

private func pixelAlpha(_ ctx: CGContext, x: Int, y: Int) -> UInt8 {
    guard let ptr = ctx.data else { return 0 }
    let bpr = ctx.bytesPerRow
    let h = ctx.height
    // In CGContext bitmap memory, row 0 is top (y = h - 1 in CG coords),
    // so test symmetric center/ring points or read both. For 64x64 symmetric
    // squares around (32, 32), (x, y) and (x, h - 1 - y) are identical.
    let row = h - 1 - y
    let offset = row * bpr + x * 4
    return ptr.load(fromByteOffset: offset + 3, as: UInt8.self)
}

@main
struct AppCotEditorCGSwiftProbe {
    static func main() {
        // 1. CGPathFillRule enum + metadata
        let wRule: CGPathFillRule = .winding
        let eoRule: CGPathFillRule = .evenOdd
        let fillRuleOk = (wRule.rawValue == 0)
            && (eoRule.rawValue == 1)
            && (CGPathFillRule(rawValue: 0) == .winding)
            && (CGPathFillRule(rawValue: 1) == .evenOdd)
            && (CGPathFillRule(rawValue: 99) == nil)
        record(
            "cgpath_fill_rule",
            fillRuleOk,
            "winding=\(wRule.rawValue) evenOdd=\(eoRule.rawValue)"
        )

        // 2. CGMutablePath.move(to:transform:) & addLine(to:transform:)
        let pLine = CGMutablePath()
        let xform1 = CGAffineTransform(translationX: 10, y: 20)
        pLine.move(to: CGPoint(x: 0, y: 0), transform: xform1)
        pLine.addLine(to: CGPoint(x: 30, y: 0), transform: xform1)
        pLine.addLine(to: CGPoint(x: 30, y: 40), transform: xform1)
        pLine.addLine(to: CGPoint(x: 0, y: 40), transform: xform1)
        pLine.closeSubpath()
        let bbLine = pLine.boundingBox
        let lineOk = (Int(bbLine.origin.x.rounded()) == 10)
            && (Int(bbLine.origin.y.rounded()) == 20)
            && (Int(bbLine.size.width.rounded()) == 30)
            && (Int(bbLine.size.height.rounded()) == 40)
            && pLine.contains(CGPoint(x: 25, y: 40))
            && !pLine.contains(CGPoint(x: 5, y: 5))
        record(
            "cgmutablepath_move_addline",
            lineOk,
            "bb=(\(Int(bbLine.origin.x.rounded())),\(Int(bbLine.origin.y.rounded())),\(Int(bbLine.size.width.rounded())),\(Int(bbLine.size.height.rounded())))"
        )

        // 3. CGMutablePath.addCurve(to:control1:control2:transform:)
        let pCurve = CGMutablePath()
        let xformCurve = CGAffineTransform(translationX: 5, y: 5)
        pCurve.move(to: CGPoint(x: 0, y: 0), transform: xformCurve)
        pCurve.addCurve(
            to: CGPoint(x: 100, y: 0),
            control1: CGPoint(x: 25, y: 60),
            control2: CGPoint(x: 75, y: 60),
            transform: xformCurve
        )
        let curPt = pCurve.currentPoint
        let bbCurve = pCurve.boundingBox
        let curveOk = !pCurve.isEmpty
            && (Int(curPt.x.rounded()) == 105)
            && (Int(curPt.y.rounded()) == 5)
            && (Int(bbCurve.origin.x.rounded()) == 5)
            && (Int(bbCurve.size.width.rounded()) == 100)
            && (bbCurve.size.height >= 40.0)
        record(
            "cgmutablepath_addcurve",
            curveOk,
            "end=(\(Int(curPt.x.rounded())),\(Int(curPt.y.rounded()))) w=\(Int(bbCurve.size.width.rounded())) h_ge40=\(bbCurve.size.height >= 40.0 ? 1 : 0)"
        )

        // 3b. CGMutablePath.addQuadCurve(to:control:transform:)
        let pQuad = CGMutablePath()
        let xformQuad = CGAffineTransform(translationX: 5, y: 5)
        pQuad.move(to: CGPoint(x: 0, y: 0), transform: xformQuad)
        pQuad.addQuadCurve(
            to: CGPoint(x: 100, y: 0),
            control: CGPoint(x: 50, y: 80),
            transform: xformQuad
        )
        let quadEnd = pQuad.currentPoint
        let bbQuad = pQuad.boundingBox
        let quadOk = !pQuad.isEmpty
            && (Int(quadEnd.x.rounded()) == 105)
            && (Int(quadEnd.y.rounded()) == 5)
            && (Int(bbQuad.origin.x.rounded()) == 5)
            && (Int(bbQuad.size.width.rounded()) == 100)
            && (bbQuad.size.height >= 39.0)
        record(
            "cgmutablepath_addquadcurve",
            quadOk,
            "end=(\(Int(quadEnd.x.rounded())),\(Int(quadEnd.y.rounded()))) w=\(Int(bbQuad.size.width.rounded())) h=\(Int(bbQuad.size.height.rounded()))"
        )

        // 4. CGMutablePath.addLines(between:transform:)
        let pLines = CGMutablePath()
        pLines.addLines(between: [], transform: .identity)
        let emptyAfterNoop = pLines.isEmpty
        let tri = [CGPoint(x: 0, y: 0), CGPoint(x: 40, y: 0), CGPoint(x: 20, y: 30)]
        pLines.addLines(between: tri, transform: CGAffineTransform(translationX: 5, y: 5))
        pLines.closeSubpath()
        let bbTri = pLines.boundingBox
        let linesOk = emptyAfterNoop
            && (Int(bbTri.origin.x.rounded()) == 5)
            && (Int(bbTri.origin.y.rounded()) == 5)
            && (Int(bbTri.size.width.rounded()) == 40)
            && (Int(bbTri.size.height.rounded()) == 30)
            && pLines.contains(CGPoint(x: 25, y: 15))
            && !pLines.contains(CGPoint(x: 2, y: 2))
        record(
            "cgmutablepath_addlines",
            linesOk,
            "empty_noop=\(emptyAfterNoop ? 1 : 0) bb=(\(Int(bbTri.origin.x.rounded())),\(Int(bbTri.origin.y.rounded())),\(Int(bbTri.size.width.rounded())),\(Int(bbTri.size.height.rounded())))"
        )

        // 5. CGMutablePath.addArc(center:radius:startAngle:endAngle:clockwise:transform:)
        let pArc = CGMutablePath()
        pArc.addArc(
            center: CGPoint(x: 50, y: 50),
            radius: 20,
            startAngle: 0,
            endAngle: CGFloat.pi * 2.0,
            clockwise: false,
            transform: .identity
        )
        pArc.closeSubpath()
        let bbArc = pArc.boundingBox
        let arcInside = pArc.contains(CGPoint(x: 50, y: 50))
        let arcOutside = !pArc.contains(CGPoint(x: 90, y: 90))
        let arcOk = !pArc.isEmpty
            && arcInside
            && arcOutside
            && (Int(bbArc.origin.x.rounded()) == 30)
            && (Int(bbArc.origin.y.rounded()) == 30)
            && (Int(bbArc.size.width.rounded()) == 40)
            && (Int(bbArc.size.height.rounded()) == 40)
        record(
            "cgmutablepath_addarc",
            arcOk,
            "inside=\(arcInside ? 1 : 0) outside=\(arcOutside ? 1 : 0) bb=(\(Int(bbArc.origin.x.rounded())),\(Int(bbArc.origin.y.rounded())),\(Int(bbArc.size.width.rounded())),\(Int(bbArc.size.height.rounded())))"
        )

        // 6. CGMutablePath.addPath(_:transform:)
        let sub = CGMutablePath()
        sub.move(to: CGPoint(x: 0, y: 0), transform: .identity)
        sub.addLine(to: CGPoint(x: 10, y: 10), transform: .identity)
        let combined = CGMutablePath()
        combined.addPath(sub, transform: CGAffineTransform(translationX: 100, y: 200))
        let bbComb = combined.boundingBox
        let addPathOk = !combined.isEmpty
            && (Int(bbComb.origin.x.rounded()) == 100)
            && (Int(bbComb.origin.y.rounded()) == 200)
            && (Int(bbComb.size.width.rounded()) == 10)
            && (Int(bbComb.size.height.rounded()) == 10)
        record(
            "cgmutablepath_addpath",
            addPathOk,
            "bb=(\(Int(bbComb.origin.x.rounded())),\(Int(bbComb.origin.y.rounded())),\(Int(bbComb.size.width.rounded())),\(Int(bbComb.size.height.rounded())))"
        )

        // 7. CGPath.copy(strokingWithWidth:lineCap:lineJoin:miterLimit:transform:)
        let baseSeg = CGMutablePath()
        baseSeg.move(to: CGPoint(x: 10, y: 20), transform: .identity)
        baseSeg.addLine(to: CGPoint(x: 50, y: 20), transform: .identity)
        let baseCGPath: CGPath = baseSeg
        let stroked = baseCGPath.copy(
            strokingWithWidth: 6.0,
            lineCap: .butt,
            lineJoin: .miter,
            miterLimit: 10.0,
            transform: .identity
        )
        let bbStroke = stroked.boundingBox
        let strokeCenter = stroked.contains(CGPoint(x: 30, y: 20))
        let strokeEdge = stroked.contains(CGPoint(x: 30, y: 22))
        let strokeOut = !stroked.contains(CGPoint(x: 30, y: 30))
        let strokeOk = !stroked.isEmpty
            && strokeCenter
            && strokeEdge
            && strokeOut
            && (Int(bbStroke.origin.x.rounded()) == 10)
            && (Int(bbStroke.origin.y.rounded()) == 17)
            && (Int(bbStroke.size.width.rounded()) == 40)
            && (Int(bbStroke.size.height.rounded()) == 6)
        record(
            "cgpath_copy_stroking",
            strokeOk,
            "in=\(strokeCenter ? 1 : 0) edge=\(strokeEdge ? 1 : 0) out=\(strokeOut ? 1 : 0) bb=(\(Int(bbStroke.origin.x.rounded())),\(Int(bbStroke.origin.y.rounded())),\(Int(bbStroke.size.width.rounded())),\(Int(bbStroke.size.height.rounded())))"
        )

        // 8. CGContext.fillPath(using:) with .winding vs .evenOdd
        var fillWindingOk = false
        var fillEvenOddOk = false
        var glyphsOk = false
        if let (ctx, _) = makeBitmapContext(width: 64, height: 64) {
            defer {
                if let ptr = ctx.data {
                    ptr.deallocate()
                }
            }
            ctx.setFillColor(red: 1.0, green: 0.0, blue: 0.0, alpha: 1.0)

            let addConcentric = {
                ctx.beginPath()
                ctx.addRect(CGRect(x: 4, y: 4, width: 56, height: 56))
                ctx.addRect(CGRect(x: 16, y: 16, width: 32, height: 32))
            }

            // Winding fill: both ring (10,32) and center (32,32) filled; outside (1,1) clear
            ctx.clear(CGRect(x: 0, y: 0, width: 64, height: 64))
            addConcentric()
            ctx.fillPath(using: .winding)
            let wOut = pixelAlpha(ctx, x: 1, y: 1)
            let wRing = pixelAlpha(ctx, x: 10, y: 32)
            let wCenter = pixelAlpha(ctx, x: 32, y: 32)
            fillWindingOk = (wOut == 0) && (wRing > 200) && (wCenter > 200)

            // Even-odd fill: ring (10,32) filled; center (32,32) punched out (0); outside (1,1) clear
            ctx.clear(CGRect(x: 0, y: 0, width: 64, height: 64))
            addConcentric()
            ctx.fillPath(using: .evenOdd)
            let eoOut = pixelAlpha(ctx, x: 1, y: 1)
            let eoRing = pixelAlpha(ctx, x: 10, y: 32)
            let eoCenter = pixelAlpha(ctx, x: 32, y: 32)
            fillEvenOddOk = (eoOut == 0) && (eoRing > 200) && (eoCenter == 0)

            // 9. CGContext.showGlyphs(_:at:)
            ctx.showGlyphs([], at: [])
            ctx.showGlyphs([0, 1], at: [CGPoint(x: 4, y: 12), CGPoint(x: 16, y: 12)])
            glyphsOk = (ctx.width == 64 && ctx.height == 64)
        }
        record(
            "cgcontext_fillpath_using",
            fillWindingOk && fillEvenOddOk,
            "winding=\(fillWindingOk ? 1 : 0) evenOdd=\(fillEvenOddOk ? 1 : 0)"
        )
        record(
            "cgcontext_showglyphs",
            glyphsOk,
            "invoked=\(glyphsOk ? 1 : 0)"
        )

        // 10. CGRect Equatable & Hashable (Set, Dictionary, and AnyHashable witness tables)
        let r1 = CGRect(x: 5, y: 10, width: 5, height: 10)
        let r2 = CGRect(x: 5, y: 10, width: 5, height: 10)
        let rOther = CGRect(x: 1, y: 2, width: 3, height: 4)
        let ah1 = AnyHashable(r1)
        let ah2 = AnyHashable(r2)
        let ahOther = AnyHashable(rOther)
        let eqBasic = (r1 == r2) && (r1 != rOther) && (CGRect.null == CGRect.null)
            && genericEquatableCheck(r1, r2)
            && !genericEquatableCheck(r1, rOther)
            && (ah1 == ah2) && (ah1 != ahOther)
        let hashSame = (r1.hashValue == r2.hashValue)
            && (ah1.hashValue == ah2.hashValue)
            && (genericHashableCheck([r1, r2, rOther]) == 2)
            && (Set<AnyHashable>([ah1, ah2, ahOther]).count == 2)
        let rectSet: Set<CGRect> = [r1, r2, rOther]
        let nullSet: Set<CGRect> = [CGRect.null, CGRect.null, CGRect.zero]
        var rectDict: [CGRect: String] = [:]
        rectDict[r1] = "primary"
        rectDict[rOther] = "secondary"
        let dictOk = (rectDict[r2] == "primary")
            && (rectDict[rOther] == "secondary")
            && (rectDict[CGRect.zero] == nil)
        let eqHashOk = eqBasic && hashSame && (rectSet.count == 2) && (nullSet.count == 2) && dictOk
        record(
            "cgrect_equatable_hashable",
            eqHashOk,
            "eq=\(eqBasic ? 1 : 0) hash=\(hashSame ? 1 : 0) set=\(rectSet.count) nullSet=\(nullSet.count) dict=\(dictOk ? 1 : 0)"
        )

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-APP-COTEDITOR-CG-SWIFT-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
