// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Dual-arch Darwin AppKit Swift overlay extensions for macOS ABI parity:
//   - Foundation.AttributeScopes.AppKitAttributes (ForegroundColorAttribute, BackgroundColorAttribute)
//   - Foundation.AttributeDynamicLookup subscript(dynamicMember:) for AppKitAttributes
//   - NSColor.init(resource: DeveloperToolsSupport.ColorResource)
//   - NSImage.init(resource: DeveloperToolsSupport.ImageResource)

@_exported import AppKit
import DeveloperToolsSupport
import Foundation

@available(macOS 12, *)
extension AttributeScopes {
  public var appKit: AppKitAttributes.Type { AppKitAttributes.self }

  public struct AppKitAttributes: AttributeScope {
    public let foregroundColor: ForegroundColorAttribute
    public let backgroundColor: BackgroundColorAttribute
    public let foundation: FoundationAttributes

    public typealias DecodingConfiguration = AttributeScopeCodableConfiguration
    public typealias EncodingConfiguration = AttributeScopeCodableConfiguration

    @frozen
    public enum ForegroundColorAttribute: AttributedStringKey {
      public typealias Value = NSColor
      public static let name = "NSColor"
    }

    @frozen
    public enum BackgroundColorAttribute: AttributedStringKey {
      public typealias Value = NSColor
      public static let name = "NSBackgroundColor"
    }
  }
}

@available(macOS 12, *)
extension AttributeDynamicLookup {
  @_disfavoredOverload
  public subscript<T: AttributedStringKey>(
    dynamicMember keyPath: KeyPath<AttributeScopes.AppKitAttributes, T>
  ) -> T {
    fatalError("AttributeDynamicLookup cannot be instantiated")
  }
}

private func _edenExtractResourceNameAndBundle(_ resource: Any) -> (String?, Bundle?) {
  var name: String?
  var bundle: Bundle?
  for child in Mirror(reflecting: resource).children {
    if child.label == "name", let s = child.value as? String {
      name = s
    } else if child.label == "bundle", let b = child.value as? Bundle {
      bundle = b
    }
  }
  return (name, bundle)
}

@available(macOS 14.0, *)
extension NSColor {
  public convenience init(resource: ColorResource) {
    let (name, bundle) = _edenExtractResourceNameAndBundle(resource)
    if let name = name {
      let resolved = NSColor(named: NSColor.Name(name), bundle: bundle) ?? NSColor(named: NSColor.Name(name))
      if let rgb = resolved?.usingColorSpace(.sRGB) {
        self.init(
          srgbRed: rgb.redComponent,
          green: rgb.greenComponent,
          blue: rgb.blueComponent,
          alpha: rgb.alphaComponent
        )
        return
      }
    }
    self.init(srgbRed: 0.0, green: 0.0, blue: 0.0, alpha: 1.0)
  }
}

@available(macOS 14.0, *)
extension NSImage {
  public convenience init(resource: ImageResource) {
    let (name, bundle) = _edenExtractResourceNameAndBundle(resource)
    if let name = name {
      let resolved = bundle?.image(forResource: NSImage.Name(name)) ?? NSImage(named: NSImage.Name(name))
      if let img = resolved,
        let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil)
      {
        self.init(cgImage: cg, size: img.size)
        return
      }
    }
    self.init(size: NSSize(width: 0, height: 0))
  }
}

extension NSEvent.SpecialKey: @unchecked Sendable {}
