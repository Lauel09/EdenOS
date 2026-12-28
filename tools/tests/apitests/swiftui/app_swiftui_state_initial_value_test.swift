// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// app_swiftui_state_initial_value_test.swift -- State(initialValue:) storage
// must be installed when the view is evaluated, update the view when mutated,
// and keep its value when the parent view is rebuilt.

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

private struct InitialValueCounterView: View {
    @State private var count: Int
    let label: String
    let incrementID: String

    init(label: String, incrementID: String, initialCount: Int = 0) {
        self.label = label
        self.incrementID = incrementID
        self._count = State(initialValue: initialCount)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Count=\(count)")
            Text("Label=\(label)")
            Button("Increment") { count += 1 }
                .accessibilityIdentifier(incrementID)
        }
    }
}

#if EDENOS
private func has(_ texts: [String], _ exact: String) -> Bool {
    texts.contains { $0 == exact }
}
#else
private final class CountRecorder {
    var values: [Int] = []
}

private struct CounterOnAppearView: View {
    @State private var count: Int
    let recorder: CountRecorder

    init(initialCount: Int, recorder: CountRecorder) {
        self._count = State(initialValue: initialCount)
        self.recorder = recorder
    }

    var body: some View {
        Text("Count=\(count)")
            .onAppear {
                count += 1
                recorder.values.append(count)
            }
    }
}
#endif

@main
struct StateInitialValueTest {
    static func main() {
        _ = NSApplication.shared
        // Public API sanity on both systems, plus an actual State(initialValue:)
        // counter update on macOS.
        let standalone = State(initialValue: 7)
        let fitted = NSHostingView(rootView: InitialValueCounterView(label: "A", incrementID: "inc-a")).fittingSize
        var apiOK = standalone.wrappedValue == 7 && fitted.width > 0 && fitted.height > 0
        #if !EDENOS
        NSApplication.shared.setActivationPolicy(.accessory)
        let recorder = CountRecorder()
        let host = NSHostingView(rootView: CounterOnAppearView(initialCount: 0, recorder: recorder))
        let window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 320, height: 240),
            styleMask: [.titled],
            backing: .buffered,
            defer: false
        )
        window.contentView = host
        window.orderFront(nil)
        for _ in 0..<10 {
            RunLoop.main.run(until: Date().addingTimeInterval(0.05))
        }
        window.orderOut(nil)
        apiOK = apiOK && recorder.values == [1]
        #endif
        check("state_initial_value_api", apiOK)

        #if EDENOS
        let host = NSHostingView(rootView: InitialValueCounterView(label: "A", incrementID: "inc-a"))
        host.frame = NSRect(x: 0, y: 0, width: 360, height: 240)
        host.flushGraphNow()
        let initialTexts = host.renderedTexts()
        check("initial_count_zero", has(initialTexts, "Count=0"), "\(initialTexts)")

        let clicked = host.performButtonAction(identifier: "inc-a")
        let afterOne = host.renderedTexts()
        check("click_updates_state", clicked && has(afterOne, "Count=1"), "\(afterOne)")

        let clickedAgain = host.performButtonAction(identifier: "inc-a")
        let afterTwo = host.renderedTexts()
        check("second_click_updates_state", clickedAgain && has(afterTwo, "Count=2"), "\(afterTwo)")

        host.rootView = InitialValueCounterView(label: "B", incrementID: "inc-a")
        host.flushGraphNow()
        let afterRebuild = host.renderedTexts()
        check("parent_rebuild_keeps_value",
              has(afterRebuild, "Count=2") && has(afterRebuild, "Label=B"), "\(afterRebuild)")

        let clickedAfterRebuild = host.performButtonAction(identifier: "inc-a")
        let afterRebuildClick = host.renderedTexts()
        check("state_still_updates_after_rebuild",
              clickedAfterRebuild && has(afterRebuildClick, "Count=3"), "\(afterRebuildClick)")

        // Two sibling counters of the same view type must not share State storage.
        let pair = VStack {
            InitialValueCounterView(label: "Left", incrementID: "inc-left")
            InitialValueCounterView(label: "Right", incrementID: "inc-right")
        }
        let pairHost = NSHostingView(rootView: pair)
        pairHost.frame = NSRect(x: 0, y: 0, width: 360, height: 320)
        pairHost.flushGraphNow()
        let leftClicked = pairHost.performButtonAction(identifier: "inc-left")
        let pairTexts = pairHost.renderedTexts()
        let leftCount = pairTexts.filter { $0 == "Count=1" }.count
        let zeroCount = pairTexts.filter { $0 == "Count=0" }.count
        check("sibling_state_isolated", leftClicked && leftCount == 1 && zeroCount == 1, "\(pairTexts)")
        #endif

        print("FAILS=\(failures)")
        print("APPKIT-SWIFTUI-STATE-INITIAL-VALUE-PROBE-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
