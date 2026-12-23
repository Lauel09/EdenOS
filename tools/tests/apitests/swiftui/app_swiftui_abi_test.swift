// SPDX-License-Identifier: MPL-2.0
// app_swiftui_abi_test.swift — macOS-clean differential parity test for
// APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1: verifies SwiftUI ABI types, protocols,
// conformances, EnvironmentValues, State/Binding, ViewModifier/ModifiedContent,
// and core views compile and execute identically on host macOS SwiftUI and
// EdenOS SwiftUI/SwiftUICore.

import Dispatch
import Foundation
import CoreGraphics
import SwiftUI

private var totalChecks = 0
private var totalFails = 0

private func check(_ name: String, _ condition: Bool) {
    totalChecks += 1
    if condition {
        print("CHECK \(name): PASS")
    } else {
        totalFails += 1
        print("CHECK \(name): FAIL")
    }
}

private struct CustomCountKey: EnvironmentKey {
    static let defaultValue: Int = 17
}

extension EnvironmentValues {
    var customCount: Int {
        get { self[CustomCountKey.self] }
        set { self[CustomCountKey.self] = newValue }
    }
}

private struct SampleModifier: ViewModifier {
    func body(content: Content) -> some View {
        content
            .padding(.all, 8)
    }
}

private struct SampleContentView: View {
    let flag: Bool
    let items: [Int]

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .center, spacing: 4) {
                Text("EdenOS")
                    .font(.caption)
                    .foregroundColor(.red)
                Spacer(minLength: 4)
                Divider()
            }
            if flag {
                Text("Active")
            } else {
                EmptyView()
            }
            Group {
                ForEach(items, id: \.self) { n in
                    Text("Row \(n)")
                }
            }
            ZStack(alignment: .top) {
                Color.blue.opacity(0.5)
                RoundedRectangle(cornerRadius: 8, style: .continuous)
            }
            AnyView(Text("Erased"))
        }
        .modifier(SampleModifier())
    }
}

private func isViewType<V: View>(_ _: V.Type) -> Bool { true }
private func isShapeStyleType<S: ShapeStyle>(_ _: S.Type) -> Bool { true }

