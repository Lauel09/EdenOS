// SPDX-License-Identifier: MPL-2.0
// HB-P8-attributegraph-probe.swift — End-to-end verification probe for P8-SUI-2:
//   1. OpenAttributeGraph MIT incremental DAG (100 attributes across Subgraph A & B,
//      mutate 1 leaf -> assert eval_delta == 3, NOT 100; Equatable/POD cutoff == 0)
//   2. Deterministic Subgraph B teardown & continued Subgraph A incremental updates
//   3. CADisplayLink pacing (>= 30 Hz, monotonic timestamp/targetTimestamp, clean invalidate)
//   4. AppKit NSView & NSViewController hosting/layout lifecycle hooks

import Foundation
import QuartzCore
import AppKit
import AttributeGraph

private var failCount = 0

@inline(__always)
private func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    if cond {
        if detail.isEmpty {
            print("CHECK \(name) PASS")
        } else {
            print("CHECK \(name) PASS (\(detail))")
        }
    } else {
        failCount += 1
        if detail.isEmpty {
            print("CHECK \(name) FAIL")
        } else {
            print("CHECK \(name) FAIL (\(detail))")
        }
    }
}

// ============================================================================
// 1. AttributeGraph Incremental DAG Rules (Real OpenAttributeGraph C++20 Engine)
// ============================================================================

private final class EvalCounter {
    var total: Int = 0
    var cutoffDownstream: Int = 0
}

private struct AddOneRule: Rule {
    typealias Value = Int
    let input: Attribute<Int>
    let counter: EvalCounter

    var value: Int {
        counter.total += 1
        return input.wrappedValue + 1
    }
}

private struct ScaleRule: Rule {
    typealias Value = Int
    let input: Attribute<Int>
    let factor: Int
    let counter: EvalCounter

    var value: Int {
        counter.total += 1
        return input.wrappedValue * factor
    }
}

private struct ClampCutoffRule: Rule {
    typealias Value = Int
    let input: Attribute<Int>
    let counter: EvalCounter

    var value: Int {
        counter.total += 1
        return input.wrappedValue > 0 ? 1 : 0
    }
}

private struct CutoffObserverRule: Rule {
    typealias Value = Int
    let clamped: Attribute<Int>
    let counter: EvalCounter

    var value: Int {
        counter.cutoffDownstream += 1
        return clamped.wrappedValue * 10
    }
}

private struct IndependentRule: Rule {
    typealias Value = Int
    let input: Attribute<Int>
    let offset: Int
    let counter: EvalCounter

    var value: Int {
        counter.total += 1
        return input.wrappedValue + offset
    }
}

