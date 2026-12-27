// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// app_swiftui_trait_tag_test.swift
// Framework behavior test for SwiftUI trait-written tags
// (_TraitWritingModifier<TagValueTraitKey<...>>, _TagTraitWritingModifier,
// and tag(_:includeOptional:)) driving TabView selection and tab switching.

import Foundation
import CoreGraphics
import AppKit
import SwiftUI

private var checks = 0
private var failures = 0

private func check(_ name: String, _ ok: Bool, _ detail: String = "") {
    checks += 1
    if !ok {
        failures += 1
        print("FAIL: \(name)\(detail.isEmpty ? "" : " (\(detail))")")
    } else {
        print("PASS: \(name)\(detail.isEmpty ? "" : " (\(detail))")")
    }
}

#if EDENOS
private struct TraitTagHostView: View {
    @State private var selection: String = "apps"

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            TabView(selection: $selection) {
                Text("Apps body")
                    .tabItem { Text("Apps") }
                    .tag("apps")
                ModifiedContent(
                    content: Text("System body").tabItem { Text("System") },
                    modifier: _TraitWritingModifier<TagValueTraitKey<String>>(value: .tagged("system"))
                )
                Text("Now body")
                    .tabItem { Text("Now") }
                    .modifier(_TagTraitWritingModifier<String>(tag: "now", includeOptional: true))
                Text("Listen body")
                    .tabItem { Text("Listen") }
                    .tag(Optional<String>.none, includeOptional: false)
            }
            Text("Selection=\(selection)")
            Button("Pick System") { selection = "system" }
                .accessibilityIdentifier("pick-system")
        }
    }
}

private func renderedTexts<V: View>(_ view: V) -> (NSHostingView<V>, [String]) {
    let host = NSHostingView(rootView: view)
    host.frame = NSRect(x: 0, y: 0, width: 520, height: 340)
    host.flushGraphNow()
    return (host, host.renderedTexts())
}

private func has(_ texts: [String], _ exact: String) -> Bool {
    texts.contains { $0 == exact }
}
#endif

@main
struct SwiftUITraitTagTest {
    static func main() {
        // Host/EdenOS compile and fit sanity for the public tag API.
        let sanity = Text("Sanity").tag("sanity", includeOptional: true)
        let fitted = NSHostingView(rootView: sanity).fittingSize
        check("tag_fits_nonzero", fitted.width > 0 && fitted.height > 0, "\(fitted)")

        #if EDENOS
        let (host, initial) = renderedTexts(TraitTagHostView())
        check("initial_selected_body", has(initial, "Apps body") &&
              !has(initial, "System body") && !has(initial, "Now body") && !has(initial, "Listen body"),
              "\(initial)")
        check("tab_bar_labels_present", has(initial, "Apps") && has(initial, "System") &&
              has(initial, "Now") && has(initial, "Listen"), "\(initial)")
        check("initial_selection_text", has(initial, "Selection=apps"), "\(initial)")

        // Trait-written string tags must reach TabView and switch on click.
        let clickedSystem = host.performButtonAction(identifier: "eden-tab-1")
        let afterSystem = host.renderedTexts()
        check("trait_tag_click_action", clickedSystem)
        check("trait_tag_click_updates_selection", has(afterSystem, "Selection=system"), "\(afterSystem)")
        check("trait_tag_click_updates_body", has(afterSystem, "System body") &&
              !has(afterSystem, "Apps body"), "\(afterSystem)")

        let clickedNow = host.performButtonAction(identifier: "eden-tab-2")
        let afterNow = host.renderedTexts()
        check("tag_include_optional_click_action", clickedNow)
        check("tag_include_optional_click_updates_body", has(afterNow, "Now body") &&
              has(afterNow, "Selection=now"), "\(afterNow)")

        // Nil optional tag excluded via includeOptional:false must not replace selection.
        let clickedListen = host.performButtonAction(identifier: "eden-tab-3")
        let afterListen = host.renderedTexts()
        check("nil_optional_tag_action", clickedListen)
        check("nil_optional_tag_does_not_select", has(afterListen, "Selection=now") &&
              !has(afterListen, "Listen body"), "\(afterListen)")

        // Binding mutation selects a trait-tagged entry.
        let clickedPick = host.performButtonAction(identifier: "pick-system")
        let afterPick = host.renderedTexts()
        check("binding_selects_trait_tag", clickedPick && has(afterPick, "Selection=system") &&
              has(afterPick, "System body") && !has(afterPick, "Apps body"), "\(afterPick)")

        // Switching back to the first entry uses the tag modifier extension as well.
        let clickedApps = host.performButtonAction(identifier: "eden-tab-0")
        let afterApps = host.renderedTexts()
        check("click_back_to_apps", clickedApps && has(afterApps, "Selection=apps") &&
              has(afterApps, "Apps body") && !has(afterApps, "System body"), "\(afterApps)")
        #endif

        print("TRAIT TAG TEST: \(checks - failures)/\(checks) passed")
        exit(failures == 0 ? 0 : 1)
    }
}
