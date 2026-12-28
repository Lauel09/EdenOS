// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// app_swiftui_menu_dialog_test.swift
// Framework behavior test for Menu, ButtonMenuStyle, BorderlessButtonMenuStyle,
// menuStyle, menuOrder, both contextMenu forms, and the Text confirmationDialog
// / alert overloads sharing the dialog implementation.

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
#endif

@main
struct SwiftUIMenuDialogTest {
    static func main() {
        var compileFlag = true
        let compileBinding = Binding<Bool>(get: { compileFlag }, set: { compileFlag = $0 })
        let compileView = VStack {
            Menu { Button("Action") {} } label: { Text("Menu") }
                .menuStyle(ButtonMenuStyle())
                .menuOrder(.fixed)
            Menu { Button("Action") {} } label: { Text("Borderless") }
                .menuStyle(BorderlessButtonMenuStyle())
            Text("Target").contextMenu { Button("Copy") {} }
            Text("Selection").contextMenu(forSelectionType: Int.self) { _ in
                Button("Delete") {}
            }
            Text("Dialog").confirmationDialog(Text("Title"), isPresented: compileBinding) {
                Button("OK") {}
            } message: {
                Text("Message")
            }
            Text("Alert").alert(Text("Alert Title"), isPresented: compileBinding, presenting: "Payload") { item in
                Button("OK \(item)") {}
            } message: { item in
                Text("Alert \(item)")
            }
        }
        check("api_compiles", NSHostingView(rootView: compileView).fittingSize.width > 0)

        #if EDENOS
        // 1. Borderless menu label/items/actions and menuOrder.
        var menuHits: [String] = []
        let borderlessMenu = Menu {
            Button("Copy") { menuHits.append("Copy") }
            Divider()
            Button("Paste") { menuHits.append("Paste") }
        } label: {
            Text("Edit")
        }
        .menuStyle(BorderlessButtonMenuStyle())
        .menuOrder(.fixed)
        let borderlessHost = NSHostingView(rootView: borderlessMenu)
        borderlessHost.frame = NSRect(x: 0, y: 0, width: 240, height: 120)
        borderlessHost.flushGraphNow()
        check("borderless_menu_label", borderlessHost.renderedTexts().contains("Edit"), "\(borderlessHost.renderedTexts())")
        if let nsMenu = borderlessHost.buildMenu(at: CGPoint(x: 120, y: 60)) {
            let titles = nsMenu.items.map { $0.title }
            check("borderless_menu_items", titles == ["Copy", "", "Paste"] && nsMenu.items[1].isSeparatorItem, "\(titles)")
            nsMenu.performActionForItem(at: 0)
            nsMenu.performActionForItem(at: 2)
            check("borderless_menu_actions", menuHits == ["Copy", "Paste"], "\(menuHits)")
        } else {
            check("borderless_menu_built", false)
        }

        // 1b. Rebuilding a menu releases the previous menu's action handlers.
        weak var oldMenuTarget: AnyObject?
        autoreleasepool {
            var oldMenu: NSMenu? = borderlessHost.buildMenu(at: CGPoint(x: 120, y: 60))
            oldMenuTarget = oldMenu?.items.first?.target as AnyObject?
            oldMenu = nil
        }
        check("menu_old_handler_released", oldMenuTarget == nil)

        // 2. Button menu style and distinct button chrome sizing.
        var buttonMenuHit = false
        let buttonMenu = Menu {
            Button("Run") { buttonMenuHit = true }
        } label: {
            Text("Actions")
        }
        .menuStyle(ButtonMenuStyle())
        let buttonHost = NSHostingView(rootView: buttonMenu)
        buttonHost.frame = NSRect(x: 0, y: 0, width: 240, height: 120)
        buttonHost.flushGraphNow()
        check("button_menu_label", buttonHost.renderedTexts().contains("Actions"), "\(buttonHost.renderedTexts())")
        check("button_menu_style_distinct", buttonHost.fittingSize.height >= 28 && borderlessHost.fittingSize.height < 28,
              "button=\(buttonHost.fittingSize.height) borderless=\(borderlessHost.fittingSize.height)")
        if let buttonNSMenu = buttonHost.buildMenu(at: CGPoint(x: 120, y: 60)) {
            check("button_menu_items", buttonNSMenu.items.map { $0.title } == ["Run"], "\(buttonNSMenu.items.map { $0.title })")
            buttonNSMenu.performActionForItem(at: 0)
            check("button_menu_action", buttonMenuHit, "\(buttonMenuHit)")
        } else {
            check("button_menu_built", false)
        }

        // 3. Menu with submenu and button style menuStyle modifier wiring.
        var submenuHit = false
        let submenuMenu = Menu {
            Menu("More") {
                Button("Export PDF") { submenuHit = true }
            }
        } label: {
            Text("File")
        }
        .menuStyle(ButtonMenuStyle())
        let submenuHost = NSHostingView(rootView: submenuMenu)
        submenuHost.frame = NSRect(x: 0, y: 0, width: 200, height: 80)
        submenuHost.flushGraphNow()
        if let fileMenu = submenuHost.buildMenu(at: CGPoint(x: 100, y: 40)) {
            check("menu_submenu_title", fileMenu.items.map { $0.title } == ["More"], "\(fileMenu.items.map { $0.title })")
            if let moreSubmenu = fileMenu.items.first?.submenu {
                check("menu_submenu_items", moreSubmenu.items.map { $0.title } == ["Export PDF"], "\(moreSubmenu.items.map { $0.title })")
                moreSubmenu.performActionForItem(at: 0)
                check("menu_submenu_action", submenuHit, "\(submenuHit)")
            } else {
                check("menu_submenu_present", false)
            }
        } else {
            check("menu_submenu_built", false)
        }

        // 4. Basic contextMenu form.
        var contextHits: [String] = []
        let basicContext = Text("Target").contextMenu {
            Button("Rename") { contextHits.append("Rename") }
            Button("Delete") { contextHits.append("Delete") }
        }
        let contextHost = NSHostingView(rootView: basicContext)
        contextHost.frame = NSRect(x: 0, y: 0, width: 200, height: 80)
        contextHost.flushGraphNow()
        if let ctxMenu = contextHost.buildMenu(at: CGPoint(x: 50, y: 40), contextMenu: true) {
            check("context_menu_titles", ctxMenu.items.map { $0.title } == ["Rename", "Delete"], "\(ctxMenu.items.map { $0.title })")
            ctxMenu.performActionForItem(at: 1)
            check("context_menu_action", contextHits == ["Delete"], "\(contextHits)")
        } else {
            check("context_menu_built", false)
        }

        // 5. Selection contextMenu form receives the List selection.
        var listSelection: Set<Int> = [1, 2]
        var seenSelection: [Int] = []
        var selectionActionHits = 0
        let selectionBinding = Binding<Set<Int>>(get: { listSelection }, set: { listSelection = $0 })
        let buildSelectionItem: (Set<Int>) -> Button<Text> = { items in
            seenSelection = items.sorted()
            return Button("Delete \(items.count)") { selectionActionHits += 1 }
        }
        let selectionContext = List(selection: selectionBinding) {
            Text("Row 1")
            Text("Row 2")
        }
        .contextMenu(forSelectionType: Int.self) { items in
            buildSelectionItem(items)
        } primaryAction: { _ in }
        let selectionHost = NSHostingView(rootView: selectionContext)
        selectionHost.frame = NSRect(x: 0, y: 0, width: 240, height: 120)
        selectionHost.flushGraphNow()
        if let selectionMenu = selectionHost.buildMenu(at: CGPoint(x: 100, y: 50), contextMenu: true) {
            check("selection_context_menu_selection", seenSelection == [1, 2], "\(seenSelection)")
            check("selection_context_menu_item", selectionMenu.items.map { $0.title } == ["Delete 2"], "\(selectionMenu.items.map { $0.title })")
            selectionMenu.performActionForItem(at: 0)
            check("selection_context_menu_action", selectionActionHits == 1, "\(selectionActionHits)")
        } else {
            check("selection_context_menu_built", false)
        }
        // Fallback non-List contextMenu(forSelectionType:) still invokes menu with empty selection.
        var fallbackMenuSeen: [Int] = []
        let fallbackContext = Text("Fallback").contextMenu(forSelectionType: Int.self) { items in
            let _ = { fallbackMenuSeen = items.sorted() }()
            Button("Action") {}
        }
        let fallbackHost = NSHostingView(rootView: fallbackContext)
        fallbackHost.frame = NSRect(x: 0, y: 0, width: 200, height: 80)
        fallbackHost.flushGraphNow()
        if let fallbackMenu = fallbackHost.buildMenu(at: CGPoint(x: 80, y: 40), contextMenu: true) {
            check("context_menu_fallback", fallbackMenuSeen.isEmpty && fallbackMenu.items.map { $0.title } == ["Action"],
                  "\(fallbackMenuSeen)|\(fallbackMenu.items.map { $0.title })")
        } else {
            check("context_menu_fallback_built", false)
        }

        // 6. Text confirmationDialog presenting data overload.
        var textDialogPresented = true
        var payloadAction = ""
        let textDialogBinding = Binding<Bool>(get: { textDialogPresented }, set: { textDialogPresented = $0 })
        let textDialogRoot = Text("Payload Host").confirmationDialog(
            Text("Confirm Operation"),
            isPresented: textDialogBinding,
            titleVisibility: .visible,
            presenting: "Report.txt",
            actions: { item in
                Button("Delete \(item)") { payloadAction = item }
            },
            message: { item in
                Text("Remove \(item)?")
            }
        )
        let textDialogHost = NSHostingView(rootView: textDialogRoot)
        textDialogHost.frame = NSRect(x: 0, y: 0, width: 360, height: 240)
        textDialogHost.flushGraphNow()
        check("text_confirmation_dialog_content",
              labels(in: textDialogHost).contains("Confirm Operation") &&
              labels(in: textDialogHost).contains("Remove Report.txt?") &&
              buttonTitles(in: textDialogHost) == ["Delete Report.txt"],
              "\(labels(in: textDialogHost))|\(buttonTitles(in: textDialogHost))")
        _ = clickButton(titled: "Delete Report.txt", in: textDialogHost)
        check("text_confirmation_dialog_action", payloadAction == "Report.txt" && textDialogPresented == false,
              "\(payloadAction)|\(textDialogPresented)")

        // 7. Text confirmationDialog plain overload and alert overload share presentation.
        var plainPresented = true
        var plainHit = false
        let plainBinding = Binding<Bool>(get: { plainPresented }, set: { plainPresented = $0 })
        let plainDialogRoot = Text("Plain Host").confirmationDialog(
            Text("Plain Title"),
            isPresented: plainBinding,
            actions: { Button("OK") { plainHit = true } },
            message: { Text("Plain Message") }
        )
        let plainHost = NSHostingView(rootView: plainDialogRoot)
        plainHost.frame = NSRect(x: 0, y: 0, width: 360, height: 240)
        plainHost.flushGraphNow()
        check("plain_confirmation_dialog_content",
              labels(in: plainHost).contains("Plain Title") &&
              labels(in: plainHost).contains("Plain Message") &&
              buttonTitles(in: plainHost) == ["OK"],
              "\(labels(in: plainHost))|\(buttonTitles(in: plainHost))")
        _ = clickButton(titled: "OK", in: plainHost)
        check("plain_confirmation_dialog_action", plainHit && plainPresented == false, "\(plainHit)|\(plainPresented)")

        var alertPresented = true
        var alertPayloadHit = ""
        let alertBinding = Binding<Bool>(get: { alertPresented }, set: { alertPresented = $0 })
        let alertRoot = Text("Alert Host").alert(
            Text("Alert Title"),
            isPresented: alertBinding,
            presenting: "Payload",
            actions: { item in Button("ACK \(item)") { alertPayloadHit = item } },
            message: { item in Text("Alert \(item)") }
        )
        let alertHost = NSHostingView(rootView: alertRoot)
        alertHost.frame = NSRect(x: 0, y: 0, width: 360, height: 240)
        alertHost.flushGraphNow()
        check("alert_content",
              labels(in: alertHost).contains("Alert Title") &&
              labels(in: alertHost).contains("Alert Payload") &&
              buttonTitles(in: alertHost) == ["ACK Payload"],
              "\(labels(in: alertHost))|\(buttonTitles(in: alertHost))")
        _ = clickButton(titled: "ACK Payload", in: alertHost)
        check("alert_action_and_reset", alertPayloadHit == "Payload" && alertPresented == false,
              "\(alertPayloadHit)|\(alertPresented)")
        #endif

        print("MENU DIALOG TEST: \(checks - failures)/\(checks) passed")
        if failures > 0 {
            exit(1)
        }
    }
}
