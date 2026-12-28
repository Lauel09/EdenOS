// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// app_swiftui_alert_mouse_test.swift -- Every button in an alert and a
// confirmation dialog must run its action once from a mouse click and from
// the keyboard.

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
        print("CHECK \(name): 0")
        print("FAIL: \(name)\(detail.isEmpty ? "" : " (\(detail))")")
    } else {
        print("CHECK \(name): 1")
    }
}

private struct AlertButtonsView: View {
    let isPresented: Binding<Bool>
    let onCancel: () -> Void
    let onDelete: () -> Void

    var body: some View {
        Text("Alert Host").alert(
            Text("Delete File?"),
            isPresented: isPresented,
            presenting: "file.txt"
        ) { _ in
            Button("Cancel") { onCancel() }
            Button("Delete") { onDelete() }
        } message: { item in
            Text("Remove \(item)?")
        }
    }
}

private struct ConfirmButtonsView: View {
    let isPresented: Binding<Bool>
    let onCancel: () -> Void
    let onOK: () -> Void

    var body: some View {
        Text("Confirm Host").confirmationDialog(
            Text("Apply Changes?"),
            isPresented: isPresented
        ) {
            Button("Cancel") { onCancel() }
            Button("OK") { onOK() }
        } message: {
            Text("This updates the document.")
        }
    }
}

#if EDENOS
private func allSubviews(of view: NSView) -> [NSView] {
    view.subviews + view.subviews.flatMap { allSubviews(of: $0) }
}

private func button(titled title: String, in host: NSView) -> NSButton? {
    allSubviews(of: host).compactMap { $0 as? NSButton }.first { $0.title == title }
}

private func makeWindow(host: NSView) -> NSWindow {
    let window = NSWindow(
        contentRect: NSRect(x: 0, y: 0, width: 380, height: 260),
        styleMask: [.titled, .closable],
        backing: .buffered,
        defer: false
    )
    window.contentView = host
    host.frame = NSRect(x: 0, y: 0, width: 380, height: 260)
    host.layoutSubtreeIfNeeded()
    return window
}

private func clickWithMouse(_ button: NSButton) -> Bool {
    guard let window = button.window else { return false }
    button.superview?.layoutSubtreeIfNeeded()
    let local = NSPoint(x: button.bounds.midX, y: button.bounds.midY)
    let windowPoint = button.convert(local, to: nil)
    guard let down = NSEvent.mouseEvent(
        with: .leftMouseDown,
        location: windowPoint,
        modifierFlags: [],
        timestamp: 10.0,
        windowNumber: window.windowNumber,
        context: nil,
        eventNumber: 1,
        clickCount: 1,
        pressure: 1.0
    ), let up = NSEvent.mouseEvent(
        with: .leftMouseUp,
        location: windowPoint,
        modifierFlags: [],
        timestamp: 10.1,
        windowNumber: window.windowNumber,
        context: nil,
        eventNumber: 2,
        clickCount: 1,
        pressure: 0.0
    ) else {
        return false
    }
    NSApp.postEvent(up, atStart: true)
    button.mouseDown(with: down)
    _ = NSApp.nextEvent(matching: .leftMouseUp, until: Date.distantPast, inMode: .default, dequeue: true)
    return true
}

private func pressSpace(_ button: NSButton) -> Bool {
    guard let window = button.window, let event = NSEvent.keyEvent(
        with: .keyDown,
        location: .zero,
        modifierFlags: [],
        timestamp: 20.0,
        windowNumber: window.windowNumber,
        context: nil,
        characters: " ",
        charactersIgnoringModifiers: " ",
        isARepeat: false,
        keyCode: 49
    ) else {
        return false
    }
    button.keyDown(with: event)
    return true
}
#endif

