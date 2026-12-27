// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// app_swiftui_frozen_abi_test.swift
// Built against Apple's macOS SDK and executed against EdenOS SwiftUI + SwiftUICore
// to verify @frozen value-type layout and calling-convention ABI parity.

import Foundation
import SwiftUI

private var passed = 0
private var failed = 0

private func check(_ cond: Bool, _ name: String) {
    if cond {
        passed += 1
        print("PASS: \(name)")
    } else {
        failed += 1
        print("FAIL: \(name)")
    }
}

private enum TestOption: Int, RawRepresentable {
    case alpha = 1
    case beta = 2
}

private enum TestStringOption: String, RawRepresentable {
    case light = "light"
    case dark = "dark"
}

private struct SampleView: View {
    @AppStorage("abi_test_bool") var flag: Bool = true
    @AppStorage("abi_test_int") var count: Int = 42
    @AppStorage("abi_test_double") var ratio: Double = 2.5
    @AppStorage("abi_test_string") var label: String = "hello"
    @AppStorage("abi_test_opt_str") var optLabel: String?
    @AppStorage("abi_test_raw_int") var optEnum: TestOption = .alpha
    @AppStorage("abi_test_raw_str") var strEnum: TestStringOption = .light
    @State var localCount: Int = 7
    @FocusState var isFocused: Bool
    @AccessibilityFocusState var isAXFocused: Bool
    @Namespace var ns

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .center, spacing: 4) {
                Text(verbatim: label)
                    .font(.system(size: 13, weight: .semibold))
                    .foregroundColor(.accentColor)
                Spacer(minLength: 10)
                Image(systemName: "doc.text")
                    .resizable()
            }
            ZStack(alignment: .topLeading) {
                RoundedRectangle(cornerRadius: 8)
                Capsule()
                Color.blue
            }
        }
        .padding(EdgeInsets(top: 1, leading: 2, bottom: 3, trailing: 4))
    }
}

