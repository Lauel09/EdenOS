// SPDX-License-Identifier: MPL-2.0
// HB-P8-swiftui-visual-app.swift — Interactive Harmony SwiftUI Showcase (880x620 @ 2x Retina)
// Compiled strictly against ../build/sdk-edenos-{arm64,amd64}/ (zero host SDK leaks).
//
// Exercises:
//   - SwiftUI + SwiftUICore + AttributeGraph + Observation (@Observable) + Combine
//   - Warm sunlit alabaster (#F6F5F1) & deep forest-basalt (#141716) surfaces
//   - Lively Harmony semantic accents: Emerald (#1F7A63/#34B391), Amber (#C88A2E/#E3A84B),
//     Slate Indigo (#4A6FA5/#6E95CC), Coral (#C94A4A/#E56B6B)
//   - Sidebar + content HStack/VStack/ZStack layout with Phosphor MIT icons
//   - Interactive @Observable / @State controls: Light/Dark toggle, counter, slider, toggle
//   - Lightweight tinted .material surfaces (EnableBackdropBlur=false default)
//   - Live serial markers: SUI4_READY, SUI4_CLICK_OK, SUI4_DARK_OK

import Foundation
import CoreGraphics
import AppKit
import Observation
import Combine
import SwiftUI

// MARK: - Harmony Lively Semantic Palette Helpers

private struct HarmonyPalette {
    let isDark: Bool

    var emerald: Color {
        isDark
            ? Color(red: 0x34 / 255.0, green: 0xB3 / 255.0, blue: 0x91 / 255.0)
            : Color(red: 0x1F / 255.0, green: 0x7A / 255.0, blue: 0x63 / 255.0)
    }

    var amber: Color {
        isDark
            ? Color(red: 0xE3 / 255.0, green: 0xA8 / 255.0, blue: 0x4B / 255.0)
            : Color(red: 0xC8 / 255.0, green: 0x8A / 255.0, blue: 0x2E / 255.0)
    }

    var indigo: Color {
        isDark
            ? Color(red: 0x6E / 255.0, green: 0x95 / 255.0, blue: 0xCC / 255.0)
            : Color(red: 0x4A / 255.0, green: 0x6F / 255.0, blue: 0xA5 / 255.0)
    }

    var coral: Color {
        isDark
            ? Color(red: 0xE5 / 255.0, green: 0x6B / 255.0, blue: 0x6B / 255.0)
            : Color(red: 0xC9 / 255.0, green: 0x4A / 255.0, blue: 0x4A / 255.0)
    }

    var sidebarBg: Color {
        isDark
            ? Color(red: 0x10 / 255.0, green: 0x13 / 255.0, blue: 0x12 / 255.0)
            : Color(red: 0xEF / 255.0, green: 0xED / 255.0, blue: 0xE6 / 255.0)
    }

    var canvasBg: Color {
        isDark
            ? Color(red: 0x14 / 255.0, green: 0x17 / 255.0, blue: 0x16 / 255.0)
            : Color(red: 0xF6 / 255.0, green: 0xF5 / 255.0, blue: 0xF1 / 255.0)
    }

    var cardBg: Color {
        isDark
            ? Color(red: 0x1B / 255.0, green: 0x20 / 255.0, blue: 0x1E / 255.0)
            : Color(red: 0xFD / 255.0, green: 0xFC / 255.0, blue: 0xFA / 255.0)
    }

    var hairline: Color {
        isDark
            ? Color(red: 0x2D / 255.0, green: 0x35 / 255.0, blue: 0x32 / 255.0)
            : Color(red: 0xDE / 255.0, green: 0xDA / 255.0, blue: 0xCF / 255.0)
    }
}

// MARK: - @Observable Reactive Showcase Model

private struct NavItem: Identifiable {
    let id: String
    let title: String
    let subtitle: String
    let icon: String
}