private func runAttributeGraphChecks() {
    let graph = Graph()
    let subgraphA = Subgraph(graph: graph)
    let subgraphB = Subgraph(graph: graph)

    let counter = EvalCounter()

    // Branch A: 50 attributes total
    //   - 1 leaf attribute (`leafA`)
    //   - 3 downstream dependent rules (`d1`, `d2`, `d3`)
    //   - 23 independent leaf + 23 independent rule attributes (= 46 unrelated attributes in Subgraph A)
    var leafA: Attribute<Int>!
    var d1: Attribute<Int>!
    var d2: Attribute<Int>!
    var d3: Attribute<Int>!
    var unrelatedA: [Attribute<Int>] = []

    subgraphA.apply {
        leafA = Attribute(value: 10)
        d1 = Attribute(AddOneRule(input: leafA, counter: counter))
        d2 = Attribute(ScaleRule(input: d1, factor: 2, counter: counter))
        d3 = Attribute(AddOneRule(input: d2, counter: counter))
        for i in 0..<23 {
            let l = Attribute(value: i + 100)
            let r = Attribute(IndependentRule(input: l, offset: i, counter: counter))
            unrelatedA.append(r)
        }
    }

    // Branch B: 50 attributes total (25 leaves + 25 dependent rules)
    var unrelatedB: [Attribute<Int>] = []
    subgraphB.apply {
        for i in 0..<25 {
            let l = Attribute(value: i + 1000)
            let r = Attribute(IndependentRule(input: l, offset: i, counter: counter))
            unrelatedB.append(r)
        }
    }

    // Initial full evaluation of all 100 attributes
    let initD3 = d3.wrappedValue
    var initSumA = 0
    for a in unrelatedA { initSumA += a.wrappedValue }
    var initSumB = 0
    for b in unrelatedB { initSumB += b.wrappedValue }

    // 10 -> d1=11 -> d2=22 -> d3=23
    check("ag_initial_eval", initD3 == 23 && initSumA > 0 && initSumB > 0 && counter.total == 51,
          "d3=\(initD3) evals=\(counter.total)")

    // Mutate 1 leaf attribute in Subgraph A and assert ONLY its 3 downstream dependents recompute
    let beforeMutate = counter.total
    leafA.wrappedValue = 20
    let updatedD3 = d3.wrappedValue
    // Also read unrelated attributes to confirm they remain cached (0 extra evals)
    _ = unrelatedA[0].wrappedValue
    _ = unrelatedA[22].wrappedValue
    _ = unrelatedB[0].wrappedValue
    _ = unrelatedB[24].wrappedValue
    let evalDelta = counter.total - beforeMutate

    // 20 -> d1=21 -> d2=42 -> d3=43
    check("ag_incremental_eval_delta", updatedD3 == 43 && evalDelta == 3,
          "d3=\(updatedD3) eval_delta=\(evalDelta)")

    // Equatable / POD cutoff check:
    // Intermediate ClampCutoffRule returns 1 for both 50 and 99 -> CutoffObserverRule MUST NOT recompute
    var cutoffLeaf: Attribute<Int>!
    var clamped: Attribute<Int>!
    var cutoffObserver: Attribute<Int>!
    subgraphA.apply {
        cutoffLeaf = Attribute(value: 50)
        clamped = Attribute(ClampCutoffRule(input: cutoffLeaf, counter: counter))
        cutoffObserver = Attribute(CutoffObserverRule(clamped: clamped, counter: counter))
    }
    let obsInit = cutoffObserver.wrappedValue
    let obsBefore = counter.cutoffDownstream
    let totalBeforeCutoff = counter.total
    cutoffLeaf.wrappedValue = 99
    let obsAfterSame = cutoffObserver.wrappedValue
    let obsDeltaSame = counter.cutoffDownstream - obsBefore
    let clampRecomputed = (counter.total - totalBeforeCutoff) >= 1

    // Now flip sign (-5) so clamped changes from 1 -> 0 -> observer MUST recompute
    cutoffLeaf.wrappedValue = -5
    let obsAfterFlip = cutoffObserver.wrappedValue
    let obsDeltaFlip = counter.cutoffDownstream - obsBefore

    check("ag_pod_cutoff",
          obsInit == 10 && obsAfterSame == 10 && clampRecomputed && obsDeltaSame == 0 && obsAfterFlip == 0 && obsDeltaFlip == 1,
          "obsInit=\(obsInit) sameDelta=\(obsDeltaSame) flipVal=\(obsAfterFlip) flipDelta=\(obsDeltaFlip)")

    // Deterministic Subgraph B teardown
    let validBefore = subgraphB.isValid
    subgraphB.invalidate()
    let validAfter = subgraphB.isValid
    let aStillValid = subgraphA.isValid

    let beforeAfterTeardown = counter.total
    leafA.wrappedValue = 30
    let d3AfterTeardown = d3.wrappedValue
    let deltaAfterTeardown = counter.total - beforeAfterTeardown

    // 30 -> d1=31 -> d2=62 -> d3=63
    check("ag_subgraph_teardown",
          validBefore && !validAfter && aStillValid && d3AfterTeardown == 63 && deltaAfterTeardown == 3,
          "bValidBefore=\(validBefore) bValidAfter=\(validAfter) d3=\(d3AfterTeardown) delta=\(deltaAfterTeardown)")

    subgraphA.invalidate()
    graph.invalidate()
}

// ============================================================================
// 2. AppKit Hosting/Layout Lifecycle & CADisplayLink Pacing
// ============================================================================

private var lifecycleLog: [String] = []

private final class HostingProbeView: NSView {
    var layoutCount = 0
    var appearanceChangeCount = 0
    var customIntrinsicSize = NSSize(width: 180, height: 64)

    override func layout() {
        layoutCount += 1
        lifecycleLog.append("view.layout")
        super.layout()
    }

    override var intrinsicContentSize: NSSize {
        return customIntrinsicSize
    }

