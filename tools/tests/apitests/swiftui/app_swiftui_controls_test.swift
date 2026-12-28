// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// app_swiftui_controls_test.swift
// Framework behavior test for TextEditor, TextField callbacks, menus,
// context menus, keyboard shortcuts, confirmation dialogs, openWindow(value:),
// and defaultSize alignment.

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
private func allSubviews(of view: NSView) -> [NSView] {
    view.subviews + view.subviews.flatMap { allSubviews(of: $0) }
}

private func labels(in host: NSView) -> [String] {
    allSubviews(of: host).compactMap { ($0 as? NSTextField)?.stringValue }
}

private func buttonTitles(in host: NSView) -> [String] {
    allSubviews(of: host).compactMap { ($0 as? NSButton)?.title }
}

private func clickButton(titled title: String, in host: NSView) -> Bool {
    guard let button = allSubviews(of: host).compactMap({ $0 as? NSButton }).first(where: { $0.title == title }) else {
        return false
    }
    button.performClick(nil)
    return true
}

private struct FixedWindowScene: Scene, _SceneInstaller {
    let windows: [NSWindow]
    var body: Never { fatalError() }
    func _installWindows() -> [NSWindow] { windows }
}

private struct ControlsTableRow: Identifiable {
    let id: String
    let name: String
    let place: String
}

private struct ControlsTablePickerView: View {
    @State private var selection: Set<String> = []
    @State private var place = "all"
    let rows: [ControlsTableRow]

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Picker("Place", selection: $place) {
                Text("All").tag("all")
                Text("This Mac").tag("local")
            }.pickerStyle(.segmented)
            Table(rows, selection: $selection) {
                TableColumn("Program") { Text($0.name) }
                TableColumn("Place") { Text($0.place) }
            }
            Text("Picked=\(place)")
            Text("Selected=\(selection.sorted().joined(separator: ","))")
        }
    }
}

private func makeKeyEvent(characters: String, modifiers: NSEvent.ModifierFlags) -> NSEvent? {
    NSEvent.keyEvent(
        with: .keyDown,
        location: .zero,
        modifierFlags: modifiers,
        timestamp: 0,
        windowNumber: 0,
        context: nil,
        characters: characters,
        charactersIgnoringModifiers: characters,
        isARepeat: false,
        keyCode: 1
    )
}
#endif