private let navItems: [NavItem] = [
    NavItem(id: "harmony", title: "Harmony", subtitle: "Desktop & SwiftUI", icon: "eden.leaf"),
    NavItem(id: "atlas", title: "Atlas", subtitle: "File Manager", icon: "folder.fill"),
    NavItem(id: "beacon", title: "Beacon", subtitle: "Global Search", icon: "magnifyingglass"),
    NavItem(id: "pulse", title: "Pulse", subtitle: "System Monitor", icon: "sparkles"),
    NavItem(id: "settings", title: "Settings", subtitle: "Preferences", icon: "gearshape.fill"),
]

@Observable
final class HarmonyShowcaseModel {
    var selectedNav: String = "harmony"
    var count: Int = 3
    var sliderLevel: Int = 65
    var highContrastBorders: Bool = true
    var isDarkMode: Bool = false
    var interactionCount: Int = 0
    var statusBanner: String = "Ready — AttributeGraph reactive loop active"

    let eventSubject = PassthroughSubject<String, Never>()
    var cancellables = Set<AnyCancellable>()
    var onToggleAppearance: ((Bool) -> Void)?

    init() {
        eventSubject
            .sink { [weak self] msg in
                self?.statusBanner = msg
            }
            .store(in: &cancellables)
    }

    func increment() {
        count += 1
        interactionCount += 1
        eventSubject.send("Counter incremented to \(count) via @Observable + Combine")
        print("SUI4_CLICK_OK action=increment count=\(count) interactions=\(interactionCount)")
        fflush(nil)
    }

    func decrement() {
        count = max(0, count - 1)
        interactionCount += 1
        eventSubject.send("Counter updated to \(count)")
        print("SUI4_CLICK_OK action=decrement count=\(count) interactions=\(interactionCount)")
        fflush(nil)
    }

    func stepSlider(_ delta: Int) {
        sliderLevel = min(100, max(10, sliderLevel + delta))
        interactionCount += 1
        eventSubject.send("Slider level set to \(sliderLevel)%")
        print("SUI4_CLICK_OK action=slider level=\(sliderLevel) interactions=\(interactionCount)")
        fflush(nil)
    }

    func toggleOption() {
        highContrastBorders.toggle()
        interactionCount += 1
        eventSubject.send("Crisp Hairlines: \(highContrastBorders ? "ON" : "OFF")")
        print("SUI4_CLICK_OK action=toggle crisp=\(highContrastBorders) interactions=\(interactionCount)")
        fflush(nil)
    }

    func selectSection(_ id: String, title: String) {
        selectedNav = id
        interactionCount += 1
        eventSubject.send("Switched view to \(title)")
        print("SUI4_CLICK_OK action=nav section=\(id) interactions=\(interactionCount)")
        fflush(nil)
    }

    func toggleAppearance() {
        isDarkMode.toggle()
        interactionCount += 1
        let modeName = isDarkMode ? "Dark (Forest Basalt)" : "Light (Sunlit Alabaster)"
        eventSubject.send("Switched appearance to \(modeName)")
        onToggleAppearance?(isDarkMode)
        if isDarkMode {
            print("SUI4_DARK_OK mode=dark interactions=\(interactionCount)")
        } else {
            print("SUI4_LIGHT_OK mode=light interactions=\(interactionCount)")
        }
        fflush(nil)
    }
}

// MARK: - Harmony SwiftUI Showcase View (880 x 620)

struct HarmonyShowcaseView: View {
    let model: HarmonyShowcaseModel
    @State private var localClicks: Int = 0
    @Environment(\.colorScheme) private var colorScheme
    @Environment(\.harmonyBackdropBlurEnabled) private var blurEnabled

    private var palette: HarmonyPalette {
        HarmonyPalette(isDark: colorScheme == .dark)
    }

    private var activeNav: NavItem {
        navItems.first(where: { $0.id == model.selectedNav }) ?? navItems[0]
    }

