// SPDX-License-Identifier: MPL-2.0
// DeveloperToolsSupport.swift — Clean-room dual-arch Swift ABI implementation
// of DeveloperToolsSupport.framework for EdenOS (APP-COTEDITOR-DEVELOPERTOOLSSUPPORT-1).

import Foundation

@available(macOS 14.0, *)
public struct ColorResource: Hashable, @unchecked Sendable {
    internal let name: String
    internal let bundle: Bundle

    public init(name: String, bundle: Bundle) {
        self.name = name
        self.bundle = bundle
    }

    public static func == (lhs: ColorResource, rhs: ColorResource) -> Bool {
        return lhs.name == rhs.name && lhs.bundle === rhs.bundle
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(name)
        hasher.combine(ObjectIdentifier(bundle))
    }
}

@available(macOS 14.0, *)
public struct ImageResource: Hashable, @unchecked Sendable {
    internal let name: String
    internal let bundle: Bundle

    public init(name: String, bundle: Bundle) {
        self.name = name
        self.bundle = bundle
    }

    public static func == (lhs: ImageResource, rhs: ImageResource) -> Bool {
        return lhs.name == rhs.name && lhs.bundle === rhs.bundle
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(name)
        hasher.combine(ObjectIdentifier(bundle))
    }
}

@available(macOS 14.0, *)
@MainActor public struct Preview {
    public struct ViewTraits {}
    public init() {}
}

@available(macOS 14.0, *)
@MainActor public struct PreviewTrait<T> {
    public init(_ traits: PreviewTrait<T>...) {}
}

@available(macOS 14.0, *)
@resultBuilder public struct PreviewMacroBodyBuilder<Content> {
    public static func buildBlock(_ content: Content) -> Content {
        return content
    }
}
