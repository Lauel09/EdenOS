// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// app_swiftui_onchange_environment_test.swift -- @EnvironmentObject redraws on
// objectWillChange and follows a replaced object.

import Foundation
import CoreGraphics
import AppKit
import SwiftUI

private var checks = 0
private var failures = 0
private var envCalls: [String] = []

private func recordEnv(_ line: String) {
    envCalls.append(line)
    print("CALL \(line)")
}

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

private var lastEnvPrinted: Int?

private final class EnvModel: ObservableObject {
    @Published var value = 0
}

private struct EnvView: View {
    @EnvironmentObject var model: EnvModel

    var body: some View {
        let value = model.value
        if lastEnvPrinted != value {
            lastEnvPrinted = value
            recordEnv("env body value=\(value)")
        }
        return Text("env=\(value)")
    }
}

private struct EnvRoot: View {
    let model: EnvModel

    var body: some View {
        #if EDENOS
        EnvView().environment(EnvModel.environmentStore, model)
        #else
        EnvView().environmentObject(model)
        #endif
    }
}

private func makeWindow<Content: View>(_ host: NSHostingView<Content>) -> NSWindow {
    let window = NSWindow(
        contentRect: NSRect(x: 0, y: 0, width: 320, height: 200),
        styleMask: [.titled],
        backing: .buffered,
        defer: false
    )
    window.contentView = host
    host.frame = NSRect(x: 0, y: 0, width: 320, height: 200)
    window.orderFront(nil)
    return window
}

private func settle<Content: View>(_ host: NSHostingView<Content>) {
    #if EDENOS
    host.flushGraphNow()
    #endif
    for _ in 0..<4 {
        RunLoop.main.run(until: Date().addingTimeInterval(0.02))
    }
}

@main
struct OnChangeEnvironmentTest {
    static func main() {
        _ = NSApplication.shared

        // @EnvironmentObject listens, and a replaced object takes over.
        let first = EnvModel()
        let envHost = NSHostingView(rootView: EnvRoot(model: first))
        let envWindow = makeWindow(envHost)
        settle(envHost)
        first.value = 1
        settle(envHost)
        first.value = 2
        settle(envHost)
        let second = EnvModel()
        second.value = 5
        envHost.rootView = EnvRoot(model: second)
        settle(envHost)
        first.value = 3
        settle(envHost)
        second.value = 6
        settle(envHost)
        #if EDENOS
        let envTexts = envHost.renderedTexts()
        check("environment_finished", envTexts.contains("env=6"), "\(envTexts)")
        #else
        check("environment_finished", true)
        #endif
        check("environment_calls", envCalls == [
            "env body value=0",
            "env body value=1",
            "env body value=2",
            "env body value=5",
            "env body value=6",
        ], "\(envCalls)")
        envWindow.orderOut(nil)

        print("FAILS=\(failures)")
        print("SWIFTUI-ONCHANGE-ENVIRONMENT-PROBE-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