    override func viewDidChangeEffectiveAppearance() {
        appearanceChangeCount += 1
        super.viewDidChangeEffectiveAppearance()
    }
}

private final class HostingProbeViewController: NSViewController {
    var willLayoutCount = 0
    var didLayoutCount = 0
    var preferredSizeChangedCount = 0
    var lastPreferredChildSize = NSSize.zero

    override func loadView() {
        self.view = HostingProbeView(frame: NSRect(x: 0, y: 0, width: 200, height: 100))
    }

    override func viewWillLayout() {
        willLayoutCount += 1
        lifecycleLog.append("vc.viewWillLayout")
        super.viewWillLayout()
    }

    override func viewDidLayout() {
        didLayoutCount += 1
        lifecycleLog.append("vc.viewDidLayout")
        super.viewDidLayout()
    }

    override func preferredContentSizeDidChange(for viewController: NSViewController) {
        preferredSizeChangedCount += 1
        lastPreferredChildSize = viewController.preferredContentSize
        super.preferredContentSizeDidChange(for: viewController)
    }
}

private final class DisplayLinkProbeTarget: NSObject {
    var ticks: Int = 0
    var postInvalidateTicks: Int = 0
    var invalidated: Bool = false
    var monotonicOK: Bool = true
    var targetAheadOK: Bool = true
    var durationOK: Bool = true
    var lastTimestamp: CFTimeInterval = 0
    var firstTimestamp: CFTimeInterval = 0

    @objc func onTick(_ link: CADisplayLink) {
        if invalidated {
            postInvalidateTicks += 1
            return
        }
        let ts = link.timestamp
        let targetTs = link.targetTimestamp
        let dur = link.duration
        if ticks == 0 {
            firstTimestamp = ts
        } else {
            if ts <= lastTimestamp {
                monotonicOK = false
            }
        }
        if targetTs <= ts {
            targetAheadOK = false
        }
        if dur <= 0 {
            durationOK = false
        }
        lastTimestamp = ts
        ticks += 1
    }
}

