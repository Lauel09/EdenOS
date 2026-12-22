// SPDX-License-Identifier: MPL-2.0
// Host macOS vs EdenOS Combine Merge differential oracle apitest for CotEditor 7.2.1.
// Covers Publishers.Merge, Merge3..Merge8, MergeMany, Publisher.merge(with:),
// backpressure/demand, failure cancellation, downstream cancel(), and Equatable.

import Combine
import Foundation

private var checkCount = 0
private var failCount = 0

private func emitCheck(_ key: String, _ actual: String, expected: String) {
    checkCount += 1
    let ok = (actual == expected)
    if !ok { failCount += 1 }
    print("CHECK \(key): \(actual)")
    if !ok {
        print("FAIL \(key): expected='\(expected)' actual='\(actual)'")
    }
}

private enum MergeTestError: Error, Equatable, CustomStringConvertible {
    case boom(Int)
    var description: String {
        switch self {
        case .boom(let n): return "boom(\(n))"
        }
    }
}

private func completionString<F: Error>(_ c: Subscribers.Completion<F>?) -> String {
    guard let c = c else { return "none" }
    switch c {
    case .finished: return "finished"
    case .failure(let e): return "failure:\(e)"
    }
}

/// Custom subscriber for testing explicit Subscribers.Demand backpressure and cancellation.
private final class DemandProbeSubscriber<Input, Failure: Error>: Subscriber {
    let combineIdentifier = CombineIdentifier()
    var subscription: Subscription?
    var received: [Input] = []
    var completion: Subscribers.Completion<Failure>?
    let initialDemand: Subscribers.Demand
    let perReceiveDemand: Subscribers.Demand

    init(initialDemand: Subscribers.Demand, perReceiveDemand: Subscribers.Demand = .none) {
        self.initialDemand = initialDemand
        self.perReceiveDemand = perReceiveDemand
    }

    func receive(subscription: Subscription) {
        self.subscription = subscription
        if initialDemand > .none {
            subscription.request(initialDemand)
        }
    }

    func receive(_ input: Input) -> Subscribers.Demand {
        received.append(input)
        return perReceiveDemand
    }

    func receive(completion: Subscribers.Completion<Failure>) {
        self.completion = completion
        self.subscription = nil
    }

    func requestMore(_ demand: Subscribers.Demand) {
        subscription?.request(demand)
    }

    func cancel() {
        subscription?.cancel()
        subscription = nil
    }
}

@main
struct AppCotEditorCombineMergeTest {
    static func main() {
        testMerge2AndMethod()
        testMerge3Through8()
        testMergeMany()
        testBackpressureAndDemand()
        testFailurePropagationAndCancellation()
        testDownstreamCancel()
        testEquatable()

        print("CHECKS=\(checkCount)")
        print("FAILS=\(failCount)")
        print("HB-APP-COTEDITOR-COMBINE-PROBE-DONE")
        exit(failCount == 0 ? 0 : 1)
    }

    // 1. Publishers.Merge<A, B> + Publisher.merge(with:)
    static func testMerge2AndMethod() {
        let s1 = PassthroughSubject<Int, Never>()
        let s2 = PassthroughSubject<Int, Never>()
        var vals: [Int] = []
        var comp: Subscribers.Completion<Never>?

        let merged = Publishers.Merge(s1, s2)
        let bag = merged.sink(
            receiveCompletion: { comp = $0 },
            receiveValue: { vals.append($0) }
        )

        s1.send(1)
        s2.send(2)
        s1.send(3)
        s1.send(completion: .finished)
        let compAfterOne = completionString(comp)
        s2.send(4)
        s2.send(completion: .finished)
        let compAfterBoth = completionString(comp)
        _ = bag

        emitCheck("merge2_values", vals.map(String.init).joined(separator: ","), expected: "1,2,3,4")
        emitCheck("merge2_comp_after_one", compAfterOne, expected: "none")
        emitCheck("merge2_comp_after_both", compAfterBoth, expected: "finished")

        // Heterogeneous Publisher.merge(with:) -> Publishers.Merge<Self, P>
        let pA = Just("alpha")
        let pB = ["beta", "gamma"].publisher
        let mAB: Publishers.Merge<Just<String>, Publishers.Sequence<[String], Never>> = pA.merge(with: pB)
        var sVals: [String] = []
        var sComp: Subscribers.Completion<Never>?
        let bag2 = mAB.sink(
            receiveCompletion: { sComp = $0 },
            receiveValue: { sVals.append($0) }
        )
        _ = bag2
        emitCheck("merge_with_hetero_values", sVals.joined(separator: ","), expected: "alpha,beta,gamma")
        emitCheck("merge_with_hetero_comp", completionString(sComp), expected: "finished")

        // Homogeneous Publisher.merge(with: Self) -> Publishers.MergeMany<Self>
        let h1 = PassthroughSubject<Int, Never>()
        let h2 = PassthroughSubject<Int, Never>()
        let mHomo: Publishers.MergeMany<PassthroughSubject<Int, Never>> = h1.merge(with: h2)
        var hVals: [Int] = []
        var hComp: Subscribers.Completion<Never>?
        let bag3 = mHomo.sink(
            receiveCompletion: { hComp = $0 },
            receiveValue: { hVals.append($0) }
        )
        h2.send(20)
        h1.send(10)
        h1.send(completion: .finished)
        h2.send(completion: .finished)
        _ = bag3
        emitCheck("merge_with_homo_values", hVals.map(String.init).joined(separator: ","), expected: "20,10")
        emitCheck("merge_with_homo_comp", completionString(hComp), expected: "finished")
    }

