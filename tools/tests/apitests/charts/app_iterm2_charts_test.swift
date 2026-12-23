// SPDX-License-Identifier: MPL-2.0
// app_iterm2_charts_test.swift — macOS-clean differential parity probe for Charts.framework (APP-ITERM2-CHARTS-1).

import Charts
import CoreGraphics
import Foundation
import SwiftUI

private var totalChecks = 0
private var totalFails = 0

private func check(_ key: String, _ ok: Bool, _ detail: String) {
    totalChecks += 1
    if ok {
        print("CHECK \(key): PASS \(detail)")
    } else {
        totalFails += 1
        print("CHECK \(key): FAIL \(detail)")
    }
}

private func isPlottableType<T: Plottable>(_ type: T.Type) -> Bool {
    return true
}

private func isChartContentType<T: ChartContent>(_ type: T.Type) -> Bool {
    return true
}

private func isAxisContentType<T: AxisContent>(_ type: T.Type) -> Bool {
    return true
}

private func isAxisMarkType<T: AxisMark>(_ type: T.Type) -> Bool {
    return true
}

private func isViewType<T: View>(_ type: T.Type) -> Bool {
    return true
}

@main
struct AppIterm2ChartsTest {
    static func main() {
        // 1. Plottable conformances (Double & Int)
        let doubleOk = isPlottableType(Double.self)
        let intOk = isPlottableType(Int.self)
        let dPrim = (42.5 as Double).primitivePlottable
        let iPrim = (7 as Int).primitivePlottable
        let dRound = Double(primitivePlottable: dPrim) == 42.5
        let iRound = Int(primitivePlottable: iPrim) == 7
        check("plottable_double_int", doubleOk && intOk && dRound && iRound, "double=42.5 int=7")

        // 2. PlottableValue construction for Double and Int
        let pvDouble = PlottableValue.value("X", 10.0)
        let pvInt = PlottableValue.value("Y", 3)
        check(
            "plottable_value_types",
            type(of: pvDouble) == PlottableValue<Double>.self && type(of: pvInt) == PlottableValue<Int>.self,
            "double_and_int"
        )

        // 3. RectangleMark & ChartContent modifiers (foregroundStyle)
        let rectMark = RectangleMark(
            xStart: .value("Start", 0.0),
            xEnd: .value("End", 10.0),
            yStart: .value("Low", 0),
            yEnd: .value("High", 5)
        )
        let styledRectOk: Bool = {
            func style2D<C: ChartContent>(_ c: C) -> some ChartContent {
                c.foregroundStyle(Color.blue)
            }
            let styled = style2D(rectMark)
            return isChartContentType(type(of: styled))
        }()
        check(
            "rectangle_mark_foreground_style",
            isChartContentType(type(of: rectMark)) && styledRectOk,
            "chart_content=true"
        )

        // 4. RuleMark & lineStyle / foregroundStyle
        let ruleMark = RuleMark(
            x: .value("Cursor", 5.0),
            yStart: CGFloat(0.0),
            yEnd: CGFloat(100.0)
        )
        let styledRuleOk: Bool = {
            func styleRule<C: ChartContent>(_ c: C) -> some ChartContent {
                c.lineStyle(StrokeStyle(lineWidth: 2.0, dash: [4.0, 2.0]))
                    .foregroundStyle(Color.red)
            }
            let styled = styleRule(ruleMark)
            return isChartContentType(type(of: styled))
        }()
        check(
            "rule_mark_line_style",
            isChartContentType(type(of: ruleMark)) && styledRuleOk,
            "chart_content=true"
        )

        // 5. SwiftUI.ForEach : ChartContent conditional conformance
        let forEachConforms = isChartContentType(ForEach<[Int], Int, RuleMark>.self)
        check("foreach_chart_content", forEachConforms, "conforms=true")

        // 6. Chart<Content> with multi-child ChartContentBuilder (exercises BuilderPair : ChartContent)
        let chart = Chart {
            RectangleMark(
                xStart: .value("Start", 0.0),
                xEnd: .value("End", 10.0),
                yStart: .value("Y0", 0),
                yEnd: .value("Y1", 4)
            )
            .foregroundStyle(Color.green)

            RuleMark(x: .value("Now", 5.0), yStart: nil, yEnd: nil)
                .lineStyle(StrokeStyle(lineWidth: 1.5))
        }
        check("chart_view_conformance", isViewType(type(of: chart)), "view=true")

        // 7. Axis presets, positions, values, tick length, label orientation & collision resolution
        let preset = AxisMarkPreset.automatic
        let position = AxisMarkPosition.automatic
        let values = AxisMarkValues.automatic
        let tickLen = AxisTick.Length.automatic
        let orient = AxisValueLabelOrientation.automatic
        let collision = AxisValueLabelCollisionResolution.automatic
        check(
            "axis_enums_automatic",
            type(of: preset) == AxisMarkPreset.self
                && type(of: position) == AxisMarkPosition.self
                && type(of: values) == AxisMarkValues.self
                && type(of: tickLen) == AxisTick.Length.self
                && type(of: orient) == AxisValueLabelOrientation.self
                && type(of: collision) == AxisValueLabelCollisionResolution.self,
            "all_automatic=true"
        )

        // 8. AxisGridLine, AxisTick, AxisValueLabel conformances
        let gridLine = AxisGridLine()
        let tick = AxisTick(centered: nil, length: .automatic, stroke: nil)
        let label = AxisValueLabel(
            centered: nil,
            anchor: nil,
            multiLabelAlignment: nil,
            collisionResolution: .automatic,
            offsetsMarks: nil,
            orientation: .automatic,
            horizontalSpacing: nil,
            verticalSpacing: nil
        ) {
            Text("t")
        }
        check(
            "axis_marks_components",
            isAxisMarkType(type(of: gridLine))
                && isAxisMarkType(type(of: tick))
                && isAxisMarkType(type(of: label)),
            "grid_tick_label=true"
        )

        // 9. AxisMarks with AxisMarkBuilder (exercises BuilderPair : AxisMark and AxisValue.as(_:))
        let axisMarks = AxisMarks(preset: .automatic, position: .automatic, values: .automatic) { value in
            AxisGridLine()
            AxisTick(length: .automatic)
            AxisValueLabel(
                collisionResolution: .automatic,
                orientation: .automatic
            ) {
                if let d = value.as(Double.self) {
                    Text("\(Int(d))")
                } else {
                    Text("-")
                }
            }
        }
        check("axis_marks_content", isAxisContentType(type(of: axisMarks)), "axis_content=true")

        // 10. View.chartXAxis(content:) modifier
        let withXAxis = chart.chartXAxis {
            AxisMarks(preset: .automatic, position: .automatic, values: .automatic) { value in
                AxisGridLine()
                AxisTick(length: .automatic)
                AxisValueLabel(collisionResolution: .automatic, orientation: .automatic) {
                    if let n = value.as(Int.self) {
                        Text("\(n)")
                    } else {
                        Text("0")
                    }
                }
            }
        }
        check("view_chart_x_axis", isViewType(type(of: withXAxis)), "view=true")

        // 11. View.chartOverlay(alignment:content:) + ChartProxy.position(forX:)
        let withOverlay = withXAxis.chartOverlay(alignment: .center) { (proxy: ChartProxy) in
            let _: CGFloat? = proxy.position(forX: 5.0)
            let _: CGFloat? = proxy.position(forX: 2)
            return EmptyView()
        }
        check("view_chart_overlay_proxy", isViewType(type(of: withOverlay)), "view=true")

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-ITERM2-CHARTS-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