    var body: some View {
        HStack(alignment: .top, spacing: 0) {
            // MARK: Sidebar (216 pt)
            VStack(alignment: .leading, spacing: 14) {
                // Brand Header
                HStack(alignment: .center, spacing: 10) {
                    ZStack {
                        RoundedRectangle(cornerRadius: 10)
                            .fill(palette.emerald.opacity(palette.isDark ? 0.24 : 0.14))
                            .frame(width: 38, height: 38)
                        Image(systemName: "eden.leaf")
                            .font(.system(size: 19, weight: .semibold))
                            .foregroundColor(palette.emerald)
                    }
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Harmony")
                            .font(.headline)
                            .foregroundColor(.primary)
                        Text("EdenOS SwiftUI")
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                }
                .padding(EdgeInsets(top: 4, leading: 4, bottom: 4, trailing: 4))

                Divider()

                Text("WORKSPACES")
                    .font(.system(size: 10, weight: .semibold))
                    .foregroundColor(.secondary)
                    .padding(EdgeInsets(top: 0, leading: 8, bottom: 0, trailing: 0))

                // Navigation Items
                VStack(alignment: .leading, spacing: 6) {
                    ForEach(navItems, id: \.id) { item in
                        let isSelected = (item.id == model.selectedNav)
                        Button(action: {
                            model.selectSection(item.id, title: item.title)
                        }) {
                            HStack(alignment: .center, spacing: 10) {
                                Image(systemName: item.icon)
                                    .font(.system(size: 14, weight: .semibold))
                                    .foregroundColor(isSelected ? palette.emerald : .secondary)
                                    .frame(width: 20, height: 20)
                                VStack(alignment: .leading, spacing: 1) {
                                    Text(item.title)
                                        .font(.system(size: 13, weight: isSelected ? .semibold : .medium))
                                        .foregroundColor(.primary)
                                    Text(item.subtitle)
                                        .font(.system(size: 10, weight: .regular))
                                        .foregroundColor(.secondary)
                                }
                                Spacer()
                            }
                            .padding(EdgeInsets(top: 7, leading: 10, bottom: 7, trailing: 10))
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .background(
                                isSelected
                                    ? palette.emerald.opacity(palette.isDark ? 0.20 : 0.12)
                                    : Color.clear
                            )
                            .cornerRadius(9)
                        }
                        .buttonStyle(.plain)
                        .accessibilityIdentifier("nav-\(item.id)")
                    }
                }

                Spacer()

                // Privacy & Performance Badge
                VStack(alignment: .leading, spacing: 6) {
                    HStack(spacing: 6) {
                        Image(systemName: "checkmark.circle.fill")
                            .font(.system(size: 12, weight: .semibold))
                            .foregroundColor(palette.emerald)
                        Text(blurEnabled ? "Backdrop Blur: ON" : "Backdrop Blur: OFF")
                            .font(.system(size: 11, weight: .semibold))
                            .foregroundColor(.primary)
                    }
                    Text("Local-first • Zero telemetry")
                        .font(.system(size: 10, weight: .regular))
                        .foregroundColor(.secondary)
                }
                .padding(11)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))
            }
            .padding(16)
            .frame(width: 224)
            .frame(maxHeight: .infinity, alignment: .topLeading)
            .background(palette.sidebarBg)

            // Vertical Hairline Divider
            Rectangle()
                .fill(palette.hairline)
                .frame(width: 1)
                .frame(maxHeight: .infinity)