@main
struct SwiftUIFrozenABITest {
    static func main() {
        let suiteName = "org.edenos.swiftui.frozen.abi.test"
        let defaults = UserDefaults(suiteName: suiteName) ?? .standard
        defaults.removePersistentDomain(forName: suiteName)

        // 1. AppStorage layout + all major overloads (Apple SDK caller -> EdenOS SwiftUI)
        let sBool = AppStorage(wrappedValue: true, "k_bool", store: defaults)
        check(MemoryLayout<AppStorage<Bool>>.size == 8, "AppStorage<Bool> size == 8 (got \(MemoryLayout<AppStorage<Bool>>.size))")
        check(sBool.wrappedValue == true, "AppStorage<Bool> default read")
        sBool.wrappedValue = false
        check(sBool.wrappedValue == false, "AppStorage<Bool> write/read")
        check(defaults.bool(forKey: "k_bool") == false, "AppStorage<Bool> persisted to UserDefaults")

        let sInt = AppStorage(wrappedValue: 42, "k_int", store: defaults)
        check(sInt.wrappedValue == 42, "AppStorage<Int> default read")
        sInt.wrappedValue = 99
        check(sInt.wrappedValue == 99, "AppStorage<Int> write/read")
        let intBinding: Binding<Int> = sInt.projectedValue
        check(intBinding.wrappedValue == 99, "AppStorage<Int> projectedValue read")
        intBinding.wrappedValue = 123
        check(sInt.wrappedValue == 123, "AppStorage<Int> projectedValue write")

        let sDouble = AppStorage(wrappedValue: 3.25, "k_double", store: defaults)
        check(sDouble.wrappedValue == 3.25, "AppStorage<Double> default read")
        sDouble.wrappedValue = 6.5
        check(sDouble.wrappedValue == 6.5, "AppStorage<Double> write/read")

        let sString = AppStorage(wrappedValue: "eden", "k_string", store: defaults)
        check(sString.wrappedValue == "eden", "AppStorage<String> default read")
        sString.wrappedValue = "coteditor"
        check(sString.wrappedValue == "coteditor", "AppStorage<String> write/read")

        let sOptStr = AppStorage<String?>("k_opt_str", store: defaults)
        check(sOptStr.wrappedValue == nil, "AppStorage<String?> nil default")
        sOptStr.wrappedValue = "set"
        check(sOptStr.wrappedValue == "set", "AppStorage<String?> write/read")

        let sRawInt = AppStorage(wrappedValue: TestOption.alpha, "k_raw_int", store: defaults)
        check(sRawInt.wrappedValue == .alpha, "AppStorage<RawRepresentable Int> default")
        sRawInt.wrappedValue = .beta
        check(sRawInt.wrappedValue == .beta, "AppStorage<RawRepresentable Int> write/read")

        let sRawStr = AppStorage(wrappedValue: TestStringOption.light, "k_raw_str", store: defaults)
        check(sRawStr.wrappedValue == .light, "AppStorage<RawRepresentable String> default")
        sRawStr.wrappedValue = .dark
        check(sRawStr.wrappedValue == .dark, "AppStorage<RawRepresentable String> write/read")

        // 2. State + Binding + Transaction @frozen layout
        let st = State(initialValue: 17)
        check(st.wrappedValue == 17, "State<Int> initialValue read")
        var backing = 10
        let b = Binding<Int>(get: { backing }, set: { backing = $0 })
        check(b.wrappedValue == 10, "Binding<Int> get")
        b.wrappedValue = 25
        check(backing == 25, "Binding<Int> set")
        check(MemoryLayout<Transaction>.size == 8, "Transaction size == 8 (got \(MemoryLayout<Transaction>.size))")
        let tx = Transaction(animation: .easeInOut)
        check(tx.animation != nil, "Transaction(animation:) non-nil")

        // 3. Single-pointer boxed @frozen value types
        check(MemoryLayout<Color>.size == 8, "Color size == 8 (got \(MemoryLayout<Color>.size))")
        check(MemoryLayout<Font>.size == 8, "Font size == 8 (got \(MemoryLayout<Font>.size))")
        check(MemoryLayout<Font.Weight>.size == 8, "Font.Weight size == 8 (got \(MemoryLayout<Font.Weight>.size))")
        check(MemoryLayout<Image>.size == 8, "Image size == 8 (got \(MemoryLayout<Image>.size))")
        check(MemoryLayout<Animation>.size == 8, "Animation size == 8 (got \(MemoryLayout<Animation>.size))")
        check(MemoryLayout<AnyView>.size == 8, "AnyView size == 8 (got \(MemoryLayout<AnyView>.size))")
        check(MemoryLayout<Namespace>.size == 8, "Namespace size == 8 (got \(MemoryLayout<Namespace>.size))")
        check(MemoryLayout<Namespace.ID>.size == 8, "Namespace.ID size == 8 (got \(MemoryLayout<Namespace.ID>.size))")

        // 4. Construct a view containing @AppStorage, @State, @FocusState, @AccessibilityFocusState, @Namespace,
        //    VStack, HStack, ZStack, Text, Image, Spacer, RoundedRectangle, Capsule, Color, EdgeInsets
        let v = SampleView()
        let erased = AnyView(v.body)
        _ = erased
        check(v.flag == true && v.count == 42 && v.label == "hello", "SampleView @AppStorage defaults")
        check(v.localCount == 7, "SampleView @State default")

        // 5. Geometry & Path @frozen structs
        let rr = RoundedRectangle(cornerRadius: 12, style: .continuous)
        check(rr.cornerSize.width == 12 && rr.cornerSize.height == 12, "RoundedRectangle cornerSize")
        let cap = Capsule(style: .continuous)
        check(cap.style == .continuous, "Capsule style")
        var p = Path(CGRect(x: 0, y: 0, width: 50, height: 30))
        check(!p.isEmpty, "Path(CGRect) non-empty")
        p = Path()
        check(p.isEmpty, "Path() empty")

        let sp = Spacer(minLength: 14)
        check(sp.minLength == 14, "Spacer minLength")

        let t1 = Text(verbatim: "CotEditor")
        let t2 = Text(verbatim: "CotEditor")
        check(t1 == t2, "Text Equatable")

        defaults.removePersistentDomain(forName: suiteName)
        print("SUMMARY: \(passed) passed, \(failed) failed")
        exit(failed == 0 ? 0 : 1)
    }
}
