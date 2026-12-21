// SPDX-License-Identifier: MPL-2.0
// HB-P8-SUI-3-swiftui-app.swift — Real live EdenOS SwiftUI verification app
// exercising SwiftUI.framework, SwiftUICore.framework, AttributeGraph.framework,
// Observation (@Observable), Combine, CADisplayLink, NSHostingView, WindowGroup,
// Harmony Light/Dark semantic Colors, .material (backdrop_blur=off), and
// CoreUI Phosphor MIT Image(systemName:).

import Foundation
import CoreGraphics
import AppKit
import Observation
import Combine
import SwiftUI

// MARK: - @Observable Reactive Model (Tracked by libswiftObservation + AttributeGraph)

@Observable
final class HarmonyCounterModel {
    var count: Int = 0
    var statusText: String = "AttributeGraph Ready"

    func increment() {
        count += 1
        statusText = "AttributeGraph Updated (\(count))"
    }

    func reset() {
        count = 0
        statusText = "AttributeGraph Reset"
    }
}

// MARK: - Harmony Showcase SwiftUI View

struct HarmonySwiftUICardView: View {
    let model: HarmonyCounterModel
    @State private var localTaps: Int = 0
    @Environment(\.colorScheme) private var colorScheme
    @Environment(\.harmonyBackdropBlurEnabled) private var blurEnabled

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            // Top Header Bar
            HStack(alignment: .center, spacing: 12) {
                ZStack {
                    RoundedRectangle(cornerRadius: 12)
                        .fill(Color.accentColor.opacity(colorScheme == .dark ? 0.22 : 0.14))
                        .frame(width: 44, height: 44)
                    Image(systemName: "eden.leaf")
                        .font(.system(size: 22, weight: .semibold))
                        .foregroundColor(.accentColor)
                }

                VStack(alignment: .leading, spacing: 3) {
                    Text("EdenOS SwiftUI")
                        .font(.title)
                        .foregroundColor(.primary)
                    Text("OpenSwiftUI MIT • AttributeGraph • Harmony \(colorScheme == .dark ? "Dark" : "Light")")
                        .font(.subheadline)
                        .foregroundColor(.secondary)
                }

                Spacer()

                HStack(spacing: 6) {
                    Image(systemName: "checkmark.circle.fill")
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundColor(.accentColor)
                    Text(blurEnabled ? "Blur ON" : "Blur OFF")
                        .font(.caption)
                        .foregroundColor(.primary)
                }
                .padding(EdgeInsets(top: 6, leading: 11, bottom: 6, trailing: 11))
                .background(Color.harmonySecondarySurface)
                .cornerRadius(12)
            }

            Divider()

            // Elevated Material Card with Live Reactive Counter
            VStack(alignment: .leading, spacing: 14) {
                HStack(alignment: .center, spacing: 10) {
                    Image(systemName: "sparkles")
                        .font(.system(size: 16, weight: .semibold))
                        .foregroundColor(.accentColor)
                    Text("Reactive State & AttributeGraph")
                        .font(.headline)
                        .foregroundColor(.primary)
                    Spacer()
                    Text(model.statusText)
                        .font(.caption)
                        .foregroundColor(.secondary)
                }

                HStack(alignment: .center, spacing: 16) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("Count: \(model.count)")
                            .font(.system(size: 30, weight: .bold).monospacedDigit())
                            .foregroundColor(.primary)
                        Text("Local @State taps: \(localTaps) • 2x Retina CoreText")
                            .font(.callout)
                            .foregroundColor(.secondary)
                    }

                    Spacer()