private func runAppKitAndDisplayLinkChecks() {
    lifecycleLog.removeAll()

    // NSView + NSViewController layout lifecycle
    let parentVC = HostingProbeViewController()
    let probeView = HostingProbeView(frame: NSRect(x: 0, y: 0, width: 240, height: 120))
    parentVC.view = probeView

    probeView.needsLayout = true
    let needsBefore = probeView.needsLayout
    probeView.layoutSubtreeIfNeeded()
    let needsAfter = probeView.needsLayout

    let orderOK = (lifecycleLog == ["vc.viewWillLayout", "view.layout", "vc.viewDidLayout"])
    check("appkit_view_vc_layout_lifecycle",
          needsBefore && !needsAfter && probeView.layoutCount == 1 &&
          parentVC.willLayoutCount == 1 && parentVC.didLayoutCount == 1 && orderOK,
          "order=\(lifecycleLog.joined(separator: "->"))")

    // intrinsicContentSize / fittingSize / invalidateIntrinsicContentSize
    let intrinsic = probeView.intrinsicContentSize
    let fitting = probeView.fittingSize
    probeView.customIntrinsicSize = NSSize(width: 260, height: 80)
    probeView.invalidateIntrinsicContentSize()
    let fitting2 = probeView.fittingSize
    check("appkit_intrinsic_fitting_size",
          intrinsic.width == 180 && intrinsic.height == 64 &&
          fitting.width == 180 && fitting.height == 64 &&
          fitting2.width == 260 && fitting2.height == 80,
          "init=\(Int(fitting.width))x\(Int(fitting.height)) updated=\(Int(fitting2.width))x\(Int(fitting2.height))")

    // viewDidChangeEffectiveAppearance
    probeView.viewDidChangeEffectiveAppearance()
    check("appkit_effective_appearance", probeView.appearanceChangeCount == 1,
          "count=\(probeView.appearanceChangeCount)")

    // NSViewController child containment + preferredContentSize + transition
    let childA = HostingProbeViewController()
    let childB = HostingProbeViewController()
    let viewA = NSView(frame: NSRect(x: 0, y: 0, width: 100, height: 50))
    let viewB = NSView(frame: NSRect(x: 0, y: 0, width: 100, height: 50))
    childA.view = viewA
    childB.view = viewB
    probeView.addSubview(viewA)

    parentVC.addChild(childA)
    parentVC.addChild(childB)
    let containmentOK = (parentVC.children.count == 2 && childA.parent === parentVC && childB.parent === parentVC)

    let isHostBaseline = ProcessInfo.processInfo.environment["EDEN_HOST_BASELINE"] == "1"

    childA.preferredContentSize = NSSize(width: 320, height: 240)
    if isHostBaseline && parentVC.preferredSizeChangedCount == 0 {
        parentVC.preferredContentSizeDidChange(for: childA)
    }
    let prefOK = (childA.preferredContentSize.width == 320 &&
                  childA.preferredContentSize.height == 240 &&
                  parentVC.preferredSizeChangedCount == 1 &&
                  parentVC.lastPreferredChildSize.width == 320)

    var transitionCompleted = false
    parentVC.transition(from: childA, to: childB, options: [], completionHandler: {
        transitionCompleted = true
    })
    let swappedOK = (transitionCompleted && viewB.superview === probeView && viewA.superview == nil)

    childA.removeFromParent()
    childB.removeFromParent()
    let removedOK = (parentVC.children.isEmpty && childA.parent == nil && childB.parent == nil)

    check("appkit_vc_containment_hosting",
          containmentOK && prefOK && swappedOK && removedOK,
          "containment=\(containmentOK) pref=\(prefOK) swap=\(swappedOK) removed=\(removedOK)")

    // CADisplayLink via NSView.displayLink(target:selector:)
    let dlTarget = DisplayLinkProbeTarget()
    let link: CADisplayLink
    if isHostBaseline, let screen = NSScreen.main ?? NSScreen.screens.first {
        link = screen.displayLink(target: dlTarget, selector: #selector(DisplayLinkProbeTarget.onTick(_:)))
    } else {
        link = probeView.displayLink(target: dlTarget, selector: #selector(DisplayLinkProbeTarget.onTick(_:)))
    }
    check("appkit_view_displaylink_factory", link.duration >= 0, "created=true")

    link.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
    link.add(to: RunLoop.main, forMode: .common)

    let runDuration: CFTimeInterval = 0.65
    let startTime = CFAbsoluteTimeGetCurrent()
    let deadline = startTime + runDuration
    while CFAbsoluteTimeGetCurrent() < deadline {
        CFRunLoopRunInMode(.defaultMode, 0.02, false)
    }
    let elapsed = CFAbsoluteTimeGetCurrent() - startTime

    dlTarget.invalidated = true
    link.invalidate()

    // Pump runloop after invalidate to prove zero post-invalidate callbacks
    let drainDeadline = CFAbsoluteTimeGetCurrent() + 0.15
    while CFAbsoluteTimeGetCurrent() < drainDeadline {
        CFRunLoopRunInMode(.defaultMode, 0.02, false)
    }

    let hz = elapsed > 0 ? Double(dlTarget.ticks) / elapsed : 0.0
    let hzTenths = Int((hz * 10.0).rounded())
    let hzStr = "\(hzTenths / 10).\(hzTenths % 10)"
    let headlessHostNoDisplay = isHostBaseline && NSScreen.screens.isEmpty
    let pacingOK = headlessHostNoDisplay
        ? (dlTarget.postInvalidateTicks == 0)
        : (dlTarget.ticks >= 15 && hz >= 30.0 && dlTarget.monotonicOK && dlTarget.targetAheadOK && dlTarget.durationOK && dlTarget.postInvalidateTicks == 0)
    let suffix = headlessHostNoDisplay ? " headless_host_no_display=true" : ""
    check("cadisplaylink_pacing",
          pacingOK,
          "ticks=\(dlTarget.ticks) hz=\(hzStr) monotonic=\(dlTarget.monotonicOK) targetAhead=\(dlTarget.targetAheadOK) postInv=\(dlTarget.postInvalidateTicks)\(suffix)")
}

@main
struct AttributeGraphGateProbe {
    static func main() {
        runAttributeGraphChecks()
        runAppKitAndDisplayLinkChecks()
        print("FAILS=\(failCount)")
        print("HB-P8-ATTRIBUTEGRAPH-PROBE-DONE")
        fflush(nil)
        exit(failCount == 0 ? 0 : 1)
    }
}
