// SPDX-License-Identifier: MPL-2.0
// AppABICluster17.swift — SwiftUI ABI Cluster 17 (APP-COTEDITOR-SWIFTUI-FINAL):
// Closes all 31 remaining CotEditor 7.2.1 SwiftUI symbols:
//   1. Foundation.AttributeScopes.SwiftUIAttributes + AttributeDynamicLookup (20)
//   2. SwiftUI.TableColumn KeyPathComparator + Text overloads (3)
//   3. SwiftUI.LabeledContent LocalizedStringResource overloads (3)
//   4. Text, LocalizedStringKey.StringInterpolation & TextField
//      AttributedString / LocalizedStringResource overloads (5)

import SwiftUICore
import Foundation

// MARK: 1. Foundation.AttributeScopes.SwiftUIAttributes & AttributeDynamicLookup

extension AttributeScopes {
    public struct SwiftUIAttributes: AttributeScope {
        public let font: FontAttribute
        public let foregroundColor: ForegroundColorAttribute
        public let backgroundColor: BackgroundColorAttribute
        public let strikethroughStyle: StrikethroughStyleAttribute
        public let underlineStyle: UnderlineStyleAttribute
        public let kern: KerningAttribute
        public let tracking: TrackingAttribute
        public let baselineOffset: BaselineOffsetAttribute
        public let foundation: AttributeScopes.FoundationAttributes

        public typealias DecodingConfiguration = AttributeScopeCodableConfiguration
        public typealias EncodingConfiguration = AttributeScopeCodableConfiguration

        @frozen
        public enum FontAttribute: AttributedStringKey {
            public typealias Value = Font
            public static let name = "SwiftUI.Font"
        }

        @frozen
        public enum ForegroundColorAttribute: AttributedStringKey {
            public typealias Value = Color
            public static let name = "SwiftUI.ForegroundColor"
        }

        @frozen
        public enum BackgroundColorAttribute: AttributedStringKey {
            public typealias Value = Color
            public static let name = "SwiftUI.BackgroundColor"
        }

        @frozen
        public enum StrikethroughStyleAttribute: AttributedStringKey {
            public typealias Value = Text.LineStyle
            public static let name = "SwiftUI.StrikethroughStyle"
        }

        @frozen
        public enum UnderlineStyleAttribute: AttributedStringKey {
            public typealias Value = Text.LineStyle
            public static let name = "SwiftUI.UnderlineStyle"
        }

        @frozen
        public enum KerningAttribute: CodableAttributedStringKey {
            public typealias Value = CGFloat
            public static let name = "SwiftUI.Kern"
        }

        @frozen
        public enum TrackingAttribute: CodableAttributedStringKey {
            public typealias Value = CGFloat
            public static let name = "SwiftUI.Tracking"
        }

        @frozen
        public enum BaselineOffsetAttribute: CodableAttributedStringKey {
            public typealias Value = CGFloat
            public static let name = "SwiftUI.BaselineOffset"
        }
    }

    public var swiftUI: SwiftUIAttributes.Type { SwiftUIAttributes.self }
}

extension AttributeDynamicLookup {
    public subscript<T: AttributedStringKey>(
        dynamicMember keyPath: KeyPath<AttributeScopes.SwiftUIAttributes, T>
    ) -> T {
        fatalError("AttributeDynamicLookup cannot be instantiated")
    }
}

// MARK: 2. TableColumn (KeyPathComparator + Text Label Overloads)

extension TableColumn where Sort == KeyPathComparator<RowValue>, Label == Text {
    public init<V: Comparable>(
        _ text: Text,
        value: KeyPath<RowValue, V>,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        _ = value
        self.init(label: text, content: content)
    }

    public init<V, C: SortComparator>(
        _ text: Text,
        value: KeyPath<RowValue, V>,
        comparator: C,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) where V == C.Compared {
        _ = value
        _ = comparator
        self.init(label: text, content: content)
    }

    public init(
        _ text: Text,
        value: KeyPath<RowValue, String>,
        comparator: String.StandardComparator = .localizedStandard
    ) where Content == Text {
        _ = comparator
        self.init(label: text, content: { row in Text(row[keyPath: value]) })
    }
}

// MARK: 3. LabeledContent (LocalizedStringResource Overloads)

extension LabeledContent where Label == Text, Content: View {
    @_disfavoredOverload
    public init(
        _ titleResource: LocalizedStringResource,
        @ViewBuilder content: () -> Content
    ) {
        self.init(content: content, label: { Text(titleResource) })
    }
}

extension LabeledContent where Label == Text, Content == Text {
    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ titleResource: LocalizedStringResource,
        value: S
    ) {
        self.init(content: { Text(String(value)) }, label: { Text(titleResource) })
    }

    @_disfavoredOverload
    public init<F: FormatStyle>(
        _ titleResource: LocalizedStringResource,
        value: F.FormatInput,
        format: F
    ) where F.FormatInput: Equatable, F.FormatOutput == String {
        self.init(content: { Text(format.format(value)) }, label: { Text(titleResource) })
    }
}

// MARK: 4. Text, LocalizedStringKey.StringInterpolation & TextField (AttributedString / LocalizedStringResource)

extension Text {
    @_disfavoredOverload
    @_silgen_name("$s7SwiftUI4TextVyAC10Foundation16AttributedStringVcfC")
    public init(_ attributedContent: AttributedString) {
        self.init(verbatim: String(attributedContent.characters))
    }

    @_disfavoredOverload
    @_silgen_name("$s7SwiftUI4TextVyAC10Foundation23LocalizedStringResourceVcfC")
    public init(_ resource: LocalizedStringResource) {
        self.init(verbatim: String(localized: resource))
    }
}

extension LocalizedStringKey.StringInterpolation {
    @_silgen_name("$s7SwiftUI18LocalizedStringKeyV0D13InterpolationV06appendF0yy10Foundation010AttributedD0VF")
    public mutating func appendInterpolation(_ attributedString: AttributedString) {
        appendInterpolation(String(attributedString.characters))
    }

    @_silgen_name("$s7SwiftUI18LocalizedStringKeyV0D13InterpolationV06appendF0yy10Foundation0cD8ResourceVF")
    public mutating func appendInterpolation(_ resource: LocalizedStringResource) {
        appendInterpolation(String(localized: resource))
    }
}

extension TextField where Label == Text {
    @_disfavoredOverload
    public init(_ titleResource: LocalizedStringResource, text: Binding<String>) {
        self.init(text: text, prompt: nil, label: { Text(titleResource) })
    }
}
