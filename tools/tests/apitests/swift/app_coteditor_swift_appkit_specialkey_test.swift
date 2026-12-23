// SPDX-License-Identifier: MPL-2.0
// Host-first + arm64 HVF differential parity test for APP-COTEDITOR-SWIFT-APPKIT-3
// (NSEvent.SpecialKey & NSEvent.specialKey for CotEditor 7.2.1).

import AppKit
import Foundation

private var totalChecks = 0
private var totalFails = 0

private func check(_ name: String, _ cond: Bool) {
  totalChecks += 1
  if cond {
    print("CHECK \(name): PASS")
  } else {
    totalFails += 1
    print("CHECK \(name): FAIL")
  }
}

private func assertSendable<T: Sendable>(_: T.Type) -> Bool {
  return true
}

@main
struct AppCoteditorSwiftAppKitSpecialKeyTest {
  static func main() {
    let allKeys: [(String, NSEvent.SpecialKey, Int)] = [
      ("upArrow", .upArrow, 0xF700),
      ("downArrow", .downArrow, 0xF701),
      ("leftArrow", .leftArrow, 0xF702),
      ("rightArrow", .rightArrow, 0xF703),
      ("f1", .f1, 0xF704),
      ("f2", .f2, 0xF705),
      ("f3", .f3, 0xF706),
      ("f4", .f4, 0xF707),
      ("f5", .f5, 0xF708),
      ("f6", .f6, 0xF709),
      ("f7", .f7, 0xF70A),
      ("f8", .f8, 0xF70B),
      ("f9", .f9, 0xF70C),
      ("f10", .f10, 0xF70D),
      ("f11", .f11, 0xF70E),
      ("f12", .f12, 0xF70F),
      ("f13", .f13, 0xF710),
      ("f14", .f14, 0xF711),
      ("f15", .f15, 0xF712),
      ("f16", .f16, 0xF713),
      ("f17", .f17, 0xF714),
      ("f18", .f18, 0xF715),
      ("f19", .f19, 0xF716),
      ("f20", .f20, 0xF717),
      ("f21", .f21, 0xF718),
      ("f22", .f22, 0xF719),
      ("f23", .f23, 0xF71A),
      ("f24", .f24, 0xF71B),
      ("f25", .f25, 0xF71C),
      ("f26", .f26, 0xF71D),
      ("f27", .f27, 0xF71E),
      ("f28", .f28, 0xF71F),
      ("f29", .f29, 0xF720),
      ("f30", .f30, 0xF721),
      ("f31", .f31, 0xF722),
      ("f32", .f32, 0xF723),
      ("f33", .f33, 0xF724),
      ("f34", .f34, 0xF725),
      ("f35", .f35, 0xF726),
      ("insert", .insert, 0xF727),
      ("deleteForward", .deleteForward, 0xF728),
      ("home", .home, 0xF729),
      ("begin", .begin, 0xF72A),
      ("end", .end, 0xF72B),
      ("pageUp", .pageUp, 0xF72C),
      ("pageDown", .pageDown, 0xF72D),
      ("printScreen", .printScreen, 0xF72E),
      ("scrollLock", .scrollLock, 0xF72F),
      ("pause", .pause, 0xF730),
      ("sysReq", .sysReq, 0xF731),
      ("break", .break, 0xF732),
      ("reset", .reset, 0xF733),
      ("stop", .stop, 0xF734),
      ("menu", .menu, 0xF735),
      ("user", .user, 0xF736),
      ("system", .system, 0xF737),
      ("print", .print, 0xF738),
      ("clearLine", .clearLine, 0xF739),
      ("clearDisplay", .clearDisplay, 0xF73A),
      ("insertLine", .insertLine, 0xF73B),
      ("deleteLine", .deleteLine, 0xF73C),
      ("insertCharacter", .insertCharacter, 0xF73D),
      ("deleteCharacter", .deleteCharacter, 0xF73E),
      ("prev", .prev, 0xF73F),
      ("next", .next, 0xF740),
      ("select", .select, 0xF741),
      ("execute", .execute, 0xF742),
      ("undo", .undo, 0xF743),
      ("redo", .redo, 0xF744),
      ("find", .find, 0xF745),
      ("help", .help, 0xF746),
      ("modeSwitch", .modeSwitch, 0xF747),
      ("enter", .enter, 0x0003),
      ("backspace", .backspace, 0x0008),
      ("tab", .tab, 0x0009),
      ("newline", .newline, 0x000A),
      ("formFeed", .formFeed, 0x000C),
      ("carriageReturn", .carriageReturn, 0x000D),
      ("backTab", .backTab, 0x0019),
      ("delete", .delete, 0x007F),
      ("lineSeparator", .lineSeparator, 0x2028),
      ("paragraphSeparator", .paragraphSeparator, 0x2029),
    ]

    var rawOK = true
    var scalarOK = true
    var roundtripOK = true
    var set = Set<NSEvent.SpecialKey>()
    var dict: [NSEvent.SpecialKey: String] = [:]

    for (name, key, expectedRaw) in allKeys {
      if key.rawValue != expectedRaw { rawOK = false }
      if Int(key.unicodeScalar.value) != expectedRaw { scalarOK = false }
      let reconstructed = NSEvent.SpecialKey(rawValue: expectedRaw)
      if reconstructed != key { roundtripOK = false }
      set.insert(key)
      dict[key] = name
    }

    check("all_82_raw_values", rawOK && allKeys.count == 82)
    check("all_82_unicode_scalars", scalarOK)
    check("all_82_raw_init_equatable", roundtripOK && NSEvent.SpecialKey.upArrow != .downArrow)
    check("all_82_hashable_set_dict", set.count == 82 && dict[.f35] == "f35" && dict[.carriageReturn] == "carriageReturn")
    check("special_key_sendable", assertSendable(NSEvent.SpecialKey.self))

    // Verify NSEvent.specialKey for every single SpecialKey constant
    var allEventsMatch = true
    for (_, key, _) in allKeys {
      let ch = String(key.unicodeScalar)
      guard let ev = NSEvent.keyEvent(
        with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
        windowNumber: 0, context: nil, characters: ch,
        charactersIgnoringModifiers: ch, isARepeat: false, keyCode: 0
      ) else {
        allEventsMatch = false
        break
      }
      if ev.specialKey != key {
        allEventsMatch = false
        break
      }
    }
    check("event_special_key_all_82", allEventsMatch)

    // Verify NSEvent.specialKey uses charactersIgnoringModifiers
    let shiftedTab = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [.shift], timestamp: 0,
      windowNumber: 0, context: nil, characters: "\u{19}",
      charactersIgnoringModifiers: "\t", isARepeat: false, keyCode: 48
    )
    check("event_special_key_ignores_modifiers", shiftedTab?.specialKey == .tab)

