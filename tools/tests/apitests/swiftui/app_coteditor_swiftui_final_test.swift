// SPDX-License-Identifier: MPL-2.0
// app_coteditor_swiftui_final_test.swift
// Host macOS + EdenOS arm64 differential probe for APP-COTEDITOR-SWIFTUI-FINAL
// (All 31 remaining CotEditor 7.2.1 SwiftUI ABI symbols).

import Foundation
import SwiftUI

private var checks = 0
private var fails = 0

private func check(_ name: String, _ ok: Bool, _ detail: String = "") {
    checks += 1
    if !ok { fails += 1 }
    let status = ok ? "OK" : "FAIL"
    if detail.isEmpty {
        print("CHECK \(name): \(status)")
    } else {
        print("CHECK \(name): \(status) \(detail)")
    }
}

private struct DocumentRow: Identifiable {
    let id: Int
    let name: String
    let lineCount: Int
}

@inline(never)
private func acceptView<V: View>(_ v: V) -> Bool {
    withExtendedLifetime(v) { MemoryLayout<V>.size >= 0 }
}

@inline(never)
private func acceptColumn<C: TableColumnContent>(_ c: C) -> Bool {
    withExtendedLifetime(c) { MemoryLayout<C>.size >= 0 }
}

@inline(never)
private func makeResource(_ value: String.LocalizationValue) -> LocalizedStringResource {
    LocalizedStringResource(value)
}

@inline(never)
private func makeAttributed(_ text: String) -> AttributedString {
    var attr = AttributedString(text)
    attr.font = .body
    attr.foregroundColor = .red
    attr.backgroundColor = .blue
    attr.underlineStyle = .single
    return attr
}

@inline(never)
private func buildTableColumnComparable() -> Bool {
    let col = TableColumn(Text("Lines"), value: \DocumentRow.lineCount) { row in
        Text("\(row.lineCount)")
    }
    return acceptColumn(col)
}

@inline(never)
private func buildTableColumnComparator() -> Bool {
    let col = TableColumn(
        Text("Name"),
        value: \DocumentRow.name,
        comparator: String.StandardComparator.lexical
    ) { row in
        Text(row.name)
    }
    return acceptColumn(col)
}

@inline(never)
private func buildTableColumnStandardComparator() -> Bool {
    let col = TableColumn(
        Text("Title"),
        value: \DocumentRow.name,
        comparator: .localizedStandard
    )
    return acceptColumn(col)
}

@inline(never)
private func buildLabeledContentResourceView() -> Bool {
    let res = makeResource("Encoding")
    let view = LabeledContent(res) {
        Text("UTF-8")
    }
    return acceptView(view)
}

@inline(never)
private func buildLabeledContentResourceString() -> Bool {
    let res = makeResource("Version")
    let view = LabeledContent(res, value: "7.2.1")
    return acceptView(view)
}

@inline(never)
private func buildLabeledContentResourceFormat() -> Bool {
    let res = makeResource("Characters")
    let view = LabeledContent(res, value: 1234, format: .number)
    return acceptView(view)
}

@inline(never)
private func buildTextAndInterpolation() -> (Bool, Bool, Bool, Bool, Bool) {
    let attr = makeAttributed("CotEditor")
    let res = makeResource("Document")
    let tAttr = Text(attr)
    let tRes = Text(res)
    let kAttr: LocalizedStringKey = "Styled: \(attr)"
    let kRes: LocalizedStringKey = "Resource: \(res)"
    let other: LocalizedStringKey = "Other"

    return (
        acceptView(tAttr),
        acceptView(tRes),
        kAttr == kAttr && kAttr != other,
        kRes == kRes && kRes != other,
        kAttr != kRes
    )
}

@inline(never)
private func buildTextFieldResource() -> (Bool, String, String) {
    var value = "initial"
    let binding = Binding<String>(get: { value }, set: { value = $0 })
    let res = makeResource("Search")
    let tf = TextField(res, text: binding)
    let before = binding.wrappedValue
    binding.wrappedValue = "updated"
    let after = binding.wrappedValue
    return (acceptView(tf), before, after)
}

@main
struct AppCotEditorSwiftUIFinalProbe {
    static func main() {
        // 1. AttributeScopes.SwiftUIAttributes + AttributeDynamicLookup
        let attr = makeAttributed("CotEditor")
        let plain = String(attr.characters)
        check("attr_chars", plain == "CotEditor", "val=\(plain)")
        check("attr_font_set", attr.font != nil)
        check("attr_fg_set", attr.foregroundColor != nil)
        check("attr_bg_set", attr.backgroundColor != nil)
        check("attr_underline_single", attr.underlineStyle == .single)

        // Direct key subscript access through SwiftUIAttributes keys
        let fontKey = AttributeScopes.SwiftUIAttributes.FontAttribute.self
        let fgKey = AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute.self
        let bgKey = AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute.self
        let ulKey = AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute.self
        check("attr_key_names",
              !fontKey.name.isEmpty && !fgKey.name.isEmpty && !bgKey.name.isEmpty && !ulKey.name.isEmpty,
              "font=\(fontKey.name) fg=\(fgKey.name) bg=\(bgKey.name) ul=\(ulKey.name)")
        check("attr_subscript_font", attr[fontKey] != nil)
        check("attr_subscript_fg", attr[fgKey] != nil)
        check("attr_subscript_bg", attr[bgKey] != nil)
        check("attr_subscript_ul", attr[ulKey] == .single)

        // Dynamic lookup keypath identity
        let kpFont: KeyPath<AttributeDynamicLookup, AttributeScopes.SwiftUIAttributes.FontAttribute> = \.font
        let kpFg: KeyPath<AttributeDynamicLookup, AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute> = \.foregroundColor
        let kpUl: KeyPath<AttributeDynamicLookup, AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute> = \.underlineStyle
        check("attr_dynamic_keypaths",
              kpFont != kpFg as AnyKeyPath && kpFg != kpUl as AnyKeyPath)

        // 2. TableColumn (3 KeyPathComparator + Text overloads)
        check("table_column_comparable", buildTableColumnComparable())
        check("table_column_comparator", buildTableColumnComparator())
        check("table_column_std_comparator", buildTableColumnStandardComparator())

        // 3. LabeledContent (3 LocalizedStringResource overloads)
        check("labeled_content_resource_view", buildLabeledContentResourceView())
        check("labeled_content_resource_string", buildLabeledContentResourceString())
        check("labeled_content_resource_format", buildLabeledContentResourceFormat())

        // 4. Text, LocalizedStringKey.StringInterpolation & TextField
        let (tAttrOK, tResOK, kAttrOK, kResOK, kDiffOK) = buildTextAndInterpolation()
        check("text_attributed_string", tAttrOK)
        check("text_localized_resource", tResOK)
        check("lsk_interp_attributed", kAttrOK)
        check("lsk_interp_resource", kResOK)
        check("lsk_interp_distinct", kDiffOK)

        let (tfOK, tfBefore, tfAfter) = buildTextFieldResource()
        check("textfield_resource", tfOK && tfBefore == "initial" && tfAfter == "updated",
              "before=\(tfBefore) after=\(tfAfter)")

        print("CHECKS=\(checks)")
        print("FAILS=\(fails)")
        print("HB-APP-COTEDITOR-SWIFTUI-FINAL-PROBE-DONE")
    }
}
