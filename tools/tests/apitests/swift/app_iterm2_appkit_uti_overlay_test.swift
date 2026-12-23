// SPDX-License-Identifier: MPL-2.0
// app_iterm2_appkit_uti_overlay_test.swift
// macOS-clean differential apitest for libswiftAppKit.dylib (12 symbols)
// and libswiftUniformTypeIdentifiers.dylib (1 symbol) required by
// iTerm2 3.7.10 & CotEditor 7.2.1.

import AppKit
import CoreGraphics
import Darwin
import Foundation
import UniformTypeIdentifiers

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

@main
struct AppIterm2AppKitUTIOverlayTest {
  static func main() {
    testIndexPath()
    testCGRectClipAndFill()
    testNSEventSpecialKey()
    testNSSoundBeep()
    testNSAnimationEffectShow()
    testUniformTypeIdentifiers()

    print("CHECKS=\(gChecks)")
    print("FAILS=\(gFails)")
    print("HB-APP-ITERM2-APPKIT-UTI-PROBE-DONE")
    if gFails != 0 {
      exit(1)
    }
  }

  static func testIndexPath() {
    var ip = IndexPath(item: 7, section: 2)
    let initOk = (ip.count == 2 && ip.section == 2 && ip.item == 7)
    emitCheck("ak_indexpath_init", "\(ip.section),\(ip.item)", ok: initOk)

    ip.item = 11
    let setOk = (ip.item == 11 && ip.section == 2)
    emitCheck("ak_indexpath_set_item", "\(ip.section),\(ip.item)", ok: setOk)
  }

  static func testCGRectClipAndFill() {
    let cs = CGColorSpaceCreateDeviceRGB()
    let width = 32
    let height = 32
    let bytesPerRow = width * 4
    let count = height * bytesPerRow
    let buf = UnsafeMutablePointer<UInt8>.allocate(capacity: count)
    buf.initialize(repeating: 0, count: count)
    defer { buf.deallocate() }

    guard let cgCtx = CGContext(
      data: buf,
      width: width,
      height: height,
      bitsPerComponent: 8,
      bytesPerRow: bytesPerRow,
      space: cs,
      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
    ) else {
      emitCheck("ak_cgrect_ctx", "nil", ok: false)
      return
    }
    emitCheck("ak_cgrect_ctx", "ok", ok: true)

    let nsCtx = NSGraphicsContext(cgContext: cgCtx, flipped: false)
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = nsCtx

    // CGRect.clip()
    cgCtx.saveGState()
    CGRect(x: 4, y: 6, width: 12, height: 14).clip()
    let clipBox = cgCtx.boundingBoxOfClipPath
    let clipOk = (clipBox.origin.x == 4 && clipBox.origin.y == 6 && clipBox.size.width == 12 && clipBox.size.height == 14)
    emitCheck("ak_cgrect_clip", "\(Int(clipBox.origin.x)),\(Int(clipBox.origin.y)),\(Int(clipBox.size.width)),\(Int(clipBox.size.height))", ok: clipOk)
    cgCtx.restoreGState()

    // CGRect.fill(using:)
    NSColor(srgbRed: 1.0, green: 0.0, blue: 0.0, alpha: 1.0).setFill()
    CGRect(x: 0, y: 0, width: 8, height: 8).fill(using: .copy)
    var nonZeroAlpha = 0
    for i in stride(from: 3, to: count, by: 4) {
      if buf[i] > 0 {
        nonZeroAlpha += 1
      }
    }
    emitCheck("ak_cgrect_fill", "\(nonZeroAlpha > 0)", ok: nonZeroAlpha > 0)

    NSGraphicsContext.restoreGraphicsState()
  }