@main
struct AppSwiftUIABITest {
    static func main() {
        // 1. Edge & EdgeInsets
        let allEdges = Edge.Set.all
        check("edge_set_all", allEdges.contains(.top) && allEdges.contains(.leading) && allEdges.contains(.bottom) && allEdges.contains(.trailing))
        let horizEdges = Edge.Set.horizontal
        check("edge_set_horizontal", horizEdges.contains(.leading) && horizEdges.contains(.trailing) && !horizEdges.contains(.top))
        let insets = EdgeInsets(top: 4, leading: 8, bottom: 12, trailing: 16)
        check("edge_insets_fields", insets.top == 4 && insets.leading == 8 && insets.bottom == 12 && insets.trailing == 16)
        check("edge_insets_default_zero", EdgeInsets() == EdgeInsets(top: 0, leading: 0, bottom: 0, trailing: 0))

        // 2. Axis & Alignment
        check("axis_set", Axis.Set.horizontal.contains(.horizontal) && !Axis.Set.horizontal.contains(.vertical))
        check("alignment_vertical_center", VerticalAlignment.center == .center && VerticalAlignment.top != .bottom)
        check("alignment_horizontal_leading", HorizontalAlignment.leading == .leading && HorizontalAlignment.leading != .trailing)
        check("alignment_composite", Alignment(horizontal: .leading, vertical: .top) == .topLeading && Alignment.center != .top)

        // 3. UnitPoint, Angle, ProposedViewSize
        let pt = UnitPoint(x: 0.25, y: 0.75)
        check("unit_point", pt.x == 0.25 && pt.y == 0.75 && UnitPoint.center == UnitPoint(x: 0.5, y: 0.5))
        let a90 = Angle.degrees(90)
        let a180 = Angle.radians(.pi)
        check("angle_compare", a90 < a180 && Swift.abs(a180.degrees - 180.0) < 1e-6)
        let sz = ProposedViewSize.unspecified.replacingUnspecifiedDimensions(by: CGSize(width: 40, height: 20))
        check("proposed_view_size", sz.width == 40 && sz.height == 20 && ProposedViewSize.zero.width == 0)

        // 4. ColorScheme, ControlSize, RoundedCornerStyle
        check("color_scheme_cases", ColorScheme.light != ColorScheme.dark)
        check("control_size_cases", ControlSize.mini != ControlSize.large && ControlSize.small != ControlSize.regular)
        check("rounded_corner_style", RoundedCornerStyle.continuous != RoundedCornerStyle.circular)

        // 5. EnvironmentValues & EnvironmentKey
        var env = EnvironmentValues()
        check("env_font_default_nil", env.font == nil)
        env.font = .caption
        check("env_font_set_caption", env.font == .caption)
        check("env_custom_key_default", env.customCount == 17)
        env.customCount = 99
        check("env_custom_key_override", env.customCount == 99)
        check("env_is_enabled_default", env.isEnabled == true)
        env.isEnabled = false
        check("env_is_enabled_override", env.isEnabled == false)
        env.controlSize = .small
        check("env_control_size", env.controlSize == .small)
        env.colorScheme = .dark
        check("env_color_scheme", env.colorScheme == .dark)

        // 6. Binding & State
        var backing = 10
        let binding = Binding<Int>(get: { backing }, set: { backing = $0 })
        binding.wrappedValue = 25
        check("binding_get_set", backing == 25 && binding.wrappedValue == 25)
        check("binding_constant", Binding.constant(42).wrappedValue == 42)
        let state = State(initialValue: 7)
        check("state_initial_value", state.wrappedValue == 7)

        // 7. View, ViewModifier, ModifiedContent, Optional: View, Group: View, Color: ShapeStyle
        let sample = SampleContentView(flag: true, items: [1, 2, 3])
        _ = sample
        check("view_conformance_sample", isViewType(SampleContentView.self))
        check("view_conformance_modified_content", isViewType(ModifiedContent<Text, SampleModifier>.self))
        check("view_conformance_optional", isViewType(Optional<Text>.self))
        check("view_conformance_group", isViewType(Group<Text>.self))
        check("view_conformance_vstack", isViewType(VStack<Text>.self))
        check("view_conformance_anyview", isViewType(AnyView.self))
        check("view_conformance_emptyview", isViewType(EmptyView.self))
        check("view_conformance_rounded_rect", isViewType(RoundedRectangle.self))
        check("color_shape_style", isShapeStyleType(Color.self))

        // 8. Transactions & Animations
        let animVal = withAnimation(.easeInOut(duration: 0.1)) { 2 + 2 }
        let txVal = withTransaction(Transaction(animation: .linear(duration: 0.1))) { 3 + 4 }
        check("transactions_animations", animVal == 4 && txVal == 7)

        // 9. DispatchTime.distance(to:) & advanced(by:) parity
        let dt0 = DispatchTime(uptimeNanoseconds: 1_000_000_000)
        let dt1 = DispatchTime(uptimeNanoseconds: 1_500_000_000)
        if case .nanoseconds(let ns) = dt0.distance(to: dt1) {
            check("dispatch_time_distance_forward", Swift.abs(ns - 500_000_000) <= 1_000)
        } else {
            check("dispatch_time_distance_forward", false)
        }
        if case .nanoseconds(let ns) = dt1.distance(to: dt0) {
            check("dispatch_time_distance_backward", Swift.abs(ns + 500_000_000) <= 1_000)
        } else {
            check("dispatch_time_distance_backward", false)
        }
        check("dispatch_time_distance_equal", dt0.distance(to: dt0) == .nanoseconds(0))

        let dtNow = DispatchTime.now()
        let dtPlus = dtNow + .milliseconds(250)
        let dtMinus = dtNow - .milliseconds(250)
        if case .nanoseconds(let ns) = dtNow.distance(to: dtPlus) {
            check("dispatch_time_distance_now_plus", Swift.abs(ns - 250_000_000) <= 1_000)
        } else {
            check("dispatch_time_distance_now_plus", false)
        }
        if case .nanoseconds(let ns) = dtNow.distance(to: dtMinus) {
            check("dispatch_time_distance_now_minus", Swift.abs(ns + 250_000_000) <= 1_000)
        } else {
            check("dispatch_time_distance_now_minus", false)
        }

        let dtFuture = DispatchTime.distantFuture
        check("dispatch_time_distance_to_distant_future", dt0.distance(to: dtFuture) == .never)
        check("dispatch_time_distance_from_distant_future", dtFuture.distance(to: dt0) == .never)
        check("dispatch_time_distance_distant_future_self", dtFuture.distance(to: dtFuture) == .nanoseconds(0))

        let dtZero = DispatchTime(uptimeNanoseconds: 0)
        let dtOverflow = DispatchTime(uptimeNanoseconds: UInt64(Int.max) + 1_000)
        check("dispatch_time_distance_overflow_pos", dtZero.distance(to: dtOverflow) == .never)
        check("dispatch_time_distance_overflow_neg", dtOverflow.distance(to: dtZero) == .never)

        let dtAdv = dt0.advanced(by: .milliseconds(250))
        if case .nanoseconds(let ns) = dt0.distance(to: dtAdv) {
            check("dispatch_time_advanced_by", Swift.abs(ns - 250_000_000) <= 1_000)
        } else {
            check("dispatch_time_advanced_by", false)
        }
        check("dispatch_time_advanced_never", dt0.advanced(by: .never) == dtFuture)

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-SWIFTUI-ABI-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