    // 2. Publishers.Merge3 .. Publishers.Merge8 (including CotEditor's Merge7)
    static func testMerge3Through8() {
        // Merge3
        let s3 = (0..<3).map { _ in PassthroughSubject<Int, Never>() }
        var v3: [Int] = []
        var c3: Subscribers.Completion<Never>?
        let b3 = Publishers.Merge3(s3[0], s3[1], s3[2]).sink(
            receiveCompletion: { c3 = $0 },
            receiveValue: { v3.append($0) }
        )
        s3[2].send(3); s3[0].send(1); s3[1].send(2)
        s3[0].send(completion: .finished); s3[1].send(completion: .finished)
        let c3Mid = completionString(c3)
        s3[2].send(completion: .finished)
        _ = b3
        emitCheck("merge3_values", v3.map(String.init).joined(separator: ","), expected: "3,1,2")
        emitCheck("merge3_comp_mid", c3Mid, expected: "none")
        emitCheck("merge3_comp_end", completionString(c3), expected: "finished")

        // Merge4
        var v4: [Int] = []
        let b4 = Publishers.Merge4(Just(1), Just(2), Just(3), Just(4)).sink { v4.append($0) }
        _ = b4
        emitCheck("merge4_sum", "\(v4.reduce(0, +)):\(v4.count)", expected: "10:4")

        // Merge5
        var v5: [Int] = []
        let b5 = Publishers.Merge5(Just(1), Just(2), Just(3), Just(4), Just(5)).sink { v5.append($0) }
        _ = b5
        emitCheck("merge5_sum", "\(v5.reduce(0, +)):\(v5.count)", expected: "15:5")

        // Merge6
        var v6: [Int] = []
        let b6 = Publishers.Merge6(Just(1), Just(2), Just(3), Just(4), Just(5), Just(6)).sink { v6.append($0) }
        _ = b6
        emitCheck("merge6_sum", "\(v6.reduce(0, +)):\(v6.count)", expected: "21:6")

        // Merge7 (explicitly required by CotEditor 7.2.1)
        let s7 = (0..<7).map { _ in PassthroughSubject<Int, Never>() }
        var v7: [Int] = []
        var c7: Subscribers.Completion<Never>?
        let m7 = Publishers.Merge7(s7[0], s7[1], s7[2], s7[3], s7[4], s7[5], s7[6])
        let b7 = m7.sink(
            receiveCompletion: { c7 = $0 },
            receiveValue: { v7.append($0) }
        )
        for i in 0..<7 {
            s7[i].send((i + 1) * 10)
        }
        for i in 0..<6 {
            s7[i].send(completion: .finished)
        }
        let c7BeforeLast = completionString(c7)
        s7[6].send(77)
        s7[6].send(completion: .finished)
        _ = b7
        emitCheck("merge7_values", v7.map(String.init).joined(separator: ","), expected: "10,20,30,40,50,60,70,77")
        emitCheck("merge7_comp_before_last", c7BeforeLast, expected: "none")
        emitCheck("merge7_comp_end", completionString(c7), expected: "finished")

        // Merge8 via chained merge(with:)
        var v8: [Int] = []
        let b8 = Publishers.Merge7(Just(1), Just(2), Just(3), Just(4), Just(5), Just(6), Just(7))
            .merge(with: Just(8))
            .sink { v8.append($0) }
        _ = b8
        emitCheck("merge8_sum", "\(v8.reduce(0, +)):\(v8.count)", expected: "36:8")
    }

