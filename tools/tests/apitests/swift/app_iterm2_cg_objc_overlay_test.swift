// SPDX-License-Identifier: MPL-2.0
// app_iterm2_cg_objc_overlay_test.swift
// macOS-clean differential apitest for libswiftCoreGraphics.dylib (14 symbols)
// and libswiftObjectiveC.dylib (1 symbol) required by iTerm2 3.7.10 & CotEditor 7.2.1.

import CoreGraphics
import Darwin
import ObjectiveC

private var gChecks = 0
private var gFails = 0

private func emitCheck(_ key: String, _ value: String, ok: Bool) {
  gChecks += 1
  if !ok {
    gFails += 1
  }
  print("CHECK \(key): \(value)")
}

private func isEqualGeneric<T: Equatable>(_ a: T, _ b: T) -> Bool {
  return a == b
}

private final class FixedHashObject : NSObject {
  override var hash: Int {
    return 0x12345678
  }
}

private func makeRGBAImage(width: Int, height: Int, r: UInt8, g: UInt8, b: UInt8, a: UInt8) -> CGImage? {
  let cs = CGColorSpaceCreateDeviceRGB()
  let bytesPerRow = width * 4
  let count = height * bytesPerRow
  let buf = UnsafeMutablePointer<UInt8>.allocate(capacity: count)
  defer { buf.deallocate() }
  for i in stride(from: 0, to: count, by: 4) {
    buf[i] = r
    buf[i + 1] = g
    buf[i + 2] = b
    buf[i + 3] = a
  }
  guard let ctx = CGContext(
    data: buf,
    width: width,
    height: height,
    bitsPerComponent: 8,
    bytesPerRow: bytesPerRow,
    space: cs,
    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
  ) else {
    return nil
  }
  return ctx.makeImage()
}

@main
struct AppIterm2CGObjCOverlayTest {
  static func main() {
    testCGPathFillRuleAndCGContext()
    testCGMutablePath()
    testEquatableConformances()
    testNSObjectRawHashValue()

    print("CHECKS=\(gChecks)")
    print("FAILS=\(gFails)")
    print("HB-APP-ITERM2-CG-OBJC-PROBE-DONE")
    if gFails != 0 {
      exit(1)
    }
  }

  static func testCGPathFillRuleAndCGContext() {
    let windingRule: CGPathFillRule = .winding
    let evenOddRule: CGPathFillRule = .evenOdd
    emitCheck("cg_fill_rule_distinct", "\(windingRule != evenOddRule)", ok: windingRule != evenOddRule)

    let cs = CGColorSpaceCreateDeviceRGB()
    let width = 32
    let height = 32
    let bytesPerRow = width * 4
    let count = height * bytesPerRow
    let buf = UnsafeMutablePointer<UInt8>.allocate(capacity: count)
    buf.initialize(repeating: 0, count: count)
    defer { buf.deallocate() }
    guard let ctx = CGContext(
      data: buf,
      width: width,
      height: height,
      bitsPerComponent: 8,
      bytesPerRow: bytesPerRow,
      space: cs,
      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
    ) else {
      emitCheck("cg_ctx_create", "nil", ok: false)
      return
    }
    emitCheck("cg_ctx_create", "ok", ok: true)

    // CGContext.textPosition setter + getter
    ctx.textPosition = CGPoint(x: 12.5, y: 24.0)
    let tp = ctx.textPosition
    let tpOk = (tp.x == 12.5 && tp.y == 24.0)
    emitCheck("cg_ctx_text_pos", "\(Int(tp.x * 10)),\(Int(tp.y * 10))", ok: tpOk)

    // CGContext.addCurve(to:control1:control2:)
    ctx.beginPath()
    ctx.move(to: CGPoint(x: 2, y: 2))
    ctx.addCurve(
      to: CGPoint(x: 20, y: 20),
      control1: CGPoint(x: 8, y: 2),
      control2: CGPoint(x: 14, y: 20)
    )
    let cp = ctx.currentPointOfPath
    let curveOk = (!ctx.isPathEmpty && cp.x == 20 && cp.y == 20)
    emitCheck("cg_ctx_add_curve", "\(Int(cp.x)),\(Int(cp.y))", ok: curveOk)
    ctx.beginPath()

    // CGContext.clip(using: .evenOdd) and .winding
    ctx.saveGState()
    ctx.addRect(CGRect(x: 4, y: 4, width: 16, height: 16))
    ctx.clip(using: .evenOdd)
    let eoBox = ctx.boundingBoxOfClipPath
    let eoOk = (eoBox.origin.x == 4 && eoBox.origin.y == 4 && eoBox.size.width == 16 && eoBox.size.height == 16)
    emitCheck("cg_ctx_clip_evenodd", "\(eoOk)", ok: eoOk)
    ctx.restoreGState()

    ctx.saveGState()
    ctx.addRect(CGRect(x: 2, y: 2, width: 10, height: 10))
    ctx.clip(using: .winding)
    let wBox = ctx.boundingBoxOfClipPath
    let wOk = (wBox.origin.x == 2 && wBox.origin.y == 2 && wBox.size.width == 10 && wBox.size.height == 10)
    emitCheck("cg_ctx_clip_winding", "\(wOk)", ok: wOk)
    ctx.restoreGState()

    // CGContext.draw(_:in:byTiling:)
    if let img = makeRGBAImage(width: 4, height: 4, r: 255, g: 0, b: 0, a: 255) {
      ctx.draw(img, in: CGRect(x: 0, y: 0, width: 8, height: 8), byTiling: false)
      ctx.draw(img, in: CGRect(x: 16, y: 16, width: 8, height: 8), byTiling: true)
      // Verify at least one pixel was drawn with non-zero alpha
      var nonZeroAlpha = 0
      for i in stride(from: 3, to: count, by: 4) {
        if buf[i] > 0 {
          nonZeroAlpha += 1
        }
      }
      emitCheck("cg_ctx_draw_image", "\(nonZeroAlpha > 0)", ok: nonZeroAlpha > 0)
    } else {
      emitCheck("cg_ctx_draw_image", "img_nil", ok: false)
    }
  }