    // Verify nil cases: ASCII letter, Escape (0x1B), empty string, multi-char string
    let asciiEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: "a",
      charactersIgnoringModifiers: "a", isARepeat: false, keyCode: 0
    )
    check("event_special_key_ascii_nil", asciiEvent?.specialKey == nil)

    let escEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: "\u{1B}",
      charactersIgnoringModifiers: "\u{1B}", isARepeat: false, keyCode: 53
    )
    check("event_special_key_escape_nil", escEvent?.specialKey == nil)

    let emptyEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: "",
      charactersIgnoringModifiers: "", isARepeat: false, keyCode: 0
    )
    check("event_special_key_empty_nil", emptyEvent?.specialKey == nil)

    let multiEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: "\u{F700}a",
      charactersIgnoringModifiers: "\u{F700}a", isARepeat: false, keyCode: 126
    )
    check("event_special_key_multi_nil", multiEvent?.specialKey == nil)

    // Verify full macOS 0xF700...0xF8FF PUA range (512 scalars) and exact boundaries
    func probeSpecialKey(_ scalarVal: Int) -> NSEvent.SpecialKey? {
      guard let u = Unicode.Scalar(scalarVal) else { return nil }
      let s = String(u)
      return autoreleasepool {
        NSEvent.keyEvent(
          with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
          windowNumber: 0, context: nil, characters: s,
          charactersIgnoringModifiers: s, isARepeat: false, keyCode: 0
        )?.specialKey
      }
    }

    var puaRangeOK = true
    var puaCount = 0
    for v in 0xF700...0xF8FF {
      if let sk = probeSpecialKey(v), sk.rawValue == v && Int(sk.unicodeScalar.value) == v {
        puaCount += 1
      } else {
        puaRangeOK = false
      }
    }
    check("event_special_key_pua_f700_f8ff_all_512", puaRangeOK && puaCount == 512)
    check(
      "event_special_key_pua_boundaries",
      probeSpecialKey(0xF6FF) == nil
        && probeSpecialKey(0xF700)?.rawValue == 0xF700
        && probeSpecialKey(0xF747)?.rawValue == 0xF747
        && probeSpecialKey(0xF748)?.rawValue == 0xF748
        && probeSpecialKey(0xF8FF)?.rawValue == 0xF8FF
        && probeSpecialKey(0xF900) == nil
    )

    var totalAccepted = 0
    for range in [0x0000...0x00FF, 0x2000...0x203F, 0xF6F0...0xF910] {
      for v in range {
        if probeSpecialKey(v) != nil {
          totalAccepted += 1
        }
      }
    }
    check("event_special_key_total_accepted_522", totalAccepted == 522)

    print("CHECKS=\(totalChecks)")
    print("FAILS=\(totalFails)")
    print("HB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE")
  }
}