                    HStack(spacing: 10) {
                        Button("Reset") {
                            model.reset()
                            localTaps = 0
                        }
                        .buttonStyle(.bordered)
                        .accessibilityIdentifier("reset-btn")

                        Button("Increment +1") {
                            model.increment()
                            localTaps += 1
                        }
                        .buttonStyle(.borderedProminent)
                        .accessibilityIdentifier("increment-btn")
                    }
                }
            }
            .padding(20)
            .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 14))

            // Footer Metadata Row (3 Harmony Metric Pills)
            HStack(alignment: .center, spacing: 12) {
                HStack(spacing: 8) {
                    Image(systemName: "gearshape.fill")
                        .font(.system(size: 14, weight: .medium))
                        .foregroundColor(.accentColor)
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Graph Engine")
                            .font(.caption)
                            .foregroundColor(.secondary)
                        Text("AttributeGraph")
                            .font(.headline)
                            .foregroundColor(.primary)
                    }
                }
                .padding(12)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))

                HStack(spacing: 8) {
                    Image(systemName: "sun.max.fill")
                        .font(.system(size: 14, weight: .medium))
                        .foregroundColor(.accentColor)
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Appearance")
                            .font(.caption)
                            .foregroundColor(.secondary)
                        Text(colorScheme == .dark ? "Forest Basalt" : "Sunlit Alabaster")
                            .font(.headline)
                            .foregroundColor(.primary)
                    }
                }
                .padding(12)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))

                HStack(spacing: 8) {
                    Image(systemName: "star.fill")
                        .font(.system(size: 14, weight: .medium))
                        .foregroundColor(.accentColor)
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Icons & Text")
                            .font(.caption)
                            .foregroundColor(.secondary)
                        Text("Phosphor + CoreText")
                            .font(.headline)
                            .foregroundColor(.primary)
                    }
                }
                .padding(12)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))
            }
        }
        .padding(26)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Color.harmonyWindowBackground)
    }
}

// MARK: - WindowGroup Scene Declaration

struct EdenSwiftUIShowcaseApp: App {
    let model = HarmonyCounterModel()

    init() {}

    var body: some Scene {
        WindowGroup("EdenOS SwiftUI Harmony", defaultSize: CGSize(width: 720, height: 390)) {
            HarmonySwiftUICardView(model: model)
        }
    }
}

// MARK: - Functional Self-Test & Live GUI Entrypoint

private var failCount = 0

private func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    if cond {
        print("CHECK \(name) PASS" + (detail.isEmpty ? "" : " (\(detail))"))
    } else {
        failCount += 1
        print("CHECK \(name) FAIL" + (detail.isEmpty ? "" : " (\(detail))"))
    }
}

private func runSelfTest() -> Int32 {
    HarmonyBridge.bootstrap()
    let model = HarmonyCounterModel()
    let hostingView = NSHostingView(rootView: HarmonySwiftUICardView(model: model))
    let hostingVC = NSHostingController(rootView: HarmonySwiftUICardView(model: model))
    hostingVC.loadView()

    hostingView.frame = NSRect(x: 0, y: 0, width: 720, height: 390)
    hostingView.layoutSubtreeIfNeeded()

    let fit = hostingView.fittingSize
    check("hosting_fitting_size", fit.width > 200 && fit.height > 150,
          "fit=\(Int(fit.width))x\(Int(fit.height))")

    let initialTexts = hostingView.renderedTexts()
    let stats0 = hostingView.attributeGraphStats
    check("initial_render_text",
          initialTexts.contains("EdenOS SwiftUI") && initialTexts.contains("Count: 0") && initialTexts.contains("Local @State taps: 0 • 2x Retina CoreText"),
          "bodyEvals=\(stats0.bodyEvaluations) texts=\(initialTexts.count)")

    // Trigger reactive @State + @Observable mutation via Button -> AttributeGraph dirty-node update
    let clicked1 = hostingView.performButtonAction(identifier: "increment-btn")
    let texts1 = hostingView.renderedTexts()
    let stats1 = hostingView.attributeGraphStats
    check("reactive_mutation_1",
          clicked1 && model.count == 1 &&
          texts1.contains("Count: 1") &&
          texts1.contains("Local @State taps: 1 • 2x Retina CoreText") &&
          stats1.dirtyMutations > stats0.dirtyMutations &&
          stats1.bodyEvaluations > stats0.bodyEvaluations,
          "count=\(model.count) mutations=\(stats1.dirtyMutations) bodyEvals=\(stats1.bodyEvaluations)")

    let clicked2 = hostingView.performButtonAction(identifier: "increment-btn")
    let texts2 = hostingView.renderedTexts()
    let stats2 = hostingView.attributeGraphStats
    check("reactive_mutation_2",
          clicked2 && model.count == 2 &&
          texts2.contains("Count: 2") &&
          texts2.contains("Local @State taps: 2 • 2x Retina CoreText") &&
          stats2.bodyEvaluations > stats1.bodyEvaluations,
          "count=\(model.count) bodyEvals=\(stats2.bodyEvaluations)")

    // Verify Light vs Dark Harmony semantic Color tokens
    let lightBg = Color.harmonyWindowBackground.resolve(in: .light)
    let darkBg = Color.harmonyWindowBackground.resolve(in: .dark)
    let lightAccent = Color.accentColor.resolve(in: .light)
    let darkAccent = Color.accentColor.resolve(in: .dark)
    check("harmony_light_dark_tokens",
          lightBg.red > 0.94 && darkBg.red < 0.12 &&
          lightAccent.green > 0.44 && darkAccent.green > 0.65,
          "lightBg=(\(Int(lightBg.red*255)),\(Int(lightBg.green*255)),\(Int(lightBg.blue*255))) darkBg=(\(Int(darkBg.red*255)),\(Int(darkBg.green*255)),\(Int(darkBg.blue*255)))")

    // Verify backdrop blur is OFF by default
    let blurDefault = HarmonyBridge.isBackdropBlurEnabled()
    check("backdrop_blur_default_off", blurDefault == false, "backdrop_blur=\(blurDefault)")

    // Verify CoreUI Phosphor MIT symbol lookup
    let leafImg = HarmonyBridge.systemSymbolImage(name: "eden.leaf", pointSize: 20, color: lightAccent)
    check("coreui_phosphor_symbol", leafImg != nil, "eden.leaf=\(leafImg != nil)")

    // Verify NSHostingController preferredContentSize
    check("hosting_controller_preferred_size",
          hostingVC.preferredContentSize.width > 200 && hostingVC.preferredContentSize.height > 150,
          "pref=\(Int(hostingVC.preferredContentSize.width))x\(Int(hostingVC.preferredContentSize.height))")

    print("FAILS=\(failCount)")
    print("HB-P8-SUI-3-SELF-TEST-DONE")
    fflush(nil)
    return failCount == 0 ? 0 : 1
}