    // 3. Publishers.MergeMany (empty, single, multi-element, sequence init, variadic init, merge(with:))
    static func testMergeMany() {
        // Empty sequence -> immediate .finished, 0 values
        let emptySubjects: [PassthroughSubject<Int, Never>] = []
        var eVals: [Int] = []
        var eComp: Subscribers.Completion<Never>?
        let bEmpty = Publishers.MergeMany(emptySubjects).sink(
            receiveCompletion: { eComp = $0 },
            receiveValue: { eVals.append($0) }
        )
        _ = bEmpty
        emitCheck("mergemany_empty_count", "\(eVals.count)", expected: "0")
        emitCheck("mergemany_empty_comp", completionString(eComp), expected: "finished")

        // Single element
        var sVals: [Int] = []
        var sComp: Subscribers.Completion<Never>?
        let bSingle = Publishers.MergeMany([Just(42)]).sink(
            receiveCompletion: { sComp = $0 },
            receiveValue: { sVals.append($0) }
        )
        _ = bSingle
        emitCheck("mergemany_single_values", sVals.map(String.init).joined(separator: ","), expected: "42")
        emitCheck("mergemany_single_comp", completionString(sComp), expected: "finished")

        // Multi-element sequence init + variadic init + merge(with:)
        let m1 = PassthroughSubject<String, Never>()
        let m2 = PassthroughSubject<String, Never>()
        let m3 = PassthroughSubject<String, Never>()
        let m4 = PassthroughSubject<String, Never>()
        var mVals: [String] = []
        var mComp: Subscribers.Completion<Never>?
        let many = Publishers.MergeMany([m1, m2, m3]).merge(with: m4)
        let bMany = many.sink(
            receiveCompletion: { mComp = $0 },
            receiveValue: { mVals.append($0) }
        )
        m3.send("c")
        m1.send("a")
        m4.send("d")
        m2.send("b")
        m1.send(completion: .finished)
        m2.send(completion: .finished)
        m3.send(completion: .finished)
        let mCompMid = completionString(mComp)
        m4.send("d2")
        m4.send(completion: .finished)
        _ = bMany
        emitCheck("mergemany_multi_values", mVals.joined(separator: ","), expected: "c,a,d,b,d2")
        emitCheck("mergemany_multi_comp_mid", mCompMid, expected: "none")
        emitCheck("mergemany_multi_comp_end", completionString(mComp), expected: "finished")

        // Variadic init
        var varVals: [Int] = []
        let bVar = Publishers.MergeMany(Just(7), Just(8), Just(9)).sink { varVals.append($0) }
        _ = bVar
        emitCheck("mergemany_variadic_sum", "\(varVals.reduce(0, +)):\(varVals.count)", expected: "24:3")
    }

    // 4. Backpressure / Subscribers.Demand
    static func testBackpressureAndDemand() {
        let a = PassthroughSubject<Int, Never>()
        let b = PassthroughSubject<Int, Never>()
        let sub = DemandProbeSubscriber<Int, Never>(initialDemand: .max(2))
        Publishers.Merge(a, b).subscribe(sub)

        a.send(1)
        b.send(2)
        // Demand is now 0; subsequent emissions must NOT be delivered until more demand is requested.
        a.send(3)
        b.send(4)
        let afterInitial = sub.received.map(String.init).joined(separator: ",")

        sub.requestMore(.max(1))
        let afterPlus1 = sub.received.map(String.init).joined(separator: ",")

        // Finish both upstreams while 1 item (4) is still buffered -> must not finish yet.
        a.send(completion: .finished)
        b.send(completion: .finished)
        let compWhileBuffered = completionString(sub.completion)

        sub.requestMore(.max(2))
        let afterDrain = sub.received.map(String.init).joined(separator: ",")
        let compAfterDrain = completionString(sub.completion)

        emitCheck("demand_after_initial2", afterInitial, expected: "1,2")
        emitCheck("demand_after_plus1", afterPlus1, expected: "1,2,3")
        emitCheck("demand_comp_while_buffered", compWhileBuffered, expected: "none")
        emitCheck("demand_after_drain", afterDrain, expected: "1,2,3,4")
        emitCheck("demand_comp_after_drain", compAfterDrain, expected: "finished")

        // Synchronous sequence backpressure: request 1 at a time via perReceiveDemand
        let seqSub = DemandProbeSubscriber<Int, Never>(initialDemand: .max(1), perReceiveDemand: .max(1))
        Publishers.Merge([10, 20].publisher, [30, 40].publisher).subscribe(seqSub)
        emitCheck("demand_sync_reentrant_sum", "\(seqSub.received.reduce(0, +)):\(seqSub.received.count)", expected: "100:4")
        emitCheck("demand_sync_reentrant_comp", completionString(seqSub.completion), expected: "finished")
    }

