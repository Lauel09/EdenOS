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
        EnvView().environmentObject(model)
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
    _ = host
    for _ in 0..<4 {
        RunLoop.main.run(until: Date().addingTimeInterval(0.05))
    }
}

private struct RowItem: Identifiable {
    let id: String
    let value: Int
}

private var rowStates: [String: String] = [:]

private struct StateRow: View {
    let item: RowItem
    @State private var seed: String

    init(item: RowItem) {
        self.item = item
        _seed = State(initialValue: item.id)
    }

    var body: some View {
        rowStates[item.id] = seed
        return Text("row \(item.id)=\(seed) value=\(item.value)")
            .onChange(of: item.value, initial: false) { old, new in
                recordChange("row \(item.id) \(old)->\(new) inBody=\(inBody ? 1 : 0)")
            }
    }
}

private struct RowList: View {
    let items: [RowItem]

    var body: some View {
        ForEach(items) { item in
            StateRow(item: item)
        }
    }
}

private struct BranchView: View {
    let flag: Bool
    let value: Int

    var body: some View {
        if flag {
            Text("branch A")
                .onChange(of: value, initial: false) { old, new in
                    recordChange("branch A \(old)->\(new) inBody=\(inBody ? 1 : 0)")
                }
        } else {
            Text("branch B")
                .onChange(of: value, initial: false) { old, new in
                    recordChange("branch B \(old)->\(new) inBody=\(inBody ? 1 : 0)")
                }
        }
    }
}

private func rowStatesMatch(_ items: [RowItem]) -> Bool {
    items.allSatisfy { rowStates[$0.id] == $0.id }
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

        // 3. Rows keep identity by id, conditional branches keep separate identity,
        // and @State follows its row across deletion and insertion.
        let rowsA = [
            RowItem(id: "A", value: 1),
            RowItem(id: "B", value: 2),
            RowItem(id: "C", value: 3),
        ]
        let rowHost = NSHostingView(rootView: RowList(items: rowsA))
        let rowWindow = makeWindow(rowHost)
        settle(rowHost)
        let branchHost = NSHostingView(rootView: BranchView(flag: true, value: 1))
        let branchWindow = makeWindow(branchHost)
        settle(branchHost)
        let callsBeforeIdentity = changeCalls.count

        let rowsAfterDelete = [
            RowItem(id: "B", value: 2),
            RowItem(id: "C", value: 3),
        ]
        rowHost.rootView = RowList(items: rowsAfterDelete)
        settle(rowHost)
        check("row_state_after_delete", rowStatesMatch(rowsAfterDelete), "\(rowStates)")

        let rowsAfterInsert = [RowItem(id: "D", value: 10)] + rowsAfterDelete
        rowHost.rootView = RowList(items: rowsAfterInsert)
        settle(rowHost)
        check("row_state_after_insert", rowStatesMatch(rowsAfterInsert), "\(rowStates)")

        branchHost.rootView = BranchView(flag: false, value: 2)
        settle(branchHost)
        check("identity_no_onchange", changeCalls.count == callsBeforeIdentity,
              "\(Array(changeCalls.dropFirst(callsBeforeIdentity)))")

        rowWindow.orderOut(nil)
        branchWindow.orderOut(nil)

        print("FAILS=\(failures)")
        print("SWIFTUI-ONCHANGE-ENVIRONMENT-PROBE-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