  static func testCGMutablePath() {
    let tx = CGAffineTransform(translationX: 10, y: 20)

    // move(to:transform:) + addLine(to:transform:)
    let p1 = CGMutablePath()
    p1.move(to: CGPoint(x: 5, y: 5), transform: tx)
    let mPt = p1.currentPoint
    let moveOk = (mPt.x == 15 && mPt.y == 25)
    emitCheck("cg_path_move", "\(Int(mPt.x)),\(Int(mPt.y))", ok: moveOk)

    p1.addLine(to: CGPoint(x: 20, y: 20), transform: tx)
    let lPt = p1.currentPoint
    let lineOk = (lPt.x == 30 && lPt.y == 40)
    emitCheck("cg_path_add_line", "\(Int(lPt.x)),\(Int(lPt.y))", ok: lineOk)

    // addArc(tangent1End:tangent2End:radius:transform:)
    let pArc = CGMutablePath()
    pArc.move(to: CGPoint(x: 0, y: 0), transform: .identity)
    pArc.addArc(
      tangent1End: CGPoint(x: 20, y: 0),
      tangent2End: CGPoint(x: 20, y: 20),
      radius: 5,
      transform: .identity
    )
    let arcBox = pArc.boundingBox
    let arcOk = (!pArc.isEmpty && arcBox.width > 0 && arcBox.height > 0)
    emitCheck("cg_path_add_arc", "\(arcOk)", ok: arcOk)

    // addRect(_:transform:)
    let pRect = CGMutablePath()
    pRect.addRect(CGRect(x: 0, y: 0, width: 20, height: 30), transform: CGAffineTransform(translationX: 5, y: 10))
    let rBox = pRect.boundingBox
    let rectOk = (rBox.origin.x == 5 && rBox.origin.y == 10 && rBox.width == 20 && rBox.height == 30)
    emitCheck("cg_path_add_rect", "\(Int(rBox.origin.x)),\(Int(rBox.origin.y)),\(Int(rBox.width)),\(Int(rBox.height))", ok: rectOk)

    // addLines(between:transform:)
    let pLines = CGMutablePath()
    pLines.addLines(
      between: [CGPoint(x: 0, y: 0), CGPoint(x: 10, y: 0), CGPoint(x: 10, y: 15)],
      transform: CGAffineTransform(translationX: 2, y: 3)
    )
    let lnBox = pLines.boundingBox
    let linesOk = (lnBox.origin.x == 2 && lnBox.origin.y == 3 && lnBox.width == 10 && lnBox.height == 15)
    emitCheck("cg_path_add_lines", "\(Int(lnBox.origin.x)),\(Int(lnBox.origin.y)),\(Int(lnBox.width)),\(Int(lnBox.height))", ok: linesOk)

    // addPath(_:transform:)
    let sub = CGMutablePath()
    sub.addRect(CGRect(x: 0, y: 0, width: 10, height: 10), transform: .identity)
    let pCombined = CGMutablePath()
    pCombined.addPath(sub, transform: CGAffineTransform(translationX: 100, y: 200))
    let cBox = pCombined.boundingBox
    let addPathOk = (cBox.origin.x == 100 && cBox.origin.y == 200 && cBox.width == 10 && cBox.height == 10)
    emitCheck("cg_path_add_path", "\(Int(cBox.origin.x)),\(Int(cBox.origin.y)),\(Int(cBox.width)),\(Int(cBox.height))", ok: addPathOk)
  }

  static func testEquatableConformances() {
    let t1 = CGAffineTransform.identity
    let t2 = CGAffineTransform(a: 1, b: 0, c: 0, d: 1, tx: 0, ty: 0)
    let t3 = CGAffineTransform(translationX: 1, y: 0)
    emitCheck("cg_affine_eq_true", "\(t1 == t2)", ok: t1 == t2)
    emitCheck("cg_affine_eq_false", "\(t1 == t3)", ok: !(t1 == t3))

    let s1 = CGSize(width: 10, height: 20)
    let s2 = CGSize(width: 10, height: 20)
    let s3 = CGSize(width: 10, height: 21)
    let szEqTrue = isEqualGeneric(s1, s2)
    let szEqFalse = isEqualGeneric(s1, s3)
    emitCheck("cg_size_eq_true", "\(szEqTrue)", ok: szEqTrue)
    emitCheck("cg_size_eq_false", "\(szEqFalse)", ok: !szEqFalse)
  }

  static func testNSObjectRawHashValue() {
    let obj = FixedHashObject()
    let h0a = obj._rawHashValue(seed: 0)
    let h0b = obj._rawHashValue(seed: 0)
    let h42 = obj._rawHashValue(seed: 42)
    let intH42 = (0x12345678 as Int)._rawHashValue(seed: 42)
    emitCheck("objc_raw_hash_det", "\(h0a == h0b)", ok: h0a == h0b)
    emitCheck("objc_raw_hash_seed", "\(h0a != h42)", ok: h0a != h42)
    emitCheck("objc_raw_hash_matches_int", "\(h42 == intH42)", ok: h42 == intH42)
  }
}