    // 5. Failure propagation & immediate cancellation of remaining upstreams
    static func testFailurePropagationAndCancellation() {
        let s1 = PassthroughSubject<Int, MergeTestError>()
        let s2 = PassthroughSubject<Int, MergeTestError>()
        let s3 = PassthroughSubject<Int, MergeTestError>()
        var cancelled = [false, false, false]
        var vals: [Int] = []
        var comp: Subscribers.Completion<MergeTestError>?

        let p1 = s1.handleEvents(receiveCancel: { cancelled[0] = true })
        let p2 = s2.handleEvents(receiveCancel: { cancelled[1] = true })
        let p3 = s3.handleEvents(receiveCancel: { cancelled[2] = true })

        let bag = Publishers.Merge3(p1, p2, p3).sink(
            receiveCompletion: { comp = $0 },
            receiveValue: { vals.append($0) }
        )

        s1.send(1)
        s2.send(completion: .failure(.boom(99)))
        // Emissions after failure must be ignored.
        s1.send(2)
        s3.send(3)
        s1.send(completion: .finished)
        s3.send(completion: .failure(.boom(100)))
        _ = bag

        emitCheck("failure_values", vals.map(String.init).joined(separator: ","), expected: "1")
        emitCheck("failure_comp", completionString(comp), expected: "failure:boom(99)")
        emitCheck("failure_cancelled_others", "\(cancelled[0]),\(cancelled[2])", expected: "true,true")
    }

    // 6. Downstream cancel() cancels all active upstreams
    static func testDownstreamCancel() {
        let s1 = PassthroughSubject<Int, Never>()
        let s2 = PassthroughSubject<Int, Never>()
        let s3 = PassthroughSubject<Int, Never>()
        var cancelCount = 0
        var vals: [Int] = []
        var comp: Subscribers.Completion<Never>?

        let p1 = s1.handleEvents(receiveCancel: { cancelCount += 1 })
        let p2 = s2.handleEvents(receiveCancel: { cancelCount += 1 })
        let p3 = s3.handleEvents(receiveCancel: { cancelCount += 1 })

        let bag = Publishers.MergeMany([p1, p2, p3]).sink(
            receiveCompletion: { comp = $0 },
            receiveValue: { vals.append($0) }
        )

        s1.send(11)
        bag.cancel()
        s1.send(22)
        s2.send(33)
        s3.send(completion: .finished)

        emitCheck("cancel_values", vals.map(String.init).joined(separator: ","), expected: "11")
        emitCheck("cancel_comp", completionString(comp), expected: "none")
        emitCheck("cancel_upstream_count", "\(cancelCount)", expected: "3")
    }

    // 7. Equatable conformances
    static func testEquatable() {
        let eq2 = (Publishers.Merge(Just(1), Just(2)) == Publishers.Merge(Just(1), Just(2)))
        let neq2 = (Publishers.Merge(Just(1), Just(2)) == Publishers.Merge(Just(1), Just(3)))
        let eq7 = (
            Publishers.Merge7(Just(1), Just(2), Just(3), Just(4), Just(5), Just(6), Just(7))
            == Publishers.Merge7(Just(1), Just(2), Just(3), Just(4), Just(5), Just(6), Just(7))
        )
        let eqMany = (Publishers.MergeMany([Just(1), Just(2)]) == Publishers.MergeMany(Just(1), Just(2)))
        emitCheck("equatable_checks", "\(eq2),\(neq2),\(eq7),\(eqMany)", expected: "true,false,true,true")
    }
}
