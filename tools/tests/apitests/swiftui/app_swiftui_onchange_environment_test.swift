// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// app_swiftui_onchange_environment_test.swift -- onChange(of:initial:_:)
// reports each rendered change after the body runs, keeps its last value
// across parent rebuilds, and coalesces two changes in one update.
// @EnvironmentObject redraws on objectWillChange and follows a replaced object.

import Foundation
import CoreGraphics
import AppKit
import SwiftUI

private var checks = 0
private var failures = 0
private var inBody = false
private var changeCalls: [String] = []
private var envCalls: [String] = []

private func recordChange(_ line: String) {
    changeCalls.append(line)
    print("CALL \(line)")
}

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

private final class Model: ObservableObject {
    @Published var value = 0
}

private struct ChangeParent: View {
    @ObservedObject var model: Model
    let tag: String

    var body: some View {
        inBody = true
        defer { inBody = false }
        return Text("\(tag)=\(model.value)")
            .onChange(of: model.value, initial: false) { old, new in
                recordChange("pair initial=false \(old)->\(new) inBody=\(inBody ? 1 : 0)")
            }
            .onChange(of: model.value, initial: true) { old, new in
                recordChange("pair initial=true \(old)->\(new) inBody=\(inBody ? 1 : 0)")
            }
            .onChange(of: model.value, initial: false) {
                recordChange("plain initial=false \(model.value) inBody=\(inBody ? 1 : 0)")
            }
            .onChange(of: model.value, initial: true) {
                recordChange("plain initial=true \(model.value) inBody=\(inBody ? 1 : 0)")
            }
    }
}

private struct ChangeRoot: View {
    let model: Model
    let tag: String

    var body: some View {
        ChangeParent(model: model, tag: tag)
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

        // 1. Both onChange forms, initial true and false, two changes in one update.
        let model = Model()
        let changeHost = NSHostingView(rootView: ChangeRoot(model: model, tag: "A"))
        let changeWindow = makeWindow(changeHost)
        settle(changeHost)
        model.value = 1
        settle(changeHost)
        model.value = 2
        model.value = 3
        settle(changeHost)
        // Parent rebuild keeps the last value.
        changeHost.rootView = ChangeRoot(model: model, tag: "B")
        settle(changeHost)
        model.value = 4
        settle(changeHost)
        #if EDENOS
        let changeTexts = changeHost.renderedTexts()
        check("onchange_finished", changeTexts.contains("B=4"), "\(changeTexts)")
        #else
        check("onchange_finished", true)
        #endif
        check("onchange_calls", changeCalls == [
            "pair initial=true 0->0 inBody=0",
            "plain initial=true 0 inBody=0",
            "pair initial=false 0->1 inBody=0",
            "pair initial=true 0->1 inBody=0",
            "plain initial=false 1 inBody=0",
            "plain initial=true 1 inBody=0",
            "pair initial=false 1->3 inBody=0",
            "pair initial=true 1->3 inBody=0",
            "plain initial=false 3 inBody=0",
            "plain initial=true 3 inBody=0",
            "pair initial=false 3->4 inBody=0",
            "pair initial=true 3->4 inBody=0",
            "plain initial=false 4 inBody=0",
            "plain initial=true 4 inBody=0",
        ], "\(changeCalls)")
        changeWindow.orderOut(nil)

        // 2. @EnvironmentObject listens, and a replaced object takes over.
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