@main
struct SwiftUIControlsTest {
    static func main() {
        // Compile-level checks shared by host and EdenOS builds.
        var hostFlag = true
        let hostBinding = Binding<Bool>(get: { hostFlag }, set: { hostFlag = $0 })
        let compileView = VStack {
            TextEditor(text: .constant("Edit"))
            TextField("Name", text: .constant("Value"), onEditingChanged: { _ in }, onCommit: {})
            Menu { Button("Action") {} } label: { Text("Menu") }
                .menuStyle(BorderlessButtonMenuStyle())
            Text("Target").contextMenu { Button("Copy") {} }
            Button("Save") {}.keyboardShortcut("s", modifiers: .command)
            Text("Dialog").confirmationDialog("Title", isPresented: hostBinding) {
                Button("OK") {}
            } message: {
                Text("Message")
            }
        }
        check("api_compiles", NSHostingView(rootView: compileView).fittingSize.width > 0)

        #if EDENOS
        // 1. TextEditor editing, two-way binding, selection, and undo.
        var editorText = "Hello"
        var fieldText = "World"
        var editingEvents: [Bool] = []
        var commitCount = 0
        let editorBinding = Binding<String>(get: { editorText }, set: { editorText = $0 })
        let fieldBinding = Binding<String>(get: { fieldText }, set: { fieldText = $0 })
        let textRoot = VStack {
            TextEditor(text: editorBinding).frame(width: 220, height: 90)
            TextField(
                "Name",
                text: fieldBinding,
                onEditingChanged: { editingEvents.append($0) },
                onCommit: { commitCount += 1 }
            ).frame(width: 220)
        }
        let textHost = NSHostingView(rootView: textRoot)
        textHost.frame = NSRect(x: 0, y: 0, width: 280, height: 180)
        textHost.flushGraphNow()
        let inputViews = textHost.textInputTextViews
        check("text_inputs_created", inputViews.count == 2, "\(inputViews.count)")
        if inputViews.count == 2 {
            let editor = inputViews[0]
            let field = inputViews[1]
            check("text_initial_values", editor.string == "Hello" && field.string == "World", "\(editor.string)|\(field.string)")
            editor.setSelectedRange(NSRange(location: 0, length: 5))
            check("text_editor_selection", editor.selectedRange.location == 0 && editor.selectedRange.length == 5, "\(editor.selectedRange)")
            editor.insertText("Bye")
            check("text_editor_two_way_binding", editorText == "Bye" && editor.string == "Bye", "\(editorText)|\(editor.string)")
            editor.undoManager?.undo()
            check("text_editor_undo", editorText == "Hello" && editor.string == "Hello", "\(editorText)|\(editor.string)")
            _ = field.becomeFirstResponder()
            field.insertText("!")
            check("text_field_two_way_binding", fieldText == "!World" && field.string == "!World", "\(fieldText)|\(field.string)")
            check("text_field_editing_changed", editingEvents == [true], "\(editingEvents)")
            field.insertNewline(nil)
            check("text_field_on_commit", commitCount == 1 && editingEvents == [true, false], "\(commitCount)|\(editingEvents)")
            fieldText = "External"
            textHost.viewGraphHost.markStateDirty()
            textHost.flushGraphNow()
            check("text_field_external_update", textHost.textInputTextViews[1].string == "External", textHost.textInputTextViews[1].string)
        }

        // 1b. Table columns/rows render, and Picker/Table selection clicks update bindings.
        let tableRoot = ControlsTablePickerView(rows: [
            ControlsTableRow(id: "1", name: "curl", place: "This Mac"),
            ControlsTableRow(id: "2", name: "nc", place: "This Mac")
        ])
        let tableHost = NSHostingView(rootView: tableRoot)
        tableHost.frame = NSRect(x: 0, y: 0, width: 520, height: 260)
        tableHost.flushGraphNow()
        let tableTexts = tableHost.renderedTexts()
        check("table_renders_headers_and_rows",
              tableTexts.contains("Program") && tableTexts.contains("Place") &&
              tableTexts.contains("curl") && tableTexts.contains("nc"),
              "\(tableTexts)")
        check("table_picker_renders_options",
              tableTexts.contains("All") && tableTexts.contains("This Mac") && tableTexts.contains("Picked=all"),
              "\(tableTexts)")
        check("picker_segmented_click", tableHost.performButtonAction(identifier: "eden-picker-option-local") &&
              tableHost.renderedTexts().contains("Picked=local"),
              "\(tableHost.renderedTexts())")
        check("table_row_click_selects", tableHost.performButtonAction(identifier: "eden-table-row-2") &&
              tableHost.renderedTexts().contains("Selected=2"),
              "\(tableHost.renderedTexts())")

        // 1c. onAppear runs once across rebuilds, and onDisappear runs on teardown.
        var appearCount = 0
        var disappearCount = 0
        let lifecycleRoot = Text("Lifecycle")
            .onAppear { appearCount += 1 }
            .onDisappear { disappearCount += 1 }
        let lifecycleHost = NSHostingView(rootView: lifecycleRoot)
        lifecycleHost.frame = NSRect(x: 0, y: 0, width: 200, height: 80)
        lifecycleHost.flushGraphNow()
        RunLoop.current.run(until: Date().addingTimeInterval(0.1))
        lifecycleHost.viewGraphHost.markStateDirty()
        lifecycleHost.flushGraphNow()
        RunLoop.current.run(until: Date().addingTimeInterval(0.1))
        check("appearance_on_appear_once", appearCount == 1 && disappearCount == 0, "\(appearCount)|\(disappearCount)")
        lifecycleHost.viewGraphHost.viewDidDisappear()
        RunLoop.current.run(until: Date().addingTimeInterval(0.1))
        check("appearance_on_disappear_once", disappearCount == 1, "\(disappearCount)")

        // 2. keyboardShortcut fires exactly once, including both overloads.
        var shortcutCount = 0
        var returnCount = 0
        let shortcutRoot = VStack {
            Button("Save") { shortcutCount += 1 }
                .keyboardShortcut("s", modifiers: .command)
            Button("Confirm") { returnCount += 1 }
                .keyboardShortcut(KeyboardShortcut(.return, modifiers: []))
        }
        let shortcutHost = NSHostingView(rootView: shortcutRoot)
        shortcutHost.frame = NSRect(x: 0, y: 0, width: 240, height: 120)
        shortcutHost.flushGraphNow()
        if let event = makeKeyEvent(characters: "s", modifiers: .command) {
            let handled = shortcutHost.performKeyEquivalent(with: event)
            check("keyboard_shortcut_handled_once", handled && shortcutCount == 1, "handled=\(handled) count=\(shortcutCount)")
            _ = shortcutHost.performKeyEquivalent(with: event)
            check("keyboard_shortcut_no_other_actions", shortcutCount == 2 && returnCount == 0, "s=\(shortcutCount) r=\(returnCount)")
        } else {
            check("keyboard_shortcut_event_created", false)
        }
        if let returnEvent = makeKeyEvent(characters: "\r", modifiers: []) {
            let handled = shortcutHost.keyDown(with: returnEvent)
            _ = handled
            check("keyboard_shortcut_default_action", returnCount == 1, "\(returnCount)")
        }
        if let wrongEvent = makeKeyEvent(characters: "x", modifiers: .command) {
            let handled = shortcutHost.performKeyEquivalent(with: wrongEvent)
            check("keyboard_shortcut_no_match", !handled && shortcutCount == 2, "count=\(shortcutCount)")
        }

        // 6. confirmationDialog title/message/actions, action execution, binding reset.
        var dialogPresented = true
        var dialogChoice = 0
        let dialogBinding = Binding<Bool>(get: { dialogPresented }, set: { dialogPresented = $0 })
        let dialogRoot = Text("Dialog Host").confirmationDialog(
            "Delete file?",
            isPresented: dialogBinding
        ) {
            Button("Delete", role: .destructive) { dialogChoice = 1 }
            Button("Cancel", role: .cancel) { dialogChoice = 2 }
        } message: {
            Text("This cannot be undone.")
        }
        let dialogHost = NSHostingView(rootView: dialogRoot)
        dialogHost.frame = NSRect(x: 0, y: 0, width: 360, height: 240)
        dialogHost.flushGraphNow()
        let dialogLabels = labels(in: dialogHost)
        check("confirmation_dialog_title_message", dialogLabels.contains("Delete file?") && dialogLabels.contains("This cannot be undone."), "\(dialogLabels)")
        check("confirmation_dialog_buttons", buttonTitles(in: dialogHost) == ["Delete", "Cancel"], "\(buttonTitles(in: dialogHost))")
        let clicked = clickButton(titled: "Delete", in: dialogHost)
        check("confirmation_dialog_click", clicked)
        check("confirmation_dialog_runs_action", dialogChoice == 1, "\(dialogChoice)")
        check("confirmation_dialog_resets_binding", dialogPresented == false, "\(dialogPresented)")
        check("confirmation_dialog_dismissed", labels(in: dialogHost).isEmpty && buttonTitles(in: dialogHost).isEmpty,
              "\(labels(in: dialogHost))|\(buttonTitles(in: dialogHost))")

        // 7. OpenWindowAction passes value into opened window content.
        let valueGroup = WindowGroup("Detail", id: "detail", for: Int.self, defaultSize: CGSize(width: 260, height: 120)) { value in
            Text("Detail Value=\(value.wrappedValue ?? -1)")
        }
        let valueWindows = (valueGroup as _SceneInstaller)._installWindows()
        check("value_window_installed", valueWindows.count == 1, "\(valueWindows.count)")
        let openAction = OpenWindowAction()
        openAction(id: "detail", value: 42)
        if let window = valueWindows.first,
           let host = window.contentView as? NSHostingView<AnyView> {
            _ = host
        }
        if let window = valueWindows.first, let content = window.contentView {
            let texts = allSubviews(of: content).compactMap { ($0 as? NSHostingView<AnyView>)?.renderedTexts() }.flatMap { $0 }
            // NSHostingView is generic; fall back to checking the window title retained.
            _ = texts
        }
        // Inspect value propagation through a fresh WindowGroup whose root view is type-erased
        // so the test can read renderedTexts without knowing the private root generic.
        var lastValue: Int?
        let probeGroup = WindowGroup("Probe", id: "probe", for: Int.self, defaultSize: CGSize(width: 200, height: 100)) { value in
            lastValue = value.wrappedValue
            return Text("Probe \(value.wrappedValue ?? -1)")
        }
        let probeWindows = (probeGroup as _SceneInstaller)._installWindows()
        check("value_window_probe_installed", probeWindows.count == 1 && lastValue == nil, "\(probeWindows.count) \(String(describing: lastValue))")
        openAction(id: "probe", value: 77)
        check("open_window_value_reaches_content", lastValue == 77, "\(String(describing: lastValue))")
        openAction(value: 88)
        check("open_window_value_overload", lastValue == 88, "\(String(describing: lastValue))")

        // 8. defaultSize alignment anchors window frame edges.
        let baseFrame = NSRect(x: 200, y: 200, width: 400, height: 300)
        func alignedWindow(_ alignment: Alignment) -> (NSWindow, NSRect) {
            let window = NSWindow(contentRect: baseFrame, styleMask: [.titled], backing: .buffered, defer: false)
            window.isReleasedWhenClosed = false
            let oldFrame = window.frame
            let scene = _DefaultSizeScene(
                content: FixedWindowScene(windows: [window]),
                width: 220,
                height: 160,
                alignment: alignment
            )
            _ = scene._installWindows()
            return (window, oldFrame)
        }
        let (topLeading, topLeadingOld) = alignedWindow(.topLeading)
        let topLeadingContent = topLeading.contentRect(forFrameRect: topLeading.frame).size
        check("default_size_dimensions", abs(topLeadingContent.width - 220) < 1 && abs(topLeadingContent.height - 160) < 1,
              "\(topLeadingContent) frame=\(topLeading.frame)")
        check("default_size_top_leading", abs(topLeading.frame.minX - topLeadingOld.minX) < 1 && abs(topLeading.frame.maxY - topLeadingOld.maxY) < 1,
              "new=\(topLeading.frame) old=\(topLeadingOld)")
        let (bottomTrailing, bottomTrailingOld) = alignedWindow(.bottomTrailing)
        check("default_size_bottom_trailing", abs(bottomTrailing.frame.maxX - bottomTrailingOld.maxX) < 1 && abs(bottomTrailing.frame.minY - bottomTrailingOld.minY) < 1,
              "new=\(bottomTrailing.frame) old=\(bottomTrailingOld)")
        let (centered, centeredOld) = alignedWindow(.center)
        check("default_size_center",
              abs(centered.frame.midX - centeredOld.midX) < 1 && abs(centered.frame.midY - centeredOld.midY) < 1,
              "new=\(centered.frame) old=\(centeredOld)")
        #endif

        print("CONTROLS TEST: \(checks - failures)/\(checks) passed")
        if failures > 0 {
            exit(1)
        }
    }
}