            // MARK: Main Content Column
            VStack(alignment: .leading, spacing: 16) {
                // Top Header Bar + Light/Dark Theme Switcher
                HStack(alignment: .center, spacing: 12) {
                    VStack(alignment: .leading, spacing: 3) {
                        Text("\(activeNav.title) • SwiftUI SDK")
                            .font(.title)
                            .foregroundColor(.primary)
                        Text("Dual-Arch arm64 + amd64 • \(palette.isDark ? "Forest Basalt Dark" : "Sunlit Alabaster Light") • 2x Retina")
                            .font(.subheadline)
                            .foregroundColor(.secondary)
                    }

                    Spacer()

                    Button(action: {
                        model.toggleAppearance()
                    }) {
                        HStack(spacing: 6) {
                            Image(systemName: palette.isDark ? "sun.max.fill" : "star.fill")
                                .font(.system(size: 13, weight: .semibold))
                                .foregroundColor(.white)
                            Text(palette.isDark ? "Switch to Light" : "Switch to Dark")
                                .font(.system(size: 13, weight: .semibold))
                                .foregroundColor(.white)
                        }
                    }
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier("theme-toggle-btn")
                }

                // Live Status Banner
                HStack(alignment: .center, spacing: 10) {
                    Circle()
                        .fill(palette.emerald)
                        .frame(width: 8, height: 8)
                    Text(model.statusBanner)
                        .font(.callout)
                        .foregroundColor(.primary)
                    Spacer()
                    Text("EVENTS: \(model.interactionCount)")
                        .font(.system(size: 11, weight: .semibold, design: .monospaced))
                        .foregroundColor(palette.emerald)
                }
                .padding(EdgeInsets(top: 10, leading: 14, bottom: 10, trailing: 14))
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))

                // Interactive Reactive Controls Card (.regularMaterial, blur OFF by default)
                VStack(alignment: .leading, spacing: 16) {
                    HStack(alignment: .center, spacing: 8) {
                        Image(systemName: "sparkles")
                            .font(.system(size: 15, weight: .semibold))
                            .foregroundColor(palette.amber)
                        Text("Interactive @Observable & @State Controls")
                            .font(.headline)
                            .foregroundColor(.primary)
                        Spacer()
                        Text("local @State: \(localClicks)")
                            .font(.system(size: 11, weight: .medium, design: .monospaced))
                            .foregroundColor(.secondary)
                    }

                    // Row 1: Counter
                    HStack(alignment: .center, spacing: 14) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("AttributeGraph Counter")
                                .font(.subheadline)
                                .foregroundColor(.secondary)
                            Text("\(model.count)")
                                .font(.system(size: 28, weight: .bold, design: .monospaced))
                                .foregroundColor(.primary)
                        }

                        Spacer()

                        HStack(spacing: 8) {
                            Button("-1") {
                                model.decrement()
                                localClicks += 1
                            }
                            .buttonStyle(.bordered)
                            .accessibilityIdentifier("dec-btn")

                            Button("Increment +1") {
                                model.increment()
                                localClicks += 1
                            }
                            .buttonStyle(.borderedProminent)
                            .accessibilityIdentifier("inc-btn")
                        }
                    }

                    Divider()

                    // Row 2: Interactive Slider + Toggle
                    HStack(alignment: .center, spacing: 18) {
                        // Stepped Slider
                        VStack(alignment: .leading, spacing: 6) {
                            HStack {
                                Text("Render Scale Level")
                                    .font(.callout)
                                    .foregroundColor(.primary)
                                Spacer()
                                Text("\(model.sliderLevel)%")
                                    .font(.system(size: 12, weight: .semibold, design: .monospaced))
                                    .foregroundColor(palette.indigo)
                            }
                            .frame(width: 268)
                            HStack(spacing: 8) {
                                Button("-") {
                                    model.stepSlider(-15)
                                    localClicks += 1
                                }
                                .buttonStyle(.bordered)
                                .accessibilityIdentifier("slider-minus-btn")

                                ZStack(alignment: .leading) {
                                    Capsule()
                                        .fill(palette.hairline)
                                        .frame(width: 192, height: 8)
                                    Capsule()
                                        .fill(palette.indigo)
                                        .frame(width: max(18, CGFloat(model.sliderLevel) * 1.92), height: 8)
                                }
                                .frame(width: 192, height: 12)

                                Button("+") {
                                    model.stepSlider(15)
                                    localClicks += 1
                                }
                                .buttonStyle(.bordered)
                                .accessibilityIdentifier("slider-plus-btn")
                            }
                        }
                        .frame(width: 280, alignment: .leading)

                        Spacer()

                        // Interactive Toggle
                        VStack(alignment: .leading, spacing: 6) {
                            Text("Crisp Hairlines")
                                .font(.callout)
                                .foregroundColor(.primary)
                            Button(action: {
                                model.toggleOption()
                                localClicks += 1
                            }) {
                                HStack(spacing: 8) {
                                    ZStack(alignment: model.highContrastBorders ? .trailing : .leading) {
                                        Capsule()
                                            .fill(model.highContrastBorders ? palette.emerald : palette.hairline)
                                            .frame(width: 42, height: 22)
                                        Circle()
                                            .fill(Color.white)
                                            .frame(width: 16, height: 16)
                                            .padding(3)
                                    }
                                    Text(model.highContrastBorders ? "Enabled" : "Muted")
                                        .font(.system(size: 12, weight: .semibold))
                                        .foregroundColor(.primary)
                                }
                            }
                            .buttonStyle(.plain)
                            .accessibilityIdentifier("crisp-toggle-btn")
                        }
                    }
                }
                .padding(18)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 14))

                // 4 Lively Semantic Accent Cards (Emerald, Amber, Indigo, Coral)
                HStack(alignment: .top, spacing: 10) {
                    accentCard(
                        title: "AttributeGraph",
                        metric: "840 syms",
                        caption: "Incremental DAG",
                        accent: palette.emerald,
                        icon: "eden.leaf"
                    )
                    accentCard(
                        title: "Combine",
                        metric: "2087 syms",
                        caption: "100% Tier-1 ABI",
                        accent: palette.amber,
                        icon: "sparkles"
                    )
                    accentCard(
                        title: "Observation",
                        metric: "51 syms",
                        caption: "100% Tier-1 ABI",
                        accent: palette.indigo,
                        icon: "checkmark.circle.fill"
                    )
                    accentCard(
                        title: "SwiftUI",
                        metric: "1583 syms",
                        caption: "2x CoreText",
                        accent: palette.coral,
                        icon: "star.fill"
                    )
                }

                // Typography Hierarchy Strip
                HStack(alignment: .center, spacing: 14) {
                    Text("Typography:")
                        .font(.caption)
                        .foregroundColor(.secondary)
                    Text("Headline")
                        .font(.headline)
                        .foregroundColor(.primary)
                    Text("Body Text")
                        .font(.body)
                        .foregroundColor(.primary)
                    Text("Caption")
                        .font(.caption)
                        .foregroundColor(.secondary)
                    Spacer()
                    Text("0x7F00_MONOSPACE")
                        .font(.system(size: 11, weight: .medium, design: .monospaced))
                        .foregroundColor(palette.amber)
                }
                .padding(EdgeInsets(top: 9, leading: 14, bottom: 9, trailing: 14))
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 10))
            }
            .padding(22)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
            .background(palette.canvasBg)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(palette.canvasBg)
    }

    private func accentCard(title: String, metric: String, caption: String, accent: Color, icon: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 6) {
                ZStack {
                    RoundedRectangle(cornerRadius: 6)
                        .fill(accent.opacity(palette.isDark ? 0.24 : 0.15))
                        .frame(width: 24, height: 24)
                    Image(systemName: icon)
                        .font(.system(size: 12, weight: .semibold))
                        .foregroundColor(accent)
                }
                Text(title)
                    .font(.system(size: 12, weight: .semibold))
                    .foregroundColor(.primary)
            }
            Text(metric)
                .font(.system(size: 15, weight: .bold, design: .monospaced))
                .foregroundColor(accent)
            Text(caption)
                .font(.system(size: 10, weight: .regular))
                .foregroundColor(.secondary)
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 11))
    }
}