@main
struct AlertMouseTest {
    static func main() {
        _ = NSApplication.shared

        // Compile-only sanity on both macOS and EdenOS without presenting a dialog.
        let hidden = Binding<Bool>(get: { false }, set: { _ in })
        let compileAlert = NSHostingView(rootView: AlertButtonsView(
            isPresented: hidden,
            onCancel: {},
            onDelete: {}
        )).fittingSize
        let compileConfirm = NSHostingView(rootView: ConfirmButtonsView(
            isPresented: hidden,
            onCancel: {},
            onOK: {}
        )).fittingSize
        check("api_compiles", compileAlert.width > 0 && compileConfirm.width > 0)

        #if EDENOS
        // 1. Alert: both buttons respond to a mouse click, once per click.
        var alertPresented = true
        var alertCancelHits = 0
        var alertDeleteHits = 0
        let alertBinding = Binding<Bool>(
            get: { alertPresented },
            set: { alertPresented = $0 }
        )
        let alertHost = NSHostingView(rootView: AlertButtonsView(
            isPresented: alertBinding,
            onCancel: { alertCancelHits += 1 },
            onDelete: { alertDeleteHits += 1 }
        ))
        let alertWindow = makeWindow(host: alertHost)
        alertHost.flushGraphNow()
        alertHost.layoutSubtreeIfNeeded()

        if let cancel = button(titled: "Cancel", in: alertHost) {
            alertCancelHits = 0
            alertDeleteHits = 0
            let sent = clickWithMouse(cancel)
            check("alert_mouse_cancel", sent && alertCancelHits == 1 && alertDeleteHits == 0 && !alertPresented,
                  "hits=\(alertCancelHits)/\(alertDeleteHits) presented=\(alertPresented)")
        } else {
            check("alert_mouse_cancel", false, "button missing")
        }

        alertPresented = true
        alertCancelHits = 0
        alertDeleteHits = 0
        alertHost.viewGraphHost.markStateDirty()
        alertHost.flushGraphNow()
        alertHost.layoutSubtreeIfNeeded()
        if let delete = button(titled: "Delete", in: alertHost) {
            let sent = clickWithMouse(delete)
            check("alert_mouse_delete", sent && alertDeleteHits == 1 && alertCancelHits == 0 && !alertPresented,
                  "hits=\(alertCancelHits)/\(alertDeleteHits) presented=\(alertPresented)")
        } else {
            check("alert_mouse_delete", false, "button missing")
        }

        // 2. Alert: keyboard activation still runs the action exactly once.
        alertPresented = true
        alertCancelHits = 0
        alertDeleteHits = 0
        alertHost.viewGraphHost.markStateDirty()
        alertHost.flushGraphNow()
        alertHost.layoutSubtreeIfNeeded()
        if let delete = button(titled: "Delete", in: alertHost) {
            let sent = pressSpace(delete)
            check("alert_keyboard_delete", sent && alertDeleteHits == 1 && alertCancelHits == 0 && !alertPresented,
                  "hits=\(alertCancelHits)/\(alertDeleteHits) presented=\(alertPresented)")
        } else {
            check("alert_keyboard_delete", false, "button missing")
        }
        alertWindow.orderOut(nil)

        // 3. Confirmation dialog: both buttons respond to a mouse click, once per click.
        var confirmPresented = true
        var confirmCancelHits = 0
        var confirmOKHits = 0
        let confirmBinding = Binding<Bool>(
            get: { confirmPresented },
            set: { confirmPresented = $0 }
        )
        let confirmHost = NSHostingView(rootView: ConfirmButtonsView(
            isPresented: confirmBinding,
            onCancel: { confirmCancelHits += 1 },
            onOK: { confirmOKHits += 1 }
        ))
        let confirmWindow = makeWindow(host: confirmHost)
        confirmHost.flushGraphNow()
        confirmHost.layoutSubtreeIfNeeded()

        if let cancel = button(titled: "Cancel", in: confirmHost) {
            confirmCancelHits = 0
            confirmOKHits = 0
            let sent = clickWithMouse(cancel)
            check("dialog_mouse_cancel", sent && confirmCancelHits == 1 && confirmOKHits == 0 && !confirmPresented,
                  "hits=\(confirmCancelHits)/\(confirmOKHits) presented=\(confirmPresented)")
        } else {
            check("dialog_mouse_cancel", false, "button missing")
        }

        confirmPresented = true
        confirmCancelHits = 0
        confirmOKHits = 0
        confirmHost.viewGraphHost.markStateDirty()
        confirmHost.flushGraphNow()
        confirmHost.layoutSubtreeIfNeeded()
        if let ok = button(titled: "OK", in: confirmHost) {
            let sent = clickWithMouse(ok)
            check("dialog_mouse_ok", sent && confirmOKHits == 1 && confirmCancelHits == 0 && !confirmPresented,
                  "hits=\(confirmCancelHits)/\(confirmOKHits) presented=\(confirmPresented)")
        } else {
            check("dialog_mouse_ok", false, "button missing")
        }

        // 4. Confirmation dialog: keyboard activation still runs the action exactly once.
        confirmPresented = true
        confirmCancelHits = 0
        confirmOKHits = 0
        confirmHost.viewGraphHost.markStateDirty()
        confirmHost.flushGraphNow()
        confirmHost.layoutSubtreeIfNeeded()
        if let ok = button(titled: "OK", in: confirmHost) {
            let sent = pressSpace(ok)
            check("dialog_keyboard_ok", sent && confirmOKHits == 1 && confirmCancelHits == 0 && !confirmPresented,
                  "hits=\(confirmCancelHits)/\(confirmOKHits) presented=\(confirmPresented)")
        } else {
            check("dialog_keyboard_ok", false, "button missing")
        }
        confirmWindow.orderOut(nil)
        #endif

        print("FAILS=\(failures)")
        print("APPKIT-SWIFTUI-ALERT-MOUSE-PROBE-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
