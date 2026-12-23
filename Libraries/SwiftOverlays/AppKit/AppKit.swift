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

extension IndexPath {
  public init(item: Int, section: Int) {
    self.init(indexes: [section, item])
  }

  public var item: Int {
    get { return self[1] }
    set { self[1] = newValue }
  }

  public var section: Int {
    get { return self[0] }
    set { self[0] = newValue }
  }
}

extension CGRect {
  public func fill(
    using operation: NSCompositingOperation = NSGraphicsContext.current?.compositingOperation
      ?? .sourceOver
  ) {
    __NSRectFillUsingOperation(self, operation)
  }

  public func clip() {
    __NSRectClip(self)
  }
}

@objc private final class _EdenAnimationEffectDelegate: NSObject {
  var completion: (() -> Void)?
  var retainedSelf: _EdenAnimationEffectDelegate?

  @objc func animationEffectDidEnd(_ contextInfo: UnsafeMutableRawPointer?) {
    let handler = completion
    completion = nil
    retainedSelf = nil
    handler?()
  }
}

@available(macOS, introduced: 10.9, deprecated: 14.0, message: "Use NSCursor.disappearingItemCursor instead")
extension NSAnimationEffect {
  public func show(
    centeredAt centerLocation: NSPoint,
    size: NSSize,
    completionHandler: @escaping () -> Void = {}
  ) {
    let delegate = _EdenAnimationEffectDelegate()
    delegate.completion = completionHandler
    delegate.retainedSelf = delegate
    __NSShowAnimationEffect(
      self,
      centerLocation,
      size,
      delegate,
      #selector(_EdenAnimationEffectDelegate.animationEffectDidEnd(_:)),
      nil
    )
  }
}

extension NSSound {
  public static func beep() {
    __NSBeep()
  }
}

extension NSEvent {
  public struct SpecialKey: RawRepresentable, Equatable, Hashable {
    public let rawValue: Int

    public init(rawValue: Int) {
      self.rawValue = rawValue
    }

    public var unicodeScalar: Unicode.Scalar {
      return Unicode.Scalar(rawValue)!
    }
  }

  public var specialKey: NSEvent.SpecialKey? {
    guard let chars = self.charactersIgnoringModifiers,
      chars.utf16.count == 1,
      let scalar = chars.unicodeScalars.first
    else {
      return nil
    }
    let v = Int(scalar.value)
    if (v >= 0xF700 && v <= 0xF747)
      || v == 0x0003 || v == 0x0008 || v == 0x0009 || v == 0x000A
      || v == 0x000C || v == 0x000D || v == 0x0019 || v == 0x007F
      || v == 0x2028 || v == 0x2029
    {
      return NSEvent.SpecialKey(rawValue: v)
    }
    return nil
  }
}