// MARK: - Self-Test Mode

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
    let model = HarmonyShowcaseModel()
    let hv = NSHostingView(rootView: HarmonyShowcaseView(model: model))
    hv.frame = NSRect(x: 0, y: 0, width: 880, height: 620)
    hv.layoutSubtreeIfNeeded()

    let texts0 = hv.renderedTexts()
    check("initial_render",
          texts0.contains("Harmony") && texts0.contains("3") && texts0.contains("65%"),
          "texts=\(texts0.count)")

    let incOk = hv.performButtonAction(identifier: "inc-btn")
    let sliderOk = hv.performButtonAction(identifier: "slider-plus-btn")
    let toggleOk = hv.performButtonAction(identifier: "crisp-toggle-btn")
    let themeOk = hv.performButtonAction(identifier: "theme-toggle-btn")
    let texts1 = hv.renderedTexts()

    check("interactive_controls",
          incOk && sliderOk && toggleOk && themeOk &&
          model.count == 4 && model.sliderLevel == 80 &&
          model.highContrastBorders == false && model.isDarkMode == true &&
          texts1.contains("4") && texts1.contains("80%"),
          "count=\(model.count) slider=\(model.sliderLevel) dark=\(model.isDarkMode)")

    check("blur_default_off",
          HarmonyBridge.isBackdropBlurEnabled() == false,
          "blur=\(HarmonyBridge.isBackdropBlurEnabled())")

    print("FAILS=\(failCount)")
    print("SUI4_SELF_TEST_DONE")
    fflush(nil)
    return failCount == 0 ? 0 : 1
}

