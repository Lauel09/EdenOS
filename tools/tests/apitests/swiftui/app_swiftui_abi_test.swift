// SPDX-License-Identifier: MPL-2.0
// app_swiftui_abi_test.swift — macOS-clean differential parity test for
// APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1: verifies SwiftUI ABI types, protocols,
// conformances, EnvironmentValues, State/Binding, ViewModifier/ModifiedContent,
// and core views compile and execute identically on host macOS SwiftUI and
// EdenOS SwiftUI/SwiftUICore.

import Darwin
import Dispatch
import Foundation
import Combine
import CoreGraphics
import AppKit
import UniformTypeIdentifiers
import CoreTransferable
import DeveloperToolsSupport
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
private func isIdentifiableType<I: Identifiable>(_ _: I.Type) -> Bool { true }
private func isRandomAccessCollectionType<C: RandomAccessCollection>(_ _: C.Type) -> Bool { true }

private enum StorageTheme: String, Equatable {
    case light
    case dark
}

private enum StoragePriority: Int, Equatable {
    case low = 1
    case high = 9
}

private struct BindingRecord: Identifiable, Equatable {
    var id: Int
    var title: String
}

private enum TestFocusField: Hashable {
    case editor
    case search
}

private func isNSViewRepresentableType<R: NSViewRepresentable>(_ _: R.Type) -> Bool { true }
private func isNSViewControllerRepresentableType<R: NSViewControllerRepresentable>(_ _: R.Type) -> Bool { true }
private func isViewModifierType<M: ViewModifier>(_ _: M.Type) -> Bool { true }

private final class RepCoordinator {
    let tag: String
    var dismantled = false
    init(tag: String) { self.tag = tag }
}

private struct DefaultNSViewRep: NSViewRepresentable {
    func makeNSView(context: Context) -> NSView { NSView() }
    func updateNSView(_ nsView: NSView, context: Context) {}
}

private struct CustomNSViewRep: NSViewRepresentable {
    func makeCoordinator() -> RepCoordinator { RepCoordinator(tag: "view-coord") }
    func makeNSView(context: Context) -> NSView {
        _ = context.coordinator.tag
        _ = context.environment.colorScheme
        return NSView()
    }
    func updateNSView(_ nsView: NSView, context: Context) {}
    func sizeThatFits(_ proposal: ProposedViewSize, nsView: NSView, context: Context) -> CGSize? {
        CGSize(width: proposal.width ?? 100, height: proposal.height ?? 50)
    }
    static func dismantleNSView(_ nsView: NSView, coordinator: RepCoordinator) {
        _ = nsView
        coordinator.dismantled = true
    }
}

private struct DefaultNSVCRep: NSViewControllerRepresentable {
    func makeNSViewController(context: Context) -> NSViewController { NSViewController() }
    func updateNSViewController(_ nsViewController: NSViewController, context: Context) {}
}

private struct CustomNSVCRep: NSViewControllerRepresentable {
    func makeCoordinator() -> RepCoordinator { RepCoordinator(tag: "vc-coord") }
    func makeNSViewController(context: Context) -> NSViewController {
        _ = context.coordinator.tag
        _ = context.environment.colorScheme
        return NSViewController()
    }
    func updateNSViewController(_ nsViewController: NSViewController, context: Context) {}
    func sizeThatFits(_ proposal: ProposedViewSize, nsViewController: NSViewController, context: Context) -> CGSize? {
        CGSize(width: proposal.width ?? 200, height: proposal.height ?? 120)
    }
    static func dismantleNSViewController(_ nsViewController: NSViewController, coordinator: RepCoordinator) {
        _ = nsViewController
        coordinator.dismantled = true
    }
}

private func isAnimatableType<A: Animatable>(_ _: A.Type) -> Bool { true }
private func isShapeType<S: Shape>(_ _: S.Type) -> Bool { true }
private func acceptShapeStyle<S: ShapeStyle>(_ _: S) -> Bool { true }

private struct DefaultAnimatableItem: Animatable {}

private struct DoubleAnimatableItem: Animatable {
    var progress: Double
    var animatableData: Double {
        get { progress }
        set { progress = newValue }
    }
}

private struct CGFloatAnimatableItem: Animatable {
    var offset: CGFloat
    var animatableData: CGFloat {
        get { offset }
        set { offset = newValue }
    }
}

private struct CustomTriangleShape: Shape {
    func path(in rect: CGRect) -> Path {
        Path { p in
            p.move(to: CGPoint(x: rect.midX, y: rect.minY))
            p.addLine(to: CGPoint(x: rect.maxX, y: rect.maxY))
            p.addLine(to: CGPoint(x: rect.minX, y: rect.maxY))
            p.closeSubpath()
        }
    }
}

private struct CustomStrokeShape: Shape {
    static var role: ShapeRole { .stroke }
    var layoutDirectionBehavior: LayoutDirectionBehavior { .fixed }
    func path(in rect: CGRect) -> Path { Path(rect) }
}

private func isLayoutType<L: Layout>(_ _: L.Type) -> Bool { true }
private func isEquatableType<E: Equatable>(_ _: E.Type) -> Bool { true }

private struct SimpleBoxLayout: Layout {
    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        var maxW: CGFloat = 0
        var totalH: CGFloat = 0
        for subview in subviews {
            let sz = subview.sizeThatFits(proposal)
            maxW = max(maxW, sz.width)
            totalH += sz.height
        }
        return CGSize(width: maxW, height: totalH)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for i in subviews.indices {
            let sub = subviews[i]
            let sz = sub.sizeThatFits(proposal)
            sub.place(at: CGPoint(x: bounds.minX, y: y), anchor: .topLeading, proposal: proposal)
            if i + 1 < subviews.count {
                y += sz.height + sub.spacing.distance(to: subviews[i + 1].spacing, along: .vertical)
            } else {
                y += sz.height
            }
        }
    }
}

private struct CustomCacheLayout: Layout {
    struct Cache {
        var subviewCount: Int
    }

    static var layoutProperties: LayoutProperties {
        var props = LayoutProperties()
        props.stackOrientation = .horizontal
        return props
    }

    func makeCache(subviews: Subviews) -> Cache {
        Cache(subviewCount: subviews.count)
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout Cache) -> CGSize {
        _ = cache.subviewCount
        return proposal.replacingUnspecifiedDimensions()
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout Cache) {
        _ = (bounds, proposal, subviews, cache)
    }
}

private func isDisclosureGroupStyleType<S: DisclosureGroupStyle>(_ _: S.Type) -> Bool { true }
private func isLabeledContentStyleType<S: LabeledContentStyle>(_ _: S.Type) -> Bool { true }

private struct CustomDisclosureStyle: DisclosureGroupStyle {
    func makeBody(configuration: Configuration) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            configuration.label
            if configuration.isExpanded {
                configuration.content
            }
        }
    }
}

private struct CustomLabeledStyle: LabeledContentStyle {
    func makeBody(configuration: Configuration) -> some View {
        HStack(alignment: .center, spacing: 6) {
            configuration.label
            Spacer()
            configuration.content
        }
    }
}

private func isPrimitiveButtonStyleType<S: PrimitiveButtonStyle>(_ _: S.Type) -> Bool { true }
private func isGestureType<G: Gesture>(_ _: G.Type) -> Bool { true }
private func isCoordinateSpaceProtocolType<C: CoordinateSpaceProtocol>(_ _: C.Type) -> Bool { true }

private struct CustomPrimitiveButtonStyle: PrimitiveButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .onTapGesture {
                configuration.trigger()
            }
    }
}

private struct TableSampleItem: Identifiable, Hashable, Comparable {
    let id: Int
    let name: String
    let size: Int
    static func < (lhs: TableSampleItem, rhs: TableSampleItem) -> Bool {
        lhs.size < rhs.size
    }
}

private struct TestIntParseStrategy: ParseStrategy {
    func parse(_ value: String) throws -> Int {
        Int(value) ?? 0
    }
}

private struct TestIntFormatStyle: ParseableFormatStyle {
    var parseStrategy: TestIntParseStrategy { TestIntParseStrategy() }
    func format(_ value: Int) -> String { "\(value)" }
}

private struct TestDoubleParseStrategy: ParseStrategy {
    func parse(_ value: String) throws -> Double {
        Double(value) ?? 0.0
    }
}

private struct TestDoubleFormatStyle: ParseableFormatStyle {
    var parseStrategy: TestDoubleParseStrategy { TestDoubleParseStrategy() }
    func format(_ value: Double) -> String { "\(value)" }
}

private func isListStyleType<S: ListStyle>(_ _: S.Type) -> Bool { true }
private func isTextFieldStyleType<S: TextFieldStyle>(_ _: S.Type) -> Bool { true }
private func isTableStyleType<S: TableStyle>(_ _: S.Type) -> Bool { true }
private func isTableRowContentType<R: TableRowContent>(_ _: R.Type) -> Bool { true }
private func isDynamicTableRowContentType<R: DynamicTableRowContent>(_ _: R.Type) -> Bool { true }
private func isTableColumnContentType<C: TableColumnContent>(_ _: C.Type) -> Bool { true }
private func isPickerStyleType<S: PickerStyle>(_ _: S.Type) -> Bool { true }
private func isToggleStyleType<S: ToggleStyle>(_ _: S.Type) -> Bool { true }
private func isLabelStyleType<S: LabelStyle>(_ _: S.Type) -> Bool { true }
private func isMenuStyleType<S: MenuStyle>(_ _: S.Type) -> Bool { true }
private func isTextSelectabilityType<S: TextSelectability>(_ _: S.Type) -> Bool { true }
private func isTabViewStyleType<S: TabViewStyle>(_ _: S.Type) -> Bool { true }
private func isTransitionType<T: Transition>(_ _: T.Type) -> Bool { true }

private struct SampleLocalizedError: LocalizedError {
    var errorDescription: String? { "Sample error" }
}

private final class SampleObservableModel: Observable {
    var label: String = "Initial"
}

private struct SampleOutlineNode: Identifiable {
    let id: Int
    let title: String
    var children: [SampleOutlineNode]?
}

