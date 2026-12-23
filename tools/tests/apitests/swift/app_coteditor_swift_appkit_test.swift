// SPDX-License-Identifier: MPL-2.0
// Host-first + arm64 HVF differential parity test for APP-COTEDITOR-SWIFT-APPKIT-2
// (libswiftAppKit.dylib Swift AppKit overlay symbols for CotEditor 7.2.1).

import AppKit
import CoreGraphics
import DeveloperToolsSupport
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

private struct CustomInvalidation: NSViewInvalidating {
  func invalidate(view: NSView) {
    if let v = view as? InvalidatingTestView {
      v.customInvalidationCount += 1
    }
  }
}

private final class InvalidatingTestView: NSView {
  var customInvalidationCount = 0
  var displayInvalidationCount = 0

  override var needsDisplay: Bool {
    get { return super.needsDisplay }
    set {
      if newValue {
        displayInvalidationCount += 1
      }
      super.needsDisplay = newValue
    }
  }

  @Invalidating(.display)
  var highlightColorTag: Int = 1

  @Invalidating(CustomInvalidation())
  var customTag: String = "init"
}

private final class ViewLoadingTestController: NSViewController {
  var loadViewCount = 0

  @ViewLoading
  var loadedNumber: Int

  override func loadView() {
    loadViewCount += 1
    loadedNumber = 42
    self.view = NSView(frame: NSRect(x: 0, y: 0, width: 120, height: 80))
  }
}

private final class PreSetViewLoadingController: NSViewController {
  var loadViewCount = 0

  @ViewLoading
  var presetNumber: Int

  override func loadView() {
    loadViewCount += 1
    self.view = NSView(frame: NSRect(x: 0, y: 0, width: 120, height: 80))
  }
}

@main
struct AppCoteditorSwiftAppKitTest {
  static func main() {
    // 1. NSEvent.SpecialKey raw values, unicodeScalar, Equatable, Hashable, and all CotEditor keys
    let expectedKeys: [(String, NSEvent.SpecialKey, Int)] = [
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
      ("deleteForward", .deleteForward, 0xF728),
      ("home", .home, 0xF729),
      ("end", .end, 0xF72B),
      ("pageUp", .pageUp, 0xF72C),
      ("pageDown", .pageDown, 0xF72D),
      ("clearLine", .clearLine, 0xF739),
      ("clearDisplay", .clearDisplay, 0xF73A),
      ("help", .help, 0xF746),
      ("enter", .enter, 0x0003),
      ("backspace", .backspace, 0x0008),
      ("tab", .tab, 0x0009),
      ("newline", .newline, 0x000A),
      ("formFeed", .formFeed, 0x000C),
      ("carriageReturn", .carriageReturn, 0x000D),
      ("backTab", .backTab, 0x0019),
      ("delete", .delete, 0x007F),
    ]

    var allRawMatch = true
    var allScalarMatch = true
    var keySet = Set<NSEvent.SpecialKey>()
    for (_, key, expectedRaw) in expectedKeys {
      if key.rawValue != expectedRaw { allRawMatch = false }
      if Int(key.unicodeScalar.value) != expectedRaw { allScalarMatch = false }
      keySet.insert(key)
    }
    check("special_key_raw_values", allRawMatch && expectedKeys.count == 55)
    check("special_key_unicode_scalars", allScalarMatch)
    check(
      "special_key_hashable_equatable",
      keySet.count == 55
        && NSEvent.SpecialKey(rawValue: 0xF700) == .upArrow
        && NSEvent.SpecialKey.f1 != .f2
    )

    let upStr = String(NSEvent.SpecialKey.upArrow.unicodeScalar)
    let upEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: upStr,
      charactersIgnoringModifiers: upStr, isARepeat: false, keyCode: 126
    )
    check("event_special_key_up", upEvent?.specialKey == .upArrow)