// MARK: - Live GUI Delegate

private final class ShowcaseDelegate: NSObject, NSApplicationDelegate {
    let model = HarmonyShowcaseModel()
    var window: NSWindow?
    var hostingView: NSHostingView<HarmonyShowcaseView>?
    let initialAppearance: String

    init(initialAppearance: String) {
        self.initialAppearance = initialAppearance
        super.init()
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        _ = notification
        HarmonyBridge.bootstrap()

        let startDark = (initialAppearance == "dark")
        model.isDarkMode = startDark

        let hv = NSHostingView(rootView: HarmonyShowcaseView(model: model))
        let style: NSWindow.StyleMask = [.titled, .closable, .miniaturizable, .resizable]
        let rect = NSRect(x: 200, y: 90, width: 880, height: 620)
        let win = NSWindow(contentRect: rect, styleMask: style, backing: .buffered, defer: false)
        win.title = "Harmony SwiftUI Showcase"
        win.appearance = NSAppearance(named: startDark ? .darkAqua : .aqua)

        model.onToggleAppearance = { [weak win, weak hv] dark in
            guard let win, let hv else { return }
            win.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
            hv.refreshAppearanceFromSystem()
            win.displayIfNeeded()
        }

        win.contentView = hv
        hv.frame = NSRect(origin: .zero, size: rect.size)
        hv.refreshAppearanceFromSystem()
        hv.layoutSubtreeIfNeeded()
        win.center()

        self.window = win
        self.hostingView = hv

        win.makeKeyAndOrderFront(nil)
        win.displayIfNeeded()
        NSApp.activate(ignoringOtherApps: true)

        let wf = win.frame
        let cf = win.contentRect(forFrameRect: wf)
        let sf = win.screen?.frame ?? NSScreen.main?.frame ?? NSRect(x: 0, y: 0, width: 1280, height: 800)
        let stats = hv.attributeGraphStats
        print("SUI4_READY win=(\(Int(wf.origin.x)),\(Int(wf.origin.y)),\(Int(wf.size.width)),\(Int(wf.size.height))) content=(\(Int(cf.origin.x)),\(Int(cf.origin.y)),\(Int(cf.size.width)),\(Int(cf.size.height))) screen=(\(Int(sf.size.width)),\(Int(sf.size.height))) scale=\(win.backingScaleFactor) mode=\(startDark ? "dark" : "light") bodyEvals=\(stats.bodyEvaluations)")
        fflush(nil)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}

@main
struct HBP8SwiftUIVisualEntry {
    static func main() {
        let args = ProcessInfo.processInfo.arguments
        if args.contains("--self-test") {
            exit(runSelfTest())
        }

        var mode = "light"
        if let idx = args.firstIndex(of: "--appearance"), idx + 1 < args.count {
            mode = args[idx + 1]
        }

        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        let delegate = ShowcaseDelegate(initialAppearance: mode)
        app.delegate = delegate
        withExtendedLifetime(delegate) {
            app.run()
        }
    }
}