private final class LiveGUIDelegate: NSObject, NSApplicationDelegate {
    let model = HarmonyCounterModel()
    var window: NSWindow?
    var hostingView: NSHostingView<HarmonySwiftUICardView>?
    let initialAppearance: String?

    init(initialAppearance: String?) {
        self.initialAppearance = initialAppearance
        super.init()
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        _ = notification
        HarmonyBridge.bootstrap()

        let hv = NSHostingView(rootView: HarmonySwiftUICardView(model: model))
        let style: NSWindow.StyleMask = [.titled, .closable, .miniaturizable, .resizable]
        let rect = NSRect(x: 240, y: 180, width: 740, height: 420)
        let win = NSWindow(contentRect: rect, styleMask: style, backing: .buffered, defer: false)
        win.title = "EdenOS SwiftUI Harmony"

        if let mode = initialAppearance {
            if mode == "dark" {
                win.appearance = NSAppearance(named: .darkAqua)
            } else if mode == "light" {
                win.appearance = NSAppearance(named: .aqua)
            }
        }

        win.contentView = hv
        hv.frame = NSRect(origin: .zero, size: rect.size)
        hv.refreshAppearanceFromSystem()
        hv.layoutSubtreeIfNeeded()
        win.center()

        self.window = win
        self.hostingView = hv

        // Trigger 3 live reactive increments through AttributeGraph (Count: 0 -> 3)
        // before presenting the window so both arm64 HVF and amd64 TCG render the
        // mutated DisplayList in a single crisp pass.
        _ = hv.performButtonAction(identifier: "increment-btn")
        _ = hv.performButtonAction(identifier: "increment-btn")
        _ = hv.performButtonAction(identifier: "increment-btn")

        win.makeKeyAndOrderFront(nil)
        win.displayIfNeeded()
        NSApp.activate(ignoringOtherApps: true)

        let stats = hv.attributeGraphStats
        print("HB-P8-SUI-3-GUI-READY count=\(self.model.count) bodyEvals=\(stats.bodyEvaluations) mutations=\(stats.dirtyMutations)")
        fflush(nil)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}

@main
struct HBP8SUI3Entry {
    static func main() {
        let args = ProcessInfo.processInfo.arguments
        if args.contains("--self-test") {
            exit(runSelfTest())
        }

        var mode: String? = nil
        if let idx = args.firstIndex(of: "--appearance"), idx + 1 < args.count {
            mode = args[idx + 1]
        }

        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        let delegate = LiveGUIDelegate(initialAppearance: mode)
        app.delegate = delegate
        withExtendedLifetime(delegate) {
            app.run()
        }
    }
}
