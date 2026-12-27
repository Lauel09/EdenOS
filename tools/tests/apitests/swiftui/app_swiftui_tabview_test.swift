// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// app_swiftui_tabview_test.swift
// SwiftUI TabView selection/tag/tabItem/tab bar framework test.
// The host build compiles the same public TabView API; EDENOS builds also
// exercise rendered content, tab clicks, binding updates, and local selection.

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
private struct SelectionHostView: View {
    @State private var selection: Int = 0

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            TabView(selection: $selection) {
                Text("Content A").tabItem { Text("Tab A") }.tag(0)
                Text("Content B").tabItem { Text("Tab B") }.tag(1)
                Text("Content C").tabItem { Text("Tab C") }.tag(2)
            }
            Text("Selection=\(selection)")
            Button("Select C") { selection = 2 }
                .accessibilityIdentifier("select-c")
        }
    }
}

private struct NoSelectionHostView: View {
    var body: some View {
        TabView {
            Text("NoSel One").tabItem { Text("NoSel Tab One") }
            Text("NoSel Two").tabItem { Text("NoSel Tab Two") }
        }
    }
}

private func renderedTexts<V: View>(_ view: V) -> (NSHostingView<V>, [String]) {
    let host = NSHostingView(rootView: view)
    host.frame = NSRect(x: 0, y: 0, width: 480, height: 320)
    host.flushGraphNow()
    return (host, host.renderedTexts())
}

private func has(_ texts: [String], _ exact: String) -> Bool {
    texts.contains { $0 == exact }
}
#endif

@main
struct SwiftUITabViewTest {
    static func main() {
        // Host/EdenOS compile + fit sanity for the legacy selection/tag/tabItem API.
        let externalSelection = Binding<Int>(get: { 2 }, set: { _ in })
        let tabView = TabView(selection: externalSelection) {
            Text("Initial A").tabItem { Text("Initial Tab A") }.tag(0)
            Text("Initial B").tabItem { Text("Initial Tab B") }.tag(1)
            Text("Initial C").tabItem { Text("Initial Tab C") }.tag(2)
        }
        let fitted = NSHostingView(rootView: tabView).fittingSize
        check("tabview_fits_nonzero", fitted.width > 0 && fitted.height > 0, "\(fitted)")

        #if EDENOS
        // 1. Selection binding initial value picks tab A; only selected content is rendered.
        let (initialHost, initialTexts) = renderedTexts(SelectionHostView())
        check("initial_selected_content_a", has(initialTexts, "Content A"), "\(initialTexts)")
        check("initial_selected_hides_b_c", !has(initialTexts, "Content B") && !has(initialTexts, "Content C"), "\(initialTexts)")
        check("tab_bar_labels_drawn", has(initialTexts, "Tab A") && has(initialTexts, "Tab B") && has(initialTexts, "Tab C"), "\(initialTexts)")
        check("initial_state_text", has(initialTexts, "Selection=0"), "\(initialTexts)")

        // 2. Clicking tab B updates the SwiftUI selection binding and rendered content.
        let clickedTab = initialHost.performButtonAction(identifier: "eden-tab-1")
        let afterClick = initialHost.renderedTexts()
        check("click_tab_b_action", clickedTab)
        check("click_updates_binding", has(afterClick, "Selection=1"), "\(afterClick)")
        check("click_updates_content_b", has(afterClick, "Content B") && !has(afterClick, "Content A") && !has(afterClick, "Content C"), "\(afterClick)")

        // 3. Binding change (from a state mutation) updates the selected tab/content.
        let clickedC = initialHost.performButtonAction(identifier: "select-c")
        let afterBindingChange = initialHost.renderedTexts()
        check("binding_change_action", clickedC)
        check("binding_change_updates_binding", has(afterBindingChange, "Selection=2"), "\(afterBindingChange)")
        check("binding_change_updates_content_c", has(afterBindingChange, "Content C") && !has(afterBindingChange, "Content A") && !has(afterBindingChange, "Content B"), "\(afterBindingChange)")

        // 4. Initial external binding selects tab C.
        let externalTab = TabView(selection: externalSelection) {
            Text("External A").tabItem { Text("External Tab A") }.tag(0)
            Text("External B").tabItem { Text("External Tab B") }.tag(1)
            Text("External C").tabItem { Text("External Tab C") }.tag(2)
        }
        let (_, externalTexts) = renderedTexts(externalTab)
        check("external_binding_initial_c", has(externalTexts, "External C") && !has(externalTexts, "External A") && !has(externalTexts, "External B"), "\(externalTexts)")
        check("external_tab_bar_labels", has(externalTexts, "External Tab A") && has(externalTexts, "External Tab B") && has(externalTexts, "External Tab C"), "\(externalTexts)")

        // 5. No-selection TabView renders the first tab and can switch locally.
        let (noSelHost, noSelTexts) = renderedTexts(NoSelectionHostView())
        check("no_selection_first_tab", has(noSelTexts, "NoSel One") && !has(noSelTexts, "NoSel Two"), "\(noSelTexts)")
        check("no_selection_tab_bar", has(noSelTexts, "NoSel Tab One") && has(noSelTexts, "NoSel Tab Two"), "\(noSelTexts)")
        let noSelClick = noSelHost.performButtonAction(identifier: "eden-tab-1")
        let noSelAfter = noSelHost.renderedTexts()
        check("no_selection_click_action", noSelClick)
        check("no_selection_click_switches", has(noSelAfter, "NoSel Two") && !has(noSelAfter, "NoSel One"), "\(noSelAfter)")
        #endif

        print("SUMMARY: \(checks - failures) passed, \(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