private struct SampleTextDocument: FileDocument {
    static var readableContentTypes: [UTType] { [.plainText] }
    var text: String

    init(text: String = "") {
        self.text = text
    }

    init(configuration: ReadConfiguration) throws {
        if let data = configuration.file.regularFileContents,
           let str = String(data: data, encoding: .utf8) {
            self.text = str
        } else {
            self.text = ""
        }
    }

    func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper {
        _ = configuration
        return FileWrapper(regularFileWithContents: Data(text.utf8))
    }
}

private func isFormStyleType<S: FormStyle>(_ _: S.Type) -> Bool { true }
private func isTimelineScheduleType<S: TimelineSchedule>(_ _: S.Type) -> Bool { true }
private func isFileDocumentType<D: FileDocument>(_ _: D.Type) -> Bool { true }

private struct SampleTransferItem: Identifiable, Transferable, Sendable {
    let id: Int
    let title: String
    static var transferRepresentation: some TransferRepresentation {
        ProxyRepresentation(exporting: \.title)
    }
}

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

        // 10. StrokeStyle
        let defaultStroke = StrokeStyle()
        check("stroke_style_default", defaultStroke.lineWidth == 1 && defaultStroke.lineCap == .butt && defaultStroke.lineJoin == .miter && defaultStroke.miterLimit == 10 && defaultStroke.dash.isEmpty && defaultStroke.dashPhase == 0)
        let customStroke = StrokeStyle(lineWidth: 2.5, lineCap: .round, lineJoin: .bevel, miterLimit: 4, dash: [6, 3], dashPhase: 1.5)
        check("stroke_style_custom", customStroke.lineWidth == 2.5 && customStroke.lineCap == .round && customStroke.lineJoin == .bevel && customStroke.miterLimit == 4 && customStroke.dash == [6, 3] && customStroke.dashPhase == 1.5)
        check("stroke_style_equatable", customStroke == StrokeStyle(lineWidth: 2.5, lineCap: .round, lineJoin: .bevel, miterLimit: 4, dash: [6, 3], dashPhase: 1.5) && customStroke != defaultStroke)

        // 11. LocalizedStringKey.StringInterpolation & Text(_:tableName:bundle:comment:)
        let piVal: Double = 3.14159
        let lskLiteral: LocalizedStringKey = "EdenOS"
        let lskInterp: LocalizedStringKey = "Pi is \(piVal, specifier: "%.2f")"
        check("lsk_equatable_literal", lskLiteral == LocalizedStringKey("EdenOS") && lskLiteral != LocalizedStringKey("Other"))
        var explicitInterp = LocalizedStringKey.StringInterpolation(literalCapacity: 6, interpolationCount: 1)
        explicitInterp.appendLiteral("Pi is ")
        explicitInterp.appendInterpolation(piVal, specifier: "%.2f")
        let lskFromInterp = LocalizedStringKey(stringInterpolation: explicitInterp)
        check("lsk_string_interpolation_init", lskInterp != lskLiteral && lskFromInterp != lskLiteral)
        let locText = Text(lskInterp, tableName: nil, bundle: nil, comment: "Formatted pi")
        _ = locText
        check("text_localized_key_init", isViewType(Text.self))

        // 12. RangeReplaceableCollection.remove(atOffsets:) dynamic symbol resolution
        let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
        let removeOffsetsSym = dlsym(rtldDefault, "$sSm7SwiftUISMRzrlE6remove9atOffsetsy10Foundation8IndexSetV_tF")
        check("remove_at_offsets_symbol_resolved", removeOffsetsSym != nil)

        // 13. GeometryReader & _ConditionalContent
        let reader = GeometryReader { proxy in
            Text("w=\(Int(proxy.size.width))")
        }
        _ = reader
        check("view_conformance_geometry_reader", isViewType(GeometryReader<Text>.self))
        let condFirst: _ConditionalContent<Text, EmptyView> = ViewBuilder.buildEither(first: Text("yes"))
        let condSecond: _ConditionalContent<Text, EmptyView> = ViewBuilder.buildEither(second: EmptyView())
        _ = (condFirst, condSecond)
        check("view_conformance_conditional_content", isViewType(_ConditionalContent<Text, EmptyView>.self))

        // 14. EnvironmentValues defaults & overrides (APP-COTEDITOR-SWIFTUI-ABI-3)
        var env3 = EnvironmentValues()
        check("env3_image_scale_default", env3.imageScale == .medium)
        env3.imageScale = .large
        check("env3_image_scale_override", env3.imageScale == .large)
        check("env3_line_spacing_default", env3.lineSpacing == 0)
        env3.lineSpacing = 4.5
        check("env3_line_spacing_override", env3.lineSpacing == 4.5)
        check("env3_appears_active_default", env3.appearsActive == true)
        env3.appearsActive = false
        check("env3_appears_active_override", env3.appearsActive == false)
        check("env3_truncation_mode_default", env3.truncationMode == .tail)
        env3.truncationMode = .middle
        check("env3_truncation_mode_override", env3.truncationMode == .middle)
        check("env3_layout_direction_default", env3.layoutDirection == .leftToRight)
        env3.layoutDirection = .rightToLeft
        check("env3_layout_direction_override", env3.layoutDirection == .rightToLeft)
        check("env3_multiline_alignment_default", env3.multilineTextAlignment == .leading)
        env3.multilineTextAlignment = .trailing
        check("env3_multiline_alignment_override", env3.multilineTextAlignment == .trailing)
        check("env3_min_list_row_height_default", env3.defaultMinListRowHeight == 24)
        env3.defaultMinListRowHeight = 32
        check("env3_min_list_row_height_override", env3.defaultMinListRowHeight == 32)
        check("env3_menu_indicator_default", env3.menuIndicatorVisibility == .automatic)
        env3.menuIndicatorVisibility = .hidden
        check("env3_menu_indicator_override", env3.menuIndicatorVisibility == .hidden)
        check("env3_line_limit_default", env3.lineLimit == nil)
        env3.lineLimit = 3
        check("env3_line_limit_override", env3.lineLimit == 3)
        check("env3_color_scheme_contrast_default", env3.colorSchemeContrast == .standard)
        check("env3_reduce_motion_default", env3.accessibilityReduceMotion == false)
        check("env3_diff_without_color_default", env3.accessibilityDifferentiateWithoutColor == false)
        check("env3_undo_manager_default", env3.undoManager == nil)
        check("env3_badge_prominence_default", env3.badgeProminence == .standard)
        env3.badgeProminence = .increased
        check("env3_badge_prominence_override", env3.badgeProminence == .increased)
        check("env3_symbol_rendering_default", env3.symbolRenderingMode == nil)
        env3.symbolRenderingMode = .hierarchical
        check("env3_symbol_rendering_override", env3.symbolRenderingMode != nil)
        check("env3_sidebar_row_size_default", env3.sidebarRowSize == .medium)
        env3.sidebarRowSize = .large
        check("env3_sidebar_row_size_override", env3.sidebarRowSize == .large)
        _ = env3.locale
        let targetLocale = Locale(identifier: "en_US")
        env3.locale = targetLocale
        check("env3_locale_override", env3.locale == targetLocale)

        // 15. Font & Font.Weight ABI parity
        check("font_weight_distinct", Font.Weight.ultraLight != .bold && Font.Weight.light != .medium && Font.Weight.regular != .semibold)
        let customFont = Font.custom("Helvetica", size: 14)
        let sysOptFont = Font.system(size: 15, weight: .semibold, design: .monospaced)
        let weightedBody = Font.body.weight(.medium)
        check("font_custom_and_weighted", customFont != sysOptFont && weightedBody != Font.body.weight(.bold))

        // 16. Text nested types, inits & modifiers parity
        check("text_truncation_mode_cases", Text.TruncationMode.head != .tail && Text.TruncationMode.tail != .middle)
        check("text_scale_cases", Text.Scale.default != .secondary)
        check("text_line_style_single", Text.LineStyle.single == .single)
        let sub: Substring = "EdenText"[...]
        let styledText = Text(sub)
            .bold(true)
            .italic()
            .italic(false)
            .monospacedDigit()
            .kerning(1.5)
            .fontWeight(.semibold)
            .textScale(.secondary, isEnabled: true)
            .foregroundStyle(Color.red)
            .accessibilityLabel(Text("Label"))
            .accessibilityLabel("PlainLabel")
            .accessibilityHeading(.h2)
            .accessibilityTextContentType(.sourceCode)
            .speechSpellsOutCharacters(true)
            .speechAlwaysIncludesPunctuation(true)
        let lskWithText: LocalizedStringKey = "Prefix \(Text("Inner"))"
        let modView = styledText.fontWeight(.medium).textScale(.secondary)
        _ = (lskWithText, modView)
        check("text_and_view_modifiers_valid", isViewType(Text.self))

        // 17. AppStorage (APP-COTEDITOR-SWIFTUI-ABI-4)
        let suiteName = "org.edenos.test.appstorage.\(getpid())"
        let testDefaults = UserDefaults(suiteName: suiteName)!
        testDefaults.removePersistentDomain(forName: suiteName)
        defer { testDefaults.removePersistentDomain(forName: suiteName) }

        let asStr = AppStorage<String>(wrappedValue: "default", "k_str", store: testDefaults)
        check("appstorage_string_default", asStr.wrappedValue == "default")
        asStr.wrappedValue = "updated"
        check("appstorage_string_write", asStr.wrappedValue == "updated")
        asStr.projectedValue.wrappedValue = "via_binding"
        check("appstorage_string_binding", asStr.wrappedValue == "via_binding")

        let asBool = AppStorage<Bool>(wrappedValue: true, "k_bool", store: testDefaults)
        check("appstorage_bool_default", asBool.wrappedValue == true)
        asBool.wrappedValue = false
        check("appstorage_bool_write", asBool.wrappedValue == false)

        let asInt = AppStorage<Int>(wrappedValue: 42, "k_int", store: testDefaults)
        check("appstorage_int_default", asInt.wrappedValue == 42)
        asInt.wrappedValue = 108
        check("appstorage_int_write", asInt.wrappedValue == 108)

        let asDouble = AppStorage<Double>(wrappedValue: 2.5, "k_dbl", store: testDefaults)
        check("appstorage_double_default", Swift.abs(asDouble.wrappedValue - 2.5) < 1e-9)
        asDouble.wrappedValue = 7.75
        check("appstorage_double_write", Swift.abs(asDouble.wrappedValue - 7.75) < 1e-9)

        let asRawStr = AppStorage<StorageTheme>(wrappedValue: .light, "k_raw_str", store: testDefaults)
        check("appstorage_raw_str_default", asRawStr.wrappedValue == .light)
        asRawStr.wrappedValue = .dark
        check("appstorage_raw_str_write", asRawStr.wrappedValue == .dark)

        let asRawInt = AppStorage<StoragePriority>(wrappedValue: .low, "k_raw_int", store: testDefaults)
        check("appstorage_raw_int_default", asRawInt.wrappedValue == .low)
        asRawInt.wrappedValue = .high
        check("appstorage_raw_int_write", asRawInt.wrappedValue == .high)

        let asOptStr = AppStorage<String?>("k_opt_str", store: testDefaults)
        check("appstorage_opt_str_nil", asOptStr.wrappedValue == nil)
        asOptStr.wrappedValue = "hello"
        check("appstorage_opt_str_set", asOptStr.wrappedValue == "hello")
        asOptStr.wrappedValue = nil
        check("appstorage_opt_str_clear", asOptStr.wrappedValue == nil)

        let asOptDbl = AppStorage<Double?>("k_opt_dbl", store: testDefaults)
        check("appstorage_opt_dbl_nil", asOptDbl.wrappedValue == nil)
        asOptDbl.wrappedValue = 3.25
        check("appstorage_opt_dbl_set", asOptDbl.wrappedValue == 3.25)
        asOptDbl.wrappedValue = nil
        check("appstorage_opt_dbl_clear", asOptDbl.wrappedValue == nil)

        let asOptData = AppStorage<Data?>("k_opt_data", store: testDefaults)
        check("appstorage_opt_data_nil", asOptData.wrappedValue == nil)
        let sampleData = Data([0x45, 0x64, 0x65, 0x6E])
        asOptData.wrappedValue = sampleData
        check("appstorage_opt_data_set", asOptData.wrappedValue == sampleData)
        asOptData.wrappedValue = nil
        check("appstorage_opt_data_clear", asOptData.wrappedValue == nil)

        // 18. Binding transaction, animation, dynamicMember, collection, Identifiable
        var txValStore = 1
        var txSawAnimation = false
        var txSawDisables = false
        let txBinding = Binding<Int>(
            get: { txValStore },
            set: { newVal, tx in
                txValStore = newVal
                txSawAnimation = (tx.animation != nil)
                txSawDisables = tx.disablesAnimations
            }
        )
        var customTx = Transaction(animation: .easeIn(duration: 0.2))
        customTx.disablesAnimations = true
        txBinding.transaction(customTx).wrappedValue = 5
        check("binding_tx_init_and_modifier", txValStore == 5 && txSawAnimation && txSawDisables)
        txBinding.animation(.linear(duration: 0.1)).wrappedValue = 9
        check("binding_animation_modifier", txValStore == 9 && txSawAnimation && !txSawDisables)

        var rec = BindingRecord(id: 77, title: "Initial")
        let recBinding = Binding<BindingRecord>(get: { rec }, set: { rec = $0 })
        check("binding_identifiable", isIdentifiableType(Binding<BindingRecord>.self) && recBinding.id == 77)
        let titleBinding: Binding<String> = recBinding.title
        titleBinding.wrappedValue = "Renamed"
        check("binding_dynamic_member", rec.title == "Renamed" && titleBinding.wrappedValue == "Renamed")

        var rows = [
            BindingRecord(id: 1, title: "One"),
            BindingRecord(id: 2, title: "Two"),
            BindingRecord(id: 3, title: "Three"),
        ]
        let rowsBinding = Binding<[BindingRecord]>(get: { rows }, set: { rows = $0 })
        check("binding_random_access_collection", isRandomAccessCollectionType(Binding<[BindingRecord]>.self) && rowsBinding.count == 3)
        let secondRowBinding: Binding<BindingRecord> = rowsBinding[1]
        secondRowBinding.title.wrappedValue = "Dos"
        check("binding_collection_subscript_write", rows[1].title == "Dos" && rowsBinding[1].id == 2)

        // 19. FocusState & FocusState.Binding
        let boolFocus = FocusState<Bool>()
        check("focus_state_bool_default", boolFocus.wrappedValue == false)
        boolFocus.wrappedValue = true
        let boolFocusBinding: FocusState<Bool>.Binding = boolFocus.projectedValue
        _ = boolFocusBinding.wrappedValue
        let optFocus = FocusState<TestFocusField?>()
        check("focus_state_opt_default", optFocus.wrappedValue == nil)
        optFocus.wrappedValue = .editor
        let optFocusBinding: FocusState<TestFocusField?>.Binding = optFocus.projectedValue
        _ = optFocusBinding.wrappedValue
        check("focus_state_types_valid", true)

        // 20. Color.RGBColorSpace & Color initializers
        check("color_rgb_space_cases", Color.RGBColorSpace.sRGB != Color.RGBColorSpace.sRGBLinear)
        let cSRGB = Color(.sRGB, red: 0.2, green: 0.4, blue: 0.6, opacity: 0.8)
        let cLinear = Color(.sRGBLinear, red: 0.2, green: 0.4, blue: 0.6, opacity: 0.8)
        let cWhite = Color(.sRGB, white: 0.5, opacity: 0.9)
        let cWhiteLin = Color(.sRGBLinear, white: 0.5, opacity: 0.9)
        let cHSB = Color(hue: 0.33, saturation: 0.75, brightness: 0.8, opacity: 0.95)
        check("color_space_inits_distinct", cSRGB != cLinear && cWhite != cWhiteLin && cHSB != cSRGB)
        check("color_srgb_equatable", cSRGB == Color(.sRGB, red: 0.2, green: 0.4, blue: 0.6, opacity: 0.8))

        // 21. NSViewRepresentable & NSViewControllerRepresentable (APP-COTEDITOR-SWIFTUI-ABI-5)
        check("nsview_rep_conformances", isNSViewRepresentableType(DefaultNSViewRep.self) && isViewType(DefaultNSViewRep.self) && isViewType(CustomNSViewRep.self))
        check("nsvc_rep_conformances", isNSViewControllerRepresentableType(DefaultNSVCRep.self) && isViewType(DefaultNSVCRep.self) && isViewType(CustomNSVCRep.self))

        let defViewRep = DefaultNSViewRep()
        defViewRep.makeCoordinator()
        let testNSView = NSView()
        DefaultNSViewRep.dismantleNSView(testNSView, coordinator: ())
        check("nsview_rep_default_invalidates", DefaultNSViewRep._invalidatesSizeOnConstraintChanges == true)
        _ = DefaultNSViewRep._layoutOptions(testNSView)

        let customViewRep = CustomNSViewRep()
        let viewCoord = customViewRep.makeCoordinator()
        check("nsview_rep_custom_coord", viewCoord.tag == "view-coord" && !viewCoord.dismantled)
        CustomNSViewRep.dismantleNSView(testNSView, coordinator: viewCoord)
        check("nsview_rep_custom_dismantle", viewCoord.dismantled)

        let defVCRep = DefaultNSVCRep()
        defVCRep.makeCoordinator()
        let testNSVC = NSViewController()
        DefaultNSVCRep.dismantleNSViewController(testNSVC, coordinator: ())
        check("nsvc_rep_default_invalidates", DefaultNSVCRep._invalidatesSizeOnConstraintChanges == true)
        _ = DefaultNSVCRep._layoutOptions(testNSVC)

        let customVCRep = CustomNSVCRep()
        let vcCoord = customVCRep.makeCoordinator()
        check("nsvc_rep_custom_coord", vcCoord.tag == "vc-coord" && !vcCoord.dismantled)
        CustomNSVCRep.dismantleNSViewController(testNSVC, coordinator: vcCoord)
        check("nsvc_rep_custom_dismantle", vcCoord.dismantled)

        // 22. ViewModifier SPI, Core Effect/Layout Modifiers & Environment (APP-COTEDITOR-SWIFTUI-ABI-6)
        let scaleEff = _ScaleEffect(scale: CGSize(width: 2.0, height: 1.5), anchor: .topLeading)
        let opacityEff = _OpacityEffect(opacity: 0.4)
        let rotEff = _RotationEffect(angle: .degrees(90), anchor: .center)
        let fixedLay = _FixedSizeLayout(horizontal: true, vertical: false)
        let satEff = _SaturationEffect(amount: 0.75)
        let aspectLay = _AspectRatioLayout(aspectRatio: 1.5, contentMode: .fit)
        let envTransform = _EnvironmentKeyTransformModifier<Int>(keyPath: \.customCount) { $0 += 3 }
        check("effect_modifiers_values", scaleEff.scale.width == 2.0 && scaleEff.anchor == .topLeading && opacityEff.opacity == 0.4 && rotEff.angle == .degrees(90) && satEff.amount == 0.75 && aspectLay.aspectRatio == 1.5 && aspectLay.contentMode == .fit)
        check("effect_modifiers_equatable", scaleEff == _ScaleEffect(scale: CGSize(width: 2.0, height: 1.5), anchor: .topLeading) && opacityEff != _OpacityEffect(opacity: 1.0) && rotEff != _RotationEffect(angle: .zero) && satEff != _SaturationEffect(amount: 1.0))
        _ = (fixedLay, envTransform)
        check("core_view_modifier_conformances",
              isViewModifierType(_ScaleEffect.self) &&
              isViewModifierType(_OpacityEffect.self) &&
              isViewModifierType(_RotationEffect.self) &&
              isViewModifierType(_FixedSizeLayout.self) &&
              isViewModifierType(_FlexFrameLayout.self) &&
              isViewModifierType(_SaturationEffect.self) &&
              isViewModifierType(_AspectRatioLayout.self) &&
              isViewModifierType(_EnvironmentKeyTransformModifier<Int>.self))
        let envReader = Environment(\.customCount)
        _ = envReader
        check("content_mode_cases", ContentMode.fit != ContentMode.fill)
        if #available(macOS 26.0, *) {
            var envSym = EnvironmentValues()
            let wasNil = (envSym.symbolColorRenderingMode == nil)
            envSym.symbolColorRenderingMode = .gradient
            let wasSet = (envSym.symbolColorRenderingMode != nil)
            _ = (wasNil, wasSet)
        }
        check("env_symbol_color_rendering_mode_symbols",
              dlsym(rtldDefault, "$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvs") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvpMV") != nil)

        // 23. Animatable, Shape & HierarchicalShapeStyle (APP-COTEDITOR-SWIFTUI-ABI-7)
        var defAnim = DefaultAnimatableItem()
        var emptyData = defAnim.animatableData
        emptyData.scale(by: 2.5)
        defAnim.animatableData = emptyData + .zero
        check("animatable_default_empty", isAnimatableType(DefaultAnimatableItem.self) && emptyData == .zero && emptyData.magnitudeSquared == 0)

        var dblAnim = DoubleAnimatableItem(progress: 3.0)
        dblAnim.animatableData.scale(by: 2.0)
        check("animatable_double_data", isAnimatableType(DoubleAnimatableItem.self) && Swift.abs(dblAnim.progress - 6.0) < 1e-9 && Swift.abs(dblAnim.animatableData.magnitudeSquared - 36.0) < 1e-9)

        var cgfAnim = CGFloatAnimatableItem(offset: 4.0)
        cgfAnim.animatableData.scale(by: 0.5)
        check("animatable_cgfloat_data", isAnimatableType(CGFloatAnimatableItem.self) && Swift.abs(cgfAnim.offset - 2.0) < 1e-9 && Swift.abs(cgfAnim.animatableData.magnitudeSquared - 4.0) < 1e-9)

        let tri = CustomTriangleShape()
        check("shape_conformances", isShapeType(CustomTriangleShape.self) && isAnimatableType(CustomTriangleShape.self) && isViewType(CustomTriangleShape.self))
        let szZero = tri.sizeThatFits(.zero)
        let szUnspec = tri.sizeThatFits(.unspecified)
        let szConcrete = tri.sizeThatFits(ProposedViewSize(width: 100, height: 50))
        let szPartial = tri.sizeThatFits(ProposedViewSize(width: 80, height: nil))
        check("shape_size_that_fits", szZero == CGSize(width: 0, height: 0) && szUnspec == CGSize(width: 10, height: 10) && szConcrete == CGSize(width: 100, height: 50) && szPartial == CGSize(width: 80, height: 10))
        check("shape_default_role_and_direction", CustomTriangleShape.role == .fill && tri.layoutDirectionBehavior == .mirrors && LayoutDirectionBehavior.mirrors == .mirrors(in: .rightToLeft))
        let strokeShape = CustomStrokeShape()
        check("shape_custom_role_and_direction", CustomStrokeShape.role == .stroke && strokeShape.layoutDirectionBehavior == .fixed && ShapeRole.fill != .separator)
        let triPath = tri.path(in: CGRect(x: 0, y: 0, width: 20, height: 10))
        check("shape_path_bounds", !triPath.isEmpty && triPath.boundingRect == CGRect(x: 0, y: 0, width: 20, height: 10))
        let triBody: _ShapeView<CustomTriangleShape, ForegroundStyle> = tri.body
        _ = triBody
        check("shape_default_body_type", isViewType(_ShapeView<CustomTriangleShape, ForegroundStyle>.self) && isShapeStyleType(ForegroundStyle.self))

        check("hierarchical_shape_style_conformance",
              isShapeStyleType(HierarchicalShapeStyle.self) &&
              acceptShapeStyle(HierarchicalShapeStyle.primary) &&
              acceptShapeStyle(HierarchicalShapeStyle.secondary) &&
              acceptShapeStyle(HierarchicalShapeStyle.tertiary))
        let hierStyledText = Text("Hierarchy").foregroundStyle(HierarchicalShapeStyle.secondary)
        _ = hierStyledText
        check("hierarchical_shape_style_text_modifier", isViewType(Text.self))

        // 24. Layout, LayoutSubview(s), ViewSpacing & _LayoutRoot (APP-COTEDITOR-SWIFTUI-ABI-8)
        let vsDef = ViewSpacing()
        let vsZero = ViewSpacing.zero
        let vsUnion = vsZero.union(vsDef)
        check("view_spacing_distances",
              vsDef.distance(to: vsDef, along: .horizontal) == 8.0 &&
              vsDef.distance(to: vsDef, along: .vertical) == 8.0 &&
              vsZero.distance(to: vsZero, along: .horizontal) == 0.0 &&
              vsZero.distance(to: vsDef, along: .horizontal) == 0.0 &&
              vsUnion.distance(to: vsDef, along: .horizontal) == 0.0)

        var lp = LayoutProperties()
        let lpDefaultNil = (lp.stackOrientation == nil)
        lp.stackOrientation = .vertical
        check("layout_properties", lpDefaultNil && lp.stackOrientation == .vertical)

        check("layout_subview_types",
              isEquatableType(LayoutSubview.self) &&
              isEquatableType(LayoutSubviews.self) &&
              isRandomAccessCollectionType(LayoutSubviews.self))

        check("layout_conformances_and_properties",
              isLayoutType(SimpleBoxLayout.self) &&
              isAnimatableType(SimpleBoxLayout.self) &&
              SimpleBoxLayout.layoutProperties.stackOrientation == nil &&
              isLayoutType(CustomCacheLayout.self) &&
              CustomCacheLayout.layoutProperties.stackOrientation == .horizontal)

        let simpleLayout = SimpleBoxLayout()
        let laidOutView = simpleLayout {
            Text("Line 1")
            Text("Line 2")
        }
        func checkIsView<V: View>(_ _: V) -> Bool { true }
        let cachedLayout = CustomCacheLayout()
        let cachedView = cachedLayout {
            Text("Cached")
        }
        check("layout_call_as_function_view", checkIsView(laidOutView) && checkIsView(cachedView))

        // 25. DisclosureGroup & LabeledContent (+ Style/Configuration) (APP-COTEDITOR-SWIFTUI-ABI-9)
        var expanded = true
        let expandedBinding = Binding<Bool>(get: { expanded }, set: { expanded = $0 })
        let dgBound = DisclosureGroup(isExpanded: expandedBinding) {
            Text("Details")
        } label: {
            Text("Summary")
        }
        let dgUnbound = DisclosureGroup {
            Text("Hidden")
        } label: {
            Text("Toggle")
        }
        let dgStringTitle = DisclosureGroup("Section") {
            Text("Body")
        }
        let dgStyled = dgBound.disclosureGroupStyle(CustomDisclosureStyle())
        let dgAutoStyled = dgUnbound.disclosureGroupStyle(.automatic)
        _ = (dgStringTitle, dgStyled, dgAutoStyled)
        check("disclosure_group_view_conformances",
              isViewType(DisclosureGroup<Text, Text>.self) &&
              isViewType(DisclosureGroupStyleConfiguration.Label.self) &&
              isViewType(DisclosureGroupStyleConfiguration.Content.self) &&
              checkIsView(dgStyled) &&
              checkIsView(dgAutoStyled))
        check("disclosure_group_style_conformances",
              isDisclosureGroupStyleType(CustomDisclosureStyle.self) &&
              isDisclosureGroupStyleType(AutomaticDisclosureGroupStyle.self))

        let lcCustom = LabeledContent {
            Text("Value")
        } label: {
            Text("Key")
        }
        let lcStrVal = LabeledContent("Encoding", value: "UTF-8")
        let lcStyled = lcCustom.labeledContentStyle(CustomLabeledStyle())
        let lcAutoStyled = lcStrVal.labeledContentStyle(.automatic)
        _ = (lcStyled, lcAutoStyled)
        check("labeled_content_view_conformances",
              isViewType(LabeledContent<Text, Text>.self) &&
              isViewType(LabeledContentStyleConfiguration.Label.self) &&
              isViewType(LabeledContentStyleConfiguration.Content.self) &&
              checkIsView(lcStyled) &&
              checkIsView(lcAutoStyled))
        check("labeled_content_style_conformances",
              isLabeledContentStyleType(CustomLabeledStyle.self) &&
              isLabeledContentStyleType(AutomaticLabeledContentStyle.self))

        // 26. PrimitiveButtonStyle & Gesture / CoordinateSpaceProtocol (APP-COTEDITOR-SWIFTUI-ABI-10)
        check("primitive_button_style_conformances",
              isPrimitiveButtonStyleType(CustomPrimitiveButtonStyle.self) &&
              isPrimitiveButtonStyleType(LinkButtonStyle.self) &&
              isPrimitiveButtonStyleType(PlainButtonStyle.self) &&
              isPrimitiveButtonStyleType(BorderedButtonStyle.self) &&
              isPrimitiveButtonStyleType(BorderlessButtonStyle.self) &&
              isViewType(PrimitiveButtonStyleConfiguration.Label.self))
        let pbsCustom = Button("Custom") {}.buttonStyle(CustomPrimitiveButtonStyle())
        let pbsLink = Button("Link") {}.buttonStyle(LinkButtonStyle())
        let pbsPlain = Button("Plain") {}.buttonStyle(PlainButtonStyle())
        let pbsBordered = Button("Bordered") {}.buttonStyle(BorderedButtonStyle())
        let pbsBorderless = Button("Borderless") {}.buttonStyle(BorderlessButtonStyle())
        check("primitive_button_style_modifier_views",
              checkIsView(pbsCustom) &&
              checkIsView(pbsLink) &&
              checkIsView(pbsPlain) &&
              checkIsView(pbsBordered) &&
              checkIsView(pbsBorderless))

        let localCS: LocalCoordinateSpace = .local
        check("coordinate_space_protocol_local",
              isCoordinateSpaceProtocolType(LocalCoordinateSpace.self) &&
              localCS.coordinateSpace.isLocal &&
              !localCS.coordinateSpace.isGlobal)

        let maskAll = GestureMask.all
        check("gesture_mask_options",
              maskAll.contains(.gesture) &&
              maskAll.contains(.subviews) &&
              !GestureMask.none.contains(.gesture))

        let tapDefault = TapGesture()
        let tapDouble = TapGesture(count: 2)
        let tapEnded = tapDouble.onEnded { }
        check("tap_gesture_and_ended",
              tapDefault.count == 1 &&
              tapDouble.count == 2 &&
              isGestureType(TapGesture.self) &&
              isGestureType(_EndedGesture<TapGesture>.self) &&
              isGestureType(type(of: tapEnded)))

        let dragDefault = DragGesture()
        let dragLocal = DragGesture(minimumDistance: 12, coordinateSpace: .local)
        let dragChanged = dragLocal.onChanged { val in _ = val.translation }
        let dragChained = dragChanged.onEnded { val in _ = val.translation }
        check("drag_gesture_and_modifiers",
              dragDefault.minimumDistance == 10 &&
              dragLocal.minimumDistance == 12 &&
              isGestureType(DragGesture.self) &&
              isEquatableType(DragGesture.Value.self) &&
              isGestureType(_ChangedGesture<DragGesture>.self) &&
              isGestureType(_EndedGesture<_ChangedGesture<DragGesture>>.self) &&
              isGestureType(type(of: dragChained)))

        let tapViewDefault = Text("Tap").onTapGesture { }
        let tapViewDouble = Text("DoubleTap").onTapGesture(count: 2) { }
        let simTapView = Text("SimTap").simultaneousGesture(tapEnded, including: .all)
        let simDragView = Text("SimDrag").simultaneousGesture(dragChained)
        check("view_gesture_modifiers",
              checkIsView(tapViewDefault) &&
              checkIsView(tapViewDouble) &&
              checkIsView(simTapView) &&
              checkIsView(simDragView))

        // 27. Table, TableColumn, Section, List, ForEach & TextField (APP-COTEDITOR-SWIFTUI-ABI-11)
        let sampleItems = [
            TableSampleItem(id: 1, name: "Alpha", size: 120),
            TableSampleItem(id: 2, name: "Beta", size: 64),
        ]

        // 27a. Section (View + TableRowContent)
        var secExpanded = true
        let secExpandedBinding = Binding<Bool>(get: { secExpanded }, set: { secExpanded = $0 })
        let secPlain = Section { Text("Body") }
        let secTitle = Section("Header") { Text("Body") }
        let secHeaderFooter = Section {
            Text("Body")
        } header: {
            Text("H")
        } footer: {
            Text("F")
        }
        let secCollapsible = Section(isExpanded: secExpandedBinding) {
            Text("Body")
        } header: {
            Text("Collapsible")
        }
        check("section_view_conformances",
              checkIsView(secPlain) &&
              checkIsView(secTitle) &&
              checkIsView(secHeaderFooter) &&
              checkIsView(secCollapsible) &&
              isViewType(Section<EmptyView, Text, EmptyView>.self))

        // 27b. List + PlainListStyle + BorderedListStyle
        var multiSel: Set<Int> = [1]
        var optSel: Int? = 2
        var reqSel: Int = 1
        let multiSelBinding = Binding<Set<Int>>(get: { multiSel }, set: { multiSel = $0 })
        let optSelBinding = Binding<Int?>(get: { optSel }, set: { optSel = $0 })
        let reqSelBinding = Binding<Int>(get: { reqSel }, set: { reqSel = $0 })

        let listMulti = List(selection: multiSelBinding) {
            Section("Items") {
                ForEach(sampleItems) { item in
                    Text(item.name)
                }
            }
        }.listStyle(PlainListStyle())
        let listOpt = List(selection: optSelBinding) {
            Text("Single")
        }.listStyle(BorderedListStyle(alternatesRowBackgrounds: true))
        let listReq = List(selection: reqSelBinding) {
            Text("Required")
        }.listStyle(.plain)
        let listPlain = List {
            Text("NoSel")
        }
        check("list_and_styles",
              isViewType(List<Int, Text>.self) &&
              isListStyleType(PlainListStyle.self) &&
              isListStyleType(BorderedListStyle.self) &&
              checkIsView(listMulti) &&
              checkIsView(listOpt) &&
              checkIsView(listReq) &&
              checkIsView(listPlain))

        // 27c. TextField + TextFieldStyle + PlainTextFieldStyle
        var tfText = "hello"
        var tfInt = 42
        var tfOptInt: Int? = 7
        let tfTextBinding = Binding<String>(get: { tfText }, set: { tfText = $0 })
        let tfIntBinding = Binding<Int>(get: { tfInt }, set: { tfInt = $0 })
        let tfOptIntBinding = Binding<Int?>(get: { tfOptInt }, set: { tfOptInt = $0 })

        let tfPrompt = TextField(text: tfTextBinding, prompt: Text("Placeholder")) {
            Text("Label")
        }.textFieldStyle(PlainTextFieldStyle())
        let tfAxis = TextField(text: tfTextBinding, prompt: Text("Multiline"), axis: .vertical) {
            Text("Notes")
        }.textFieldStyle(.plain)
        let tfFormat = TextField(value: tfIntBinding, format: TestIntFormatStyle(), prompt: Text("Count")) {
            Text("Count")
        }
        let tfOptFormat = TextField(value: tfOptIntBinding, format: TestIntFormatStyle(), prompt: Text("Optional")) {
            Text("Optional")
        }
        let tfTitle = TextField("Title", text: tfTextBinding)
        check("textfield_and_styles",
              isViewType(TextField<Text>.self) &&
              isTextFieldStyleType(PlainTextFieldStyle.self) &&
              checkIsView(tfPrompt) &&
              checkIsView(tfAxis) &&
              checkIsView(tfFormat) &&
              checkIsView(tfOptFormat) &&
              checkIsView(tfTitle))

        // 27d. Table, TableColumn, TableColumnAlignment, TableRow & BorderedTableStyle
        check("table_column_alignment_cases",
              TableColumnAlignment.leading != .center &&
              TableColumnAlignment.center != .trailing &&
              TableColumnAlignment.trailing != .automatic)

        var sortOrder: [ComparableComparator<TableSampleItem>] = [ComparableComparator(order: .forward)]
        let sortOrderBinding = Binding<[ComparableComparator<TableSampleItem>]>(
            get: { sortOrder },
            set: { sortOrder = $0 }
        )

        let tableMultiUnsorted = Table(sampleItems, selection: multiSelBinding) {
            TableColumn(Text("Name")) { item in
                Text(item.name)
            }
            .width(min: 80, ideal: 120, max: 240)
            TableColumn(Text("Size")) { item in
                Text("\(item.size)")
            }
            .width(64)
            .alignment(.trailing)
        }
        .tableStyle(BorderedTableStyle())

        let tableSingleSorted = Table(sampleItems, selection: optSelBinding, sortOrder: sortOrderBinding) {
            TableColumn(Text("Size"), sortUsing: ComparableComparator<TableSampleItem>(order: .forward)) { item in
                Text("\(item.size)")
            }
            .alignment(.center)
        }
        .tableStyle(.bordered)

        let tableMultiSorted = Table(sampleItems, selection: multiSelBinding, sortOrder: sortOrderBinding) {
            TableColumn(Text("Custom"), sortUsing: ComparableComparator<TableSampleItem>(order: .reverse)) { item in
                Text("\(item.size)")
            }
        }

        let tableExplicitRowsSingle = Table(of: TableSampleItem.self, selection: optSelBinding) {
            TableColumn(Text("Name")) { item in
                Text(item.name)
            }
        } rows: {
            Section("Group") {
                ForEach(sampleItems, id: \.id) { item in
                    TableRow(item)
                }
            }
        }

        let tableExplicitRowsMulti = Table(of: TableSampleItem.self, selection: multiSelBinding) {
            TableColumn(Text("Name")) { item in
                Text(item.name)
            }
        } rows: {
            Section {
                TableRow(sampleItems[0])
            } header: {
                Text("Header")
            }
        }

        check("table_and_column_conformances",
              isTableStyleType(BorderedTableStyle.self) &&
              isTableRowContentType(TableRow<TableSampleItem>.self) &&
              isTableRowContentType(EmptyTableRowContent<TableSampleItem>.self) &&
              isTableRowContentType(TableHeaderRowContent<TableSampleItem, Text>.self) &&
              isTableRowContentType(TableForEachContent<[TableSampleItem]>.self) &&
              isTableRowContentType(ForEach<[TableSampleItem], Int, TableRow<TableSampleItem>>.self) &&
              isDynamicTableRowContentType(ForEach<[TableSampleItem], Int, TableRow<TableSampleItem>>.self) &&
              isTableRowContentType(Section<TableHeaderRowContent<TableSampleItem, Text>, TableRow<TableSampleItem>, EmptyTableRowContent<TableSampleItem>>.self) &&
              isTableColumnContentType(TableColumn<TableSampleItem, Never, Text, Text>.self) &&
              checkIsView(tableMultiUnsorted) &&
              checkIsView(tableSingleSorted) &&
              checkIsView(tableMultiSorted) &&
              checkIsView(tableExplicitRowsSingle) &&
              checkIsView(tableExplicitRowsMulti))

        // 28. Controls & Styles: Picker, Toggle, Label, Menu, Stepper, Link, HelpLink, ProgressView, ColorPicker (APP-COTEDITOR-SWIFTUI-ABI-12)

        // 28a. Picker & PickerStyle
        var pickerSel = 1
        let pickerSelBinding = Binding<Int>(get: { pickerSel }, set: { pickerSel = $0 })
        let pickerMenu = Picker(selection: pickerSelBinding, label: Text("Mode")) {
            Text("One")
            Text("Two")
        }.pickerStyle(MenuPickerStyle())
        let pickerInline = Picker("Mode", selection: pickerSelBinding) {
            Text("One")
        }.pickerStyle(InlinePickerStyle())
        let pickerSegmented = Picker("Mode", selection: pickerSelBinding) {
            Text("One")
        }.pickerStyle(SegmentedPickerStyle())
        let pickerRadio = Picker("Mode", selection: pickerSelBinding) {
            Text("One")
        }.pickerStyle(RadioGroupPickerStyle())
        check("picker_and_styles",
              isViewType(Picker<Text, Int, Text>.self) &&
              isPickerStyleType(MenuPickerStyle.self) &&
              isPickerStyleType(InlinePickerStyle.self) &&
              isPickerStyleType(SegmentedPickerStyle.self) &&
              isPickerStyleType(RadioGroupPickerStyle.self) &&
              checkIsView(pickerMenu) &&
              checkIsView(pickerInline) &&
              checkIsView(pickerSegmented) &&
              checkIsView(pickerRadio))

        // 28b. Toggle & ToggleStyle
        var toggleOn = true
        let toggleBinding = Binding<Bool>(get: { toggleOn }, set: { toggleOn = $0 })
        let toggleCustom = Toggle(isOn: toggleBinding) {
            Text("Wrap Lines")
        }.toggleStyle(ButtonToggleStyle())
        let toggleTitle = Toggle("Wrap Lines", isOn: toggleBinding).toggleStyle(.button)
        check("toggle_and_styles",
              isViewType(Toggle<Text>.self) &&
              isToggleStyleType(ButtonToggleStyle.self) &&
              checkIsView(toggleCustom) &&
              checkIsView(toggleTitle))

        // 28c. Label, LabelStyle & label modifiers
        let labelCustom = Label {
            Text("Inspect")
        } icon: {
            Image(systemName: "info.circle")
        }.labelStyle(IconOnlyLabelStyle())
        let labelSys = Label("Inspect", systemImage: "info.circle")
            .labelStyle(TitleAndIconLabelStyle())
            .labelsHidden()
        if #available(macOS 15.0, *) {
            let labelVis = labelSys.labelsVisibility(.hidden)
            _ = checkIsView(labelVis)
        }
        if #available(macOS 26.0, *) {
            let labelMetrics = labelSys
                .labelReservedIconWidth(18)
                .labelIconToTitleSpacing(6)
            _ = checkIsView(labelMetrics)
        }
        check("label_and_styles",
              isViewType(Label<Text, Image>.self) &&
              isLabelStyleType(IconOnlyLabelStyle.self) &&
              isLabelStyleType(TitleAndIconLabelStyle.self) &&
              checkIsView(labelCustom) &&
              checkIsView(labelSys))

        // 28d. Menu, MenuStyle, MenuOrder & contextMenu
        let menuBasic = Menu {
            Button("Action") {}
        } label: {
            Text("Actions")
        }
        .menuStyle(ButtonMenuStyle())
        .menuOrder(.fixed)
        let menuPrimary = Menu {
            Button("Item") {}
        } label: {
            Text("Run")
        } primaryAction: {}
        let ctxBasic = Text("Target").contextMenu {
            Button("Copy") {}
        }
        let ctxSel = Text("Selection").contextMenu(forSelectionType: Int.self) { _ in
            Button("Delete") {}
        } primaryAction: { _ in }
        check("menu_and_context_menu",
              isViewType(Menu<Text, Button<Text>>.self) &&
              isMenuStyleType(ButtonMenuStyle.self) &&
              MenuOrder.fixed == MenuOrder.fixed &&
              MenuOrder.fixed != MenuOrder.automatic &&
              checkIsView(menuBasic) &&
              checkIsView(menuPrimary) &&
              checkIsView(ctxBasic) &&
              checkIsView(ctxSel))

        // 28e. Stepper, Link, HelpLink, ProgressView & ColorPicker
        var stepInt = 4
        let stepIntBinding = Binding<Int>(get: { stepInt }, set: { stepInt = $0 })
        let stepperInt = Stepper(value: stepIntBinding, in: 1...10, step: 1, onEditingChanged: { _ in }) {
            Text("Tab Width")
        }
        var stepDbl = 1.5
        let stepDblBinding = Binding<Double>(get: { stepDbl }, set: { stepDbl = $0 })
        let stepperFmt = Stepper(value: stepDblBinding, in: 0.5...4.0, step: 0.5, format: TestDoubleFormatStyle(), label: {
            Text("Line Height")
        }, onEditingChanged: { _ in })

        let sampleURL = URL(string: "https://coteditor.com")!
        let linkCustom = Link(destination: sampleURL) {
            Text("Website")
        }
        let linkTitle = Link("CotEditor", destination: sampleURL)

        let helpAction = HelpLink { }
        let helpAnchor = HelpLink(anchor: "settings_general")

        let progIndet = ProgressView()
        let progLabel = ProgressView {
            Text("Loading")
        }
        let progVal = ProgressView(value: 0.4, total: 1.0) {
            Text("Indexing")
        } currentValueLabel: {
            Text("40%")
        }

        var pickedColor = Color.blue
        let colorBinding = Binding<Color>(get: { pickedColor }, set: { pickedColor = $0 })
        let colorPickerCustom = ColorPicker(selection: colorBinding, supportsOpacity: true) {
            Text("Accent")
        }
        let colorPickerTitle = ColorPicker("Background", selection: colorBinding, supportsOpacity: false)

        check("controls_stepper_link_help_progress_color",
              isViewType(Stepper<Text>.self) &&
              isViewType(Link<Text>.self) &&
              isViewType(HelpLink.self) &&
              isViewType(ProgressView<EmptyView, EmptyView>.self) &&
              isViewType(ColorPicker<Text>.self) &&
              checkIsView(stepperInt) &&
              checkIsView(stepperFmt) &&
              checkIsView(linkCustom) &&
              checkIsView(linkTitle) &&
              checkIsView(helpAction) &&
              checkIsView(helpAnchor) &&
              checkIsView(progIndet) &&
              checkIsView(progLabel) &&
              checkIsView(progVal) &&
              checkIsView(colorPickerCustom) &&
              checkIsView(colorPickerTitle))

        // 29. Hosting, Presentation, State/Focus, Scroll/Tabs/Layout & Symbols/Commands (APP-COTEDITOR-SWIFTUI-ABI-13)

        // 29a. NSHostingView, NSHostingController, NSHostingSizingOptions & SafeAreaRegions
        let hostingOpts: NSHostingSizingOptions = [.intrinsicContentSize, .preferredContentSize]
        let hostView = NSHostingView(rootView: Text("Hosted"))
        hostView.sizingOptions = hostingOpts
        hostView.safeAreaRegions = .all
        let hostCtrl = NSHostingController(rootView: Text("HostedCtrl"))
        hostCtrl.sizingOptions = hostingOpts
        hostCtrl.safeAreaRegions = .container
        check("hosting_view_controller_options",
              hostingOpts.contains(.intrinsicContentSize) &&
              hostingOpts.contains(.preferredContentSize) &&
              hostView.sizingOptions == hostingOpts &&
              hostCtrl.sizingOptions == hostingOpts)

        // 29b. PresentationSizing, sheet, alert, confirmationDialog & help
        var sheetShown = false
        let sheetShownBinding = Binding<Bool>(get: { sheetShown }, set: { sheetShown = $0 })
        var sheetItem: TableSampleItem? = nil
        let sheetItemBinding = Binding<TableSampleItem?>(get: { sheetItem }, set: { sheetItem = $0 })
        let sampleErr: SampleLocalizedError? = nil
        let alertPayload: String? = "Payload"
        let presentedView = Text("Host")
            .sheet(isPresented: sheetShownBinding, onDismiss: nil) { Text("Sheet") }
            .sheet(item: sheetItemBinding, onDismiss: nil) { item in Text(item.name) }
            .alert(isPresented: sheetShownBinding, error: sampleErr, actions: { _ in Button("OK") {} }, message: { _ in Text("Msg") })
            .alert(Text("Notice"), isPresented: sheetShownBinding, presenting: alertPayload, actions: { _ in Button("OK") {} }, message: { s in Text(s) })
            .confirmationDialog(Text("Confirm"), isPresented: sheetShownBinding, titleVisibility: .visible, presenting: alertPayload, actions: { _ in Button("Yes") {} }, message: { s in Text(s) })
            .confirmationDialog(Text("Confirm2"), isPresented: sheetShownBinding, titleVisibility: .automatic, actions: { Button("Yes") {} }, message: { Text("Sure?") })
            .help(Text("Tooltip"))
            .help("Plain tooltip")
        if #available(macOS 15.0, *) {
            let sizedView = Text("Sized").presentationSizing(.fitted.fitted(horizontal: true, vertical: false).sticky(horizontal: false, vertical: true))
            _ = checkIsView(sizedView)
        }
        check("presentation_sheet_alert_dialog_help", checkIsView(presentedView))

        // 29c. Bindable, LazyState ABI, TextSelectability, onChange, focused & focusScope
        let obsModel = SampleObservableModel()
        let bindable = Bindable(wrappedValue: obsModel)
        let modelLabelBinding: Binding<String> = bindable.label
        modelLabelBinding.wrappedValue = "Bound"
        let ns = Namespace()
        var changeHits = 0
        let stateFocusView = Text("Editable")
            .textSelection(.enabled)
            .textSelection(.disabled)
            .onChange(of: obsModel.label, initial: true) { _, _ in changeHits += 1 }
            .onChange(of: obsModel.label, initial: true) { changeHits += 1 }
            .focused(boolFocusBinding)
            .focused(optFocusBinding, equals: .editor)
            .focusScope(ns.wrappedValue)
        check("state_bindable_selectability_focus",
              obsModel.label == "Bound" &&
              isTextSelectabilityType(EnabledTextSelectability.self) &&
              isTextSelectabilityType(DisabledTextSelectability.self) &&
              dlsym(rtldDefault, "$s7SwiftUI9LazyStateVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI9LazyStateV7StorageO5valueyAEyx_GxcAGmlFWC") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI16TagValueTraitKeyVMn") != nil &&
              checkIsView(stateFocusView))

        // 29d. Scroll, Tabs & Layout
        let lazyStack = LazyVStack(alignment: .leading, spacing: 8, pinnedViews: [.sectionHeaders]) {
            Text("Item 1")
            Text("Item 2")
        }
        let layoutModView = lazyStack
            .contentMargins(12, for: .scrollContent)
            .contentMargins(.horizontal, 8, for: .scrollContent)
            .navigationSplitViewColumnWidth(220)
            .navigationSplitViewColumnWidth(min: 180, ideal: 220, max: 320)
            .scenePadding(.all)
        if #available(macOS 15.0, *) {
            var pos = ScrollPosition(idType: Int.self, edge: .top)
            pos.scrollTo(id: 1, anchor: .top)
            let posBinding = Binding<ScrollPosition>(get: { pos }, set: { pos = $0 })
            let scrollView = Text("Scroll").scrollPosition(posBinding, anchor: .top)
            let tabStyled = Text("Tabs").tabViewStyle(TabBarOnlyTabViewStyle())
            _ = (checkIsView(scrollView), checkIsView(tabStyled), isTabViewStyleType(TabBarOnlyTabViewStyle.self))
        }
        if #available(macOS 26.0, *) {
            let edgeStyled = Text("Edge").scrollEdgeEffectStyle(.soft, for: .top)
            _ = checkIsView(edgeStyled)
        }
        check("scroll_tabs_lazyvstack_layout",
              isViewType(LazyVStack<Text>.self) &&
              checkIsView(layoutModView))

        // 29e. Symbols, Styling, Transitions, Accessibility & Commands
        let symVar = SymbolVariants.circle.fill
        let accFocus = AccessibilityFocusState<TestFocusField?>()
        let accTraits: AccessibilityTraits = [.isButton, .isHeader, .isSearchField, .updatesFrequently]
        let styledCmdView = Text("Styled")
            .foregroundStyle(TintShapeStyle())
            .symbolVariant(symVar)
            .accessibilityFocused(accFocus.projectedValue, equals: .search)
            .lineLimit(2, reservesSpace: true)
            .lineLimit(1...4)
            .monospacedDigit()
            .listRowSeparator(.hidden, edges: .all)
            .keyboardShortcut(.defaultAction)
            .keyboardShortcut(.cancelAction)
            .onDeleteCommand { }
            .onExitCommand { }
        let opacityTr = OpacityTransition()
        let anyTr = AnyTransition(opacityTr)
        _ = (accTraits, anyTr)
        check("symbols_transitions_accessibility_commands",
              isShapeStyleType(TintShapeStyle.self) &&
              isTransitionType(OpacityTransition.self) &&
              symVar == SymbolVariants.circle.fill &&
              KeyboardShortcut.defaultAction != KeyboardShortcut.cancelAction &&
              VerticalEdge.Set.all.contains(.top) &&
              VerticalEdge.Set.all.contains(.bottom) &&
              checkIsView(styledCmdView))

        // 30. Scroll/Split/Grid/Tab/Timeline, Controls/Slider/Form, Graphics/Shadow & Drag/FileDocument (APP-COTEDITOR-SWIFTUI-ABI-14)
        let sv = ScrollView(.vertical, showsIndicators: true) { Text("ScrollBody") }
            .scrollBounceBehavior(.basedOnSize, axes: .vertical)
            .scrollContentBackground(.hidden)
        let vsplit = VSplitView { Text("Top"); Text("Bottom") }
        let hsplit = HSplitView { Text("Left"); Text("Right") }
        var navVis: NavigationSplitViewVisibility = .all
        let navVisBinding = Binding<NavigationSplitViewVisibility>(get: { navVis }, set: { navVis = $0 })
        let navSplit = NavigationSplitView(columnVisibility: navVisBinding) { Text("Sidebar") } detail: { Text("Detail") }
        let gridView = Grid(alignment: .leading, horizontalSpacing: 8, verticalSpacing: 4) {
            GridRow(alignment: .center) { Text("A"); Text("B") }
        }
        let ctrlGroup = ControlGroup { Button("One") {}; Button("Two") {} }
        let outlineData = [SampleOutlineNode(id: 1, title: "Root", children: nil)]
        let outlineTable = Table(of: SampleOutlineNode.self) {
            TableColumn(Text("Title")) { node in Text(node.title) }
        } rows: {
            OutlineGroup(outlineData, children: \.children)
        }
        let periodic = PeriodicTimelineSchedule(from: Date(timeIntervalSince1970: 0), by: 60.0)
        let timeline = TimelineView(periodic) { _ in Text("Tick") }
        let unavail = ContentUnavailableView { Text("Empty") } description: { Text("No items") } actions: { Button("Reload") {} }
        if #available(macOS 15.0, *) {
            let tabView = TabView { Tab { Text("Tab1") } label: { Text("First") } }
            _ = checkIsView(tabView)
        }
        check("c14_scroll_split_grid_tab_timeline",
              isViewType(ScrollView<Text>.self) &&
              isViewType(VSplitView<Text>.self) &&
              isViewType(HSplitView<Text>.self) &&
              isViewType(Grid<Text>.self) &&
              isViewType(GridRow<Text>.self) &&
              isViewType(ControlGroup<Text>.self) &&
              isTimelineScheduleType(PeriodicTimelineSchedule.self) &&
              isTimelineScheduleType(EveryMinuteTimelineSchedule.self) &&
              checkIsView(sv) && checkIsView(vsplit) && checkIsView(hsplit) &&
              checkIsView(navSplit) && checkIsView(gridView) && checkIsView(ctrlGroup) &&
              checkIsView(outlineTable) && checkIsView(timeline) && checkIsView(unavail))

        let formView = Form { GroupBox { Text("Inside Box") }; Button("Plain") {} }
            .formStyle(.grouped)
            .alternatingRowBackgrounds(.enabled)
            .tableColumnHeaders(.hidden)
            .horizontalRadioGroupLayout()
            .interactiveDismissDisabled(true)
            .badge(3)
        var sliderVal: Double = 0.5
        let sliderBinding = Binding<Double>(get: { sliderVal }, set: { sliderVal = $0 })
        let basicSlider = Slider(value: sliderBinding, in: 0...1)
        if #available(macOS 26.0, *) {
            let sizedBtn = Button(role: .close) {}.buttonSizing(.flexible)
            _ = (checkIsView(sizedBtn), ControlSize.extraLarge != .regular)
        }
        check("c14_controls_slider_button_form",
              isFormStyleType(GroupedFormStyle.self) &&
              isViewType(Form<Text>.self) &&
              isViewType(GroupBox<EmptyView, Text>.self) &&
              checkIsView(formView) && checkIsView(basicSlider) &&
              dlsym(rtldDefault, "$s7SwiftUI10ButtonRoleV5closeACvgZ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI11ControlSizeO10extraLargeyA2CmFWC") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI12ButtonSizingV8flexibleACvgZ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI10SliderTickVMn") != nil)

        let dropShadow = ShadowStyle.drop(color: .black, radius: 4, x: 0, y: 2)
        let nsFromSwiftUI = NSColor(Color.blue)
        _ = (dropShadow, nsFromSwiftUI)
        check("c14_graphics_shape_color_shadow",
              isShapeStyleType(Material.self) &&
              isShapeStyleType(SeparatorShapeStyle.self) &&
              isShapeStyleType(PlaceholderTextShapeStyle.self) &&
              isShapeStyleType(WindowBackgroundShapeStyle.self) &&
              isShapeStyleType(BackgroundStyle.self) &&
              BlendMode.destinationOut != .normal &&
              dlsym(rtldDefault, "$s7SwiftUI11ShadowStyleV4drop5color6radius1x1yAcA5ColorV_12CoreGraphics7CGFloatVA2MtFZ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI13FillShapeViewVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI15StrokeShapeViewVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI14ViewDimensionsV6height12CoreGraphics7CGFloatVvg") != nil)

        var exporterPresented = false
        let exporterBinding = Binding<Bool>(get: { exporterPresented }, set: { exporterPresented = $0 })
        let sampleDoc: SampleTextDocument? = SampleTextDocument(text: "EdenOS")
        let fileModView = Text("Doc")
            .fileExporter(isPresented: exporterBinding, document: sampleDoc, contentTypes: [.plainText], defaultFilename: "doc.txt", onCompletion: { _ in }, onCancellation: {})
            .fileImporter(isPresented: exporterBinding, allowedContentTypes: [.plainText], onCompletion: { _ in })
            .fileImporter(isPresented: exporterBinding, allowedContentTypes: [.plainText], allowsMultipleSelection: true, onCompletion: { _ in })
            .fileDialogMessage(Text("Choose file"))
            .fileDialogDefaultDirectory(nil)
            .fileDialogConfirmationLabel(Text("Open"))
        check("c14_drag_drop_file_document",
              isFileDocumentType(SampleTextDocument.self) &&
              SampleTextDocument.writableContentTypes == SampleTextDocument.readableContentTypes &&
              checkIsView(fileModView) &&
              dlsym(rtldDefault, "$s7SwiftUI11DragSessionV5phaseAC5PhaseOvg") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI11DropSessionV05localD0AC05LocalD0VSgvg") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI12FileDocumentMp") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI29FileDocumentReadConfigurationV4fileSo13NSFileWrapperCvg") != nil)

        // 31. Keyboard/Focus/Submit, Accessibility, TableRow Modifiers, Animation/Image/Popover/ShareLink & Internal Modifiers (APP-COTEDITOR-SWIFTUI-ABI-15)
        let keyMods: EventModifiers = [.shift, .option]
        let keyModsRaw = EventModifiers(rawValue: keyMods.rawValue)
        let kbdView = Text("Keys")
            .onKeyPress(.upArrow) { .handled }
            .onKeyPress(.downArrow) { .ignored }
            .onSubmit(of: .text) {}
            .onCommand(Selector(("noop:")), perform: {})
            .onReceive(Just(1)) { _ in }
        if #available(macOS 15.0, *) {
            let altView = Text("Alt")
                .modifierKeyAlternate(.option) { Text("Option") }
                .onModifierKeysChanged(mask: .shift, initial: false) { _, _ in }
            _ = checkIsView(altView)
        }
        check("c15_keyboard_submit_commands",
              KeyEquivalent.upArrow != KeyEquivalent.downArrow &&
              keyMods == keyModsRaw &&
              keyMods.contains(.shift) && keyMods.contains(.option) &&
              SubmitTriggers.text == SubmitTriggers.text &&
              KeyPress.Result.handled != KeyPress.Result.ignored &&
              checkIsView(kbdView))

        let rotorEntries = [TableSampleItem(id: 1, name: "First", size: 10)]
        let accChained: ModifiedContent<Text, AccessibilityAttachmentModifier> = Text("Accessible")
            .accessibilityLabel(Text("Title"))
            .accessibilityAction(.default) {}
            .accessibilityHeading(.h2)
            .accessibilityAddTraits(.isHeader)
        let accMore = Text("More")
            .accessibilityHint("Hint")
            .accessibilityLabel(Text("Enabled"), isEnabled: true)
            .accessibilityLabel("StrLabel")
            .accessibilityValue(Text("Val"))
            .accessibilityValue("StrVal")
            .accessibilityHidden(false)
            .accessibilityAddTraits(.isButton)
            .accessibilityRemoveTraits(.isButton)
            .accessibilitySortPriority(1.0)
            .accessibilityElement(children: .combine)
            .accessibilityRotor(Text("Items"), entries: rotorEntries, entryID: \.id, entryLabel: \.name)
            .accessibilityLabeledPair(role: .label, id: 1, in: ns.wrappedValue)
            .accessibilityRepresentation { Text("Rep") }
        check("c15_accessibility_and_table_row_modifiers",
              AccessibilityActionKind.default == AccessibilityActionKind.default &&
              AccessibilityChildBehavior.combine != AccessibilityChildBehavior.contain &&
              AccessibilityLabeledPairRole.label != AccessibilityLabeledPairRole.content &&
              isViewModifierType(AccessibilityAttachmentModifier.self) &&
              checkIsView(accChained) && checkIsView(accMore) &&
              dlsym(rtldDefault, "$s7SwiftUI24OnInsertTableRowModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI15ModifiedContentVyxq_GAA08TableRowD0A2aERzAA01_efD8ModifierR_rlMc") != nil)

        let animLin = Animation.linear.delay(0.1)
        let animSpring = Animation.spring(response: 0.4, dampingFraction: 0.8, blendDuration: 0)
        var animCompleted = false
        let animRes = withAnimation(animLin, completionCriteria: .logicallyComplete) {
            19 + 23
        } completion: {
            animCompleted = true
        }
        _ = (animSpring, animCompleted)
        let imgView = Image(nsImage: NSImage())
            .resizable(capInsets: EdgeInsets(), resizingMode: .stretch)
            .symbolRenderingMode(.hierarchical)
        var popShown = false
        let popBinding = Binding<Bool>(get: { popShown }, set: { popShown = $0 })
        let coreModView = Text("CoreMod")
            .padding(.horizontal, 8)
            .frame(width: 100, height: 40, alignment: .leading)
            .overlay(alignment: .topTrailing) { imgView }
            .overlay(EmptyView(), alignment: .center)
            .clipShape(RoundedRectangle(cornerRadius: 6), style: FillStyle(eoFill: false, antialiased: true))
            .disabled(false)
            .popover(isPresented: popBinding, attachmentAnchor: .rect(.bounds), arrowEdge: .bottom) { Text("Pop") }
            .containerRelativeFrame(.horizontal, alignment: .leading)
        let shareLink = ShareLink(item: sampleURL, subject: Text("Subj"), message: Text("Msg"))
        check("c15_animation_image_popover_sharelink_core",
              animRes == 42 &&
              AnimationCompletionCriteria.logicallyComplete == AnimationCompletionCriteria.logicallyComplete &&
              Image.ResizingMode.stretch != Image.ResizingMode.tile &&
              checkIsView(coreModView) && checkIsView(shareLink) &&
              dlsym(rtldDefault, "$s7SwiftUI11AnyLocationCMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI13_OffsetEffectVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI13_TaskModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI18_TaskValueModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI18_AnimationModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI13_ZStackLayoutVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI21_ContentShapeModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI21_TraitWritingModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI24_TagTraitWritingModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI24_ForegroundStyleModifierVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI22_MatchedGeometryEffectVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI14OnMoveTraitKeyVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI14ZIndexTraitKeyVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI22LayoutPriorityTraitKeyVMn") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI3LogO013runtimeIssuesC0So9OS_os_logCvgZ") != nil &&
              dlsym(rtldDefault, "$sSo8NSWindowC7SwiftUIE10beginSheet7content17completionHandlerAbCE07HostingE14RepresentationCy_xGxyXE_yycSgtAC4ViewRzlF") != nil)

        // 32. CoreTransferable SwiftUI modifiers, Image(ImageResource) & ForEach.create ABI (APP-COTEDITOR-SWIFTUI-ABI-16)
        let transferItem = SampleTransferItem(id: 1, title: "Payload")
        let draggableRow = TableRow(transferItem).draggable(transferItem)
        let dropTable = Table(of: SampleTransferItem.self) {
            TableColumn(Text("Title")) { item in Text(item.title) }
        } rows: {
            ForEach([transferItem], id: \.id) { item in
                TableRow(item)
            }
            .dropDestination(for: SampleTransferItem.self) { _, _ in }
        }
        let c16View = Text("Transfer")
            .fileExporter(
                isPresented: exporterBinding,
                item: transferItem,
                contentTypes: [.json],
                defaultFilename: "item.json",
                onCompletion: { _ in },
                onCancellation: {}
            )
            .copyable([transferItem])
        if #available(macOS 26.0, *) {
            let dragView26 = Text("Drag26")
                .dragContainer(for: SampleTransferItem.self, in: ns.wrappedValue) { _ in [transferItem] }
                .dropDestination(for: SampleTransferItem.self, isEnabled: true) { _, _ in }
                .draggable(SampleTransferItem.self, containerNamespace: ns.wrappedValue) { transferItem }
                .draggable(SampleTransferItem.self, item: transferItem, containerNamespace: ns.wrappedValue)
            _ = checkIsView(dragView26)
        }
        let imgRes = ImageResource(name: "sample_icon", bundle: .main)
        let resImgView = Image(imgRes)
        _ = draggableRow
        check("c16_transferable_and_image_resource_views",
              checkIsView(dropTable) &&
              checkIsView(c16View) &&
              checkIsView(resImgView))
        check("c16_coretransferable_and_foreach_abi_symbols",
              dlsym(rtldDefault, "$s7SwiftUI15TableRowContentPAAE9draggableyQrqd__yXA16CoreTransferable0H0Rd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI15TableRowContentPAAE9draggableyQrqd__yXA16CoreTransferable0H0Rd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI22DynamicTableRowContentPAAE15dropDestination3for6actionAA08ModifiedF0VyxAA08OnInsertdE8ModifierVGqd__m_ySi_Sayqd__Gtct16CoreTransferable0P0Rd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE12fileExporter11isPresented4item12contentTypes15defaultFilename12onCompletion0M12CancellationQrAA7BindingVySbG_qd__SgSay22UniformTypeIdentifiers6UTTypeVGSSSgys6ResultOy10Foundation3URLVs5Error_pGcyyct16CoreTransferable0Z0Rd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE12fileExporter11isPresented4item12contentTypes15defaultFilename12onCompletion0M12CancellationQrAA7BindingVySbG_qd__SgSay22UniformTypeIdentifiers6UTTypeVGSSSgys6ResultOy10Foundation3URLVs5Error_pGcyyct16CoreTransferable0Z0Rd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE13dragContainer3for2in_Qrqd__m_AA9NamespaceV2IDVSgqd_0_SayAIs12IdentifiablePQyd__Gct16CoreTransferable0L0Rd__sALRd__7ElementQyd_0_Rsd__SlRd_0_s8SendableANRQr0_lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE13dragContainer3for2in_Qrqd__m_AA9NamespaceV2IDVSgqd_0_SayAIs12IdentifiablePQyd__Gct16CoreTransferable0L0Rd__sALRd__7ElementQyd_0_Rsd__SlRd_0_s8SendableANRQr0_lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE15dropDestination3for9isEnabled6actionQrqd__m_SbySayqd__G_AA11DropSessionVtct16CoreTransferable0M0Rd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE15dropDestination3for9isEnabled6actionQrqd__m_SbySayqd__G_AA11DropSessionVtct16CoreTransferable0M0Rd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE8copyableyQrSayqd__GyXA16CoreTransferable0F0Rd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE8copyableyQrSayqd__GyXA16CoreTransferable0F0Rd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE9draggable_18containerNamespace_Qrqd__m_AA0F0V2IDVSgqd__Sgyct16CoreTransferable0I0Rd__s12IdentifiableRd__s8SendableAHsANPRpd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE9draggable_18containerNamespace_Qrqd__m_AA0F0V2IDVSgqd__Sgyct16CoreTransferable0I0Rd__s12IdentifiableRd__s8SendableAHsANPRpd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE9draggable_4item18containerNamespaceQrqd__m_qd__SgyXAAA0G0V2IDVSgt16CoreTransferable0J0Rd__s12IdentifiableRd__s8SendableAJsAOPRpd__lF") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI4ViewPAAE9draggable_4item18containerNamespaceQrqd__m_qd__SgyXAAA0G0V2IDVSgt16CoreTransferable0J0Rd__s12IdentifiableRd__s8SendableAJsAOPRpd__lFQOMQ") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI5ImageVyAC21DeveloperToolsSupport0C8ResourceVcfC") != nil &&
              dlsym(rtldDefault, "$s7SwiftUI7ForEachVAAE6create_2id7contentACyxq_q0_Gx_s7KeyPathCy7ElementQzq_Gq0_AKctFZ") != nil)

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-SWIFTUI-ABI-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