  static func testNSEventSpecialKey() {
    let up = NSEvent.SpecialKey.upArrow
    let down = NSEvent.SpecialKey.downArrow
    emitCheck("ak_specialkey_raw", "\(up.rawValue),\(down.rawValue)", ok: up.rawValue == 0xF700 && down.rawValue == 0xF701)

    let eqTrue = isEqualGeneric(up, NSEvent.SpecialKey(rawValue: 0xF700))
    let eqFalse = isEqualGeneric(up, down)
    emitCheck("ak_specialkey_eq", "\(eqTrue),\(eqFalse)", ok: eqTrue && !eqFalse)

    let upStr = String(UnicodeScalar(0xF700)!)
    let downStr = String(UnicodeScalar(0xF701)!)
    let crStr = String(UnicodeScalar(0x000D)!)

    let evUp = NSEvent.keyEvent(
      with: .keyDown,
      location: .zero,
      modifierFlags: [],
      timestamp: 0,
      windowNumber: 0,
      context: nil,
      characters: upStr,
      charactersIgnoringModifiers: upStr,
      isARepeat: false,
      keyCode: 126
    )
    let evDown = NSEvent.keyEvent(
      with: .keyDown,
      location: .zero,
      modifierFlags: [],
      timestamp: 0,
      windowNumber: 0,
      context: nil,
      characters: downStr,
      charactersIgnoringModifiers: downStr,
      isARepeat: false,
      keyCode: 125
    )
    let evCR = NSEvent.keyEvent(
      with: .keyDown,
      location: .zero,
      modifierFlags: [],
      timestamp: 0,
      windowNumber: 0,
      context: nil,
      characters: crStr,
      charactersIgnoringModifiers: crStr,
      isARepeat: false,
      keyCode: 36
    )
    let evA = NSEvent.keyEvent(
      with: .keyDown,
      location: .zero,
      modifierFlags: [],
      timestamp: 0,
      windowNumber: 0,
      context: nil,
      characters: "a",
      charactersIgnoringModifiers: "a",
      isARepeat: false,
      keyCode: 0
    )

    emitCheck("ak_event_specialkey_up", "\(evUp?.specialKey == .upArrow)", ok: evUp?.specialKey == .upArrow)
    emitCheck("ak_event_specialkey_down", "\(evDown?.specialKey == .downArrow)", ok: evDown?.specialKey == .downArrow)
    emitCheck("ak_event_specialkey_cr", "\(evCR?.specialKey == .carriageReturn)", ok: evCR?.specialKey == .carriageReturn)
    emitCheck("ak_event_specialkey_letter_nil", "\(evA?.specialKey == nil)", ok: evA?.specialKey == nil)
  }

  static func testNSSoundBeep() {
    NSSound.beep()
    emitCheck("ak_nssound_beep", "ok", ok: true)
  }

  static func testNSAnimationEffectShow() {
    // Reference NSAnimationEffect.show(centeredAt:size:completionHandler:) so the
    // exact mangled symbol is dynamically bound at launch, and verify the function
    // value is callable without invoking GUI WindowServer animation in headless mode.
    let showFn: (NSAnimationEffect) -> (NSPoint, NSSize, @escaping () -> Void) -> Void = { effect in
      return { pt, sz, handler in
        effect.show(centeredAt: pt, size: sz, completionHandler: handler)
      }
    }
    let bound = showFn(.disappearingItemDefault)
    _ = bound
    emitCheck("ak_anim_effect_show_bound", "ok", ok: true)
  }

  static func testUniformTypeIdentifiers() {
    let pt = UTType.plainText
    let distinct = (pt != UTType.json)
    emitCheck("uti_plain_text", "\(pt.identifier),\(distinct)", ok: pt.identifier == "public.plain-text" && distinct)

    // Verify URLResourceValues.contentType getter symbol is exported and resolvable
    // in the loaded UniformTypeIdentifiers overlay on both host macOS and EdenOS.
    let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
    let sym = dlsym(
      rtldDefault,
      "$s10Foundation17URLResourceValuesV22UniformTypeIdentifiersE07contentE0AD6UTTypeVSgvg"
    )
    emitCheck("uti_url_resource_content_type_sym", "\(sym != nil)", ok: sym != nil)
  }
}