extension NSEvent.SpecialKey {
  public static let upArrow = NSEvent.SpecialKey(rawValue: 0xF700)
  public static let downArrow = NSEvent.SpecialKey(rawValue: 0xF701)
  public static let leftArrow = NSEvent.SpecialKey(rawValue: 0xF702)
  public static let rightArrow = NSEvent.SpecialKey(rawValue: 0xF703)
  public static let f1 = NSEvent.SpecialKey(rawValue: 0xF704)
  public static let f2 = NSEvent.SpecialKey(rawValue: 0xF705)
  public static let f3 = NSEvent.SpecialKey(rawValue: 0xF706)
  public static let f4 = NSEvent.SpecialKey(rawValue: 0xF707)
  public static let f5 = NSEvent.SpecialKey(rawValue: 0xF708)
  public static let f6 = NSEvent.SpecialKey(rawValue: 0xF709)
  public static let f7 = NSEvent.SpecialKey(rawValue: 0xF70A)
  public static let f8 = NSEvent.SpecialKey(rawValue: 0xF70B)
  public static let f9 = NSEvent.SpecialKey(rawValue: 0xF70C)
  public static let f10 = NSEvent.SpecialKey(rawValue: 0xF70D)
  public static let f11 = NSEvent.SpecialKey(rawValue: 0xF70E)
  public static let f12 = NSEvent.SpecialKey(rawValue: 0xF70F)
  public static let f13 = NSEvent.SpecialKey(rawValue: 0xF710)
  public static let f14 = NSEvent.SpecialKey(rawValue: 0xF711)
  public static let f15 = NSEvent.SpecialKey(rawValue: 0xF712)
  public static let f16 = NSEvent.SpecialKey(rawValue: 0xF713)
  public static let f17 = NSEvent.SpecialKey(rawValue: 0xF714)
  public static let f18 = NSEvent.SpecialKey(rawValue: 0xF715)
  public static let f19 = NSEvent.SpecialKey(rawValue: 0xF716)
  public static let f20 = NSEvent.SpecialKey(rawValue: 0xF717)
  public static let f21 = NSEvent.SpecialKey(rawValue: 0xF718)
  public static let f22 = NSEvent.SpecialKey(rawValue: 0xF719)
  public static let f23 = NSEvent.SpecialKey(rawValue: 0xF71A)
  public static let f24 = NSEvent.SpecialKey(rawValue: 0xF71B)
  public static let f25 = NSEvent.SpecialKey(rawValue: 0xF71C)
  public static let f26 = NSEvent.SpecialKey(rawValue: 0xF71D)
  public static let f27 = NSEvent.SpecialKey(rawValue: 0xF71E)
  public static let f28 = NSEvent.SpecialKey(rawValue: 0xF71F)
  public static let f29 = NSEvent.SpecialKey(rawValue: 0xF720)
  public static let f30 = NSEvent.SpecialKey(rawValue: 0xF721)
  public static let f31 = NSEvent.SpecialKey(rawValue: 0xF722)
  public static let f32 = NSEvent.SpecialKey(rawValue: 0xF723)
  public static let f33 = NSEvent.SpecialKey(rawValue: 0xF724)
  public static let f34 = NSEvent.SpecialKey(rawValue: 0xF725)
  public static let f35 = NSEvent.SpecialKey(rawValue: 0xF726)
  public static let insert = NSEvent.SpecialKey(rawValue: 0xF727)
  public static let deleteForward = NSEvent.SpecialKey(rawValue: 0xF728)
  public static let home = NSEvent.SpecialKey(rawValue: 0xF729)
  public static let begin = NSEvent.SpecialKey(rawValue: 0xF72A)
  public static let end = NSEvent.SpecialKey(rawValue: 0xF72B)
  public static let pageUp = NSEvent.SpecialKey(rawValue: 0xF72C)
  public static let pageDown = NSEvent.SpecialKey(rawValue: 0xF72D)
  public static let printScreen = NSEvent.SpecialKey(rawValue: 0xF72E)
  public static let scrollLock = NSEvent.SpecialKey(rawValue: 0xF72F)
  public static let pause = NSEvent.SpecialKey(rawValue: 0xF730)
  public static let sysReq = NSEvent.SpecialKey(rawValue: 0xF731)
  public static let `break` = NSEvent.SpecialKey(rawValue: 0xF732)
  public static let reset = NSEvent.SpecialKey(rawValue: 0xF733)
  public static let stop = NSEvent.SpecialKey(rawValue: 0xF734)
  public static let menu = NSEvent.SpecialKey(rawValue: 0xF735)
  public static let user = NSEvent.SpecialKey(rawValue: 0xF736)
  public static let system = NSEvent.SpecialKey(rawValue: 0xF737)
  public static let print = NSEvent.SpecialKey(rawValue: 0xF738)
  public static let clearLine = NSEvent.SpecialKey(rawValue: 0xF739)
  public static let clearDisplay = NSEvent.SpecialKey(rawValue: 0xF73A)
  public static let insertLine = NSEvent.SpecialKey(rawValue: 0xF73B)
  public static let deleteLine = NSEvent.SpecialKey(rawValue: 0xF73C)
  public static let insertCharacter = NSEvent.SpecialKey(rawValue: 0xF73D)
  public static let deleteCharacter = NSEvent.SpecialKey(rawValue: 0xF73E)
  public static let prev = NSEvent.SpecialKey(rawValue: 0xF73F)
  public static let next = NSEvent.SpecialKey(rawValue: 0xF740)
  public static let select = NSEvent.SpecialKey(rawValue: 0xF741)
  public static let execute = NSEvent.SpecialKey(rawValue: 0xF742)
  public static let undo = NSEvent.SpecialKey(rawValue: 0xF743)
  public static let redo = NSEvent.SpecialKey(rawValue: 0xF744)
  public static let find = NSEvent.SpecialKey(rawValue: 0xF745)
  public static let help = NSEvent.SpecialKey(rawValue: 0xF746)
  public static let modeSwitch = NSEvent.SpecialKey(rawValue: 0xF747)
  public static let enter = NSEvent.SpecialKey(rawValue: 0x0003)
  public static let backspace = NSEvent.SpecialKey(rawValue: 0x0008)
  public static let tab = NSEvent.SpecialKey(rawValue: 0x0009)
  public static let newline = NSEvent.SpecialKey(rawValue: 0x000A)
  public static let formFeed = NSEvent.SpecialKey(rawValue: 0x000C)
  public static let carriageReturn = NSEvent.SpecialKey(rawValue: 0x000D)
  public static let backTab = NSEvent.SpecialKey(rawValue: 0x0019)
  public static let delete = NSEvent.SpecialKey(rawValue: 0x007F)
  public static let lineSeparator = NSEvent.SpecialKey(rawValue: 0x2028)
  public static let paragraphSeparator = NSEvent.SpecialKey(rawValue: 0x2029)
}