    let tabStr = String(NSEvent.SpecialKey.tab.unicodeScalar)
    let tabEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: tabStr,
      charactersIgnoringModifiers: tabStr, isARepeat: false, keyCode: 48
    )
    check("event_special_key_tab", tabEvent?.specialKey == .tab)

    let plainEvent = NSEvent.keyEvent(
      with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0,
      windowNumber: 0, context: nil, characters: "a",
      charactersIgnoringModifiers: "a", isARepeat: false, keyCode: 0
    )
    check("event_special_key_plain_nil", plainEvent?.specialKey == nil)

    // 2. _AppKitKitNumericRawRepresentable + NSLayoutConstraint.Priority
    let basePriority = NSLayoutConstraint.Priority.defaultHigh
    let bumped = basePriority + 10.0
    let lowered = bumped - 5.0
    var mutableP = NSLayoutConstraint.Priority(500.0)
    mutableP += 25.0
    mutableP -= 10.0
    check("layout_priority_add", bumped.rawValue == basePriority.rawValue + 10.0)
    check(
      "layout_priority_sub_and_cmp",
      lowered.rawValue == basePriority.rawValue + 5.0 && basePriority < bumped
    )
    check("layout_priority_compound", mutableP.rawValue == 515.0)

    // 3. NSView.Invalidating + NSView.Invalidations.Display
    let iv = InvalidatingTestView(frame: NSRect(x: 0, y: 0, width: 100, height: 100))
    iv.displayInvalidationCount = 0
    iv.highlightColorTag = 1
    let unchangedDisplayCount = iv.displayInvalidationCount
    iv.highlightColorTag = 2
    let changedDisplayCount = iv.displayInvalidationCount
    iv.customTag = "init"
    let unchangedCustom = iv.customInvalidationCount
    iv.customTag = "updated"
    let changedCustom = iv.customInvalidationCount
    check("invalidating_display_unchanged", unchangedDisplayCount == 0 && iv.highlightColorTag == 2)
    check("invalidating_display_changed", changedDisplayCount >= 1)
    check("invalidating_custom", unchangedCustom == 0 && changedCustom == 1 && iv.customTag == "updated")

    // 4. NSViewController.ViewLoading
    let vc = ViewLoadingTestController()
    let beforeLoad = vc.isViewLoaded
    let val = vc.loadedNumber
    let afterLoad = vc.isViewLoaded
    vc.loadedNumber = 99
    check("view_loading_lazy_load", !beforeLoad && afterLoad && val == 42 && vc.loadViewCount == 1)
    check("view_loading_post_load_write", vc.loadedNumber == 99 && vc.loadViewCount == 1)

    let vc2 = PreSetViewLoadingController()
    vc2.presetNumber = 77
    let preSetLoaded = vc2.isViewLoaded
    let preSetRead = vc2.presetNumber
    check("view_loading_preset", !preSetLoaded && preSetRead == 77 && vc2.isViewLoaded && vc2.loadViewCount == 1)

    // 5. NSView.LayoutRegion + NSView.edgeInsets(for:)
    if #available(macOS 26.0, *) {
      let regionView = NSView(frame: NSRect(x: 0, y: 0, width: 200, height: 100))
      let rDefault = NSView.LayoutRegion.margins()
      let rHoriz = NSView.LayoutRegion.margins(cornerAdaptation: .horizontal)
      let rVert = NSView.LayoutRegion.margins(cornerAdaptation: .vertical)
      let rSafe = NSView.LayoutRegion.safeArea()
      let mDefault = regionView.edgeInsets(for: rDefault)
      let mHoriz = regionView.edgeInsets(for: rHoriz)
      let mVert = regionView.edgeInsets(for: rVert)
      let mSafe = regionView.edgeInsets(for: rSafe)
      check(
        "layout_region_equatable",
        rDefault == NSView.LayoutRegion.margins(cornerAdaptation: nil)
          && rHoriz != rVert
          && rDefault != rSafe
      )
      check(
        "layout_region_margins_insets",
        mDefault.top == 20.0 && mDefault.left == 20.0 && mDefault.bottom == 20.0 && mDefault.right == 20.0
          && mHoriz.top == 20.0 && mVert.left == 20.0
      )
      check(
        "layout_region_safe_area_insets",
        mSafe.top == 0.0 && mSafe.left == 0.0 && mSafe.bottom == 0.0 && mSafe.right == 0.0
      )
    } else {
      check("layout_region_equatable", false)
      check("layout_region_margins_insets", false)
      check("layout_region_safe_area_insets", false)
    }

    // 6. NSMenuItem.sectionHeader(title:) + CGRect.fill/frame
    let header = NSMenuItem.sectionHeader(title: "Editor Settings")
    check("menu_item_section_header", header.title == "Editor Settings" && header.isEnabled && header.keyEquivalent == "")

    var drewCleanly = false
    if let rep = NSBitmapImageRep(
      bitmapDataPlanes: nil, pixelsWide: 32, pixelsHigh: 32, bitsPerSample: 8,
      samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
      colorSpaceName: .calibratedRGB, bytesPerRow: 0, bitsPerPixel: 0
    ), let ctx = NSGraphicsContext(bitmapImageRep: rep) {
      NSGraphicsContext.saveGraphicsState()
      NSGraphicsContext.current = ctx
      NSColor.red.setFill()
      CGRect(x: 2, y: 2, width: 12, height: 12).fill(using: .copy)
      NSColor.blue.setStroke()
      CGRect(x: 4, y: 4, width: 20, height: 20).frame(withWidth: 2.0, using: .sourceOver)
      NSGraphicsContext.restoreGraphicsState()
      drewCleanly = true
    }
    check("cgrect_fill_and_frame", drewCleanly)

    // 7. AttributeScopes.AppKitAttributes + AttributeDynamicLookup
    check(
      "appkit_attr_names",
      AttributeScopes.AppKitAttributes.ForegroundColorAttribute.name == "NSColor"
        && AttributeScopes.AppKitAttributes.BackgroundColorAttribute.name == "NSBackgroundColor"
    )
    var container = AttributeContainer()
    container.foregroundColor = NSColor.red
    container.backgroundColor = NSColor.blue
    check(
      "appkit_attr_dynamic_lookup",
      container.foregroundColor == NSColor.red && container.backgroundColor == NSColor.blue
    )

    // 8. DeveloperToolsSupport resource initializers + symbol bindings
    let colorResInit: (ColorResource) -> NSColor = { NSColor(resource: $0) }
    let imageResInit: (ImageResource) -> NSImage = { NSImage(resource: $0) }
    let appMainRef: (Int32, UnsafeMutablePointer<UnsafeMutablePointer<CChar>?>) -> Int32 = AppKit.NSApplicationMain
    let beepRef: () -> Void = NSSound.beep
    let sbRef: (NSStoryboard) -> (((NSCoder) -> ViewLoadingTestController?)?) -> ViewLoadingTestController? = {
      sb in { creator in sb.instantiateInitialController(creator: creator) }
    }
    let refs: [Any] = [colorResInit, imageResInit, appMainRef, beepRef, sbRef]
    check("symbol_refs_bound", refs.count == 5)

    print("CHECKS=\(totalChecks)")
    print("FAILS=\(totalFails)")
    print("HB-APP-COTEDITOR-SWIFT-APPKIT-PROBE-DONE")
  }
}
