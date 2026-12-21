// SPDX-License-Identifier: MPL-2.0
// HB-P8-combine-observation-probe.swift
// Unmodified stock-MacOSX.sdk binary ABI probe for libswiftObservation.dylib
// and Combine.framework on EdenOS (arm64 + amd64).

import Combine
import Dispatch
import Foundation
import Observation

private var fails = 0

private func check(_ name: String, _ condition: Bool, _ detail: String = "") {
    if condition {
        print("CHECK \(name) PASS")
    } else {
        fails += 1
        print("CHECK \(name) FAIL \(detail)")
    }
    fflush(nil)
}

private enum ProbeError: Error, Equatable {
    case expectedFailure(Int)
}

@available(macOS 14.0, *)
@Observable
final class CounterModel {
    var tracked: Int = 0
    var untracked: String = "initial"
    @ObservationIgnored var ignored: Int = 0
}

final class LegacyViewModel: ObservableObject {
    @Published var count: Int = 10
    @Published var label: String = "start"
}

private func pumpMainRunLoop(until condition: () -> Bool, timeoutSeconds: Double) -> Bool {
    let deadlineNs = DispatchTime.now().uptimeNanoseconds + UInt64(timeoutSeconds * 1_000_000_000.0)
    while !condition() && DispatchTime.now().uptimeNanoseconds < deadlineNs {
        CFRunLoopRunInMode(CFRunLoopMode.defaultMode, 0.01, false)
    }
    return condition()
}

@available(macOS 14.0, *)
private func testObservation() {
    let model = CounterModel()
    var onChangeCalls = 0

    let observedInitial = withObservationTracking {
        return model.tracked
    } onChange: {
        onChangeCalls += 1
    }

    check("obs_initial_read", observedInitial == 0, "got=\(observedInitial)")

    // Mutating untracked and @ObservationIgnored properties MUST NOT fire onChange
    model.untracked = "changed_untracked"
    model.ignored = 99
    check("obs_untracked_no_fire", onChangeCalls == 0, "calls=\(onChangeCalls)")

    // Mutating tracked property MUST fire onChange exactly once
    model.tracked = 1
    check("obs_tracked_fires_once", onChangeCalls == 1, "calls=\(onChangeCalls)")

    // Subsequent mutation without re-registering tracking MUST NOT fire again
    model.tracked = 2
    check("obs_oneshot_no_refire", onChangeCalls == 1, "calls=\(onChangeCalls)")

    // Re-arming tracking observes the new value and fires on next mutation
    var rearmedFires = 0
    let secondRead = withObservationTracking {
        return model.tracked
    } onChange: {
        rearmedFires += 1
    }
    model.tracked = 3
    check("obs_rearm_and_fire", secondRead == 2 && rearmedFires == 1,
          "read=\(secondRead) fires=\(rearmedFires)")
}

private func testObservableObjectPublished() {
    let vm = LegacyViewModel()
    var willChangeCount = 0
    var willChangeSawOldValue = false
    var publishedValues: [Int] = []
    var cancellables = Set<AnyCancellable>()

    vm.objectWillChange
        .sink {
            willChangeCount += 1
            if willChangeCount == 1 && vm.count == 10 {
                willChangeSawOldValue = true
            }
        }
        .store(in: &cancellables)

    vm.$count
        .sink { value in
            publishedValues.append(value)
        }
        .store(in: &cancellables)

    vm.count = 20
    vm.count = 30
    vm.label = "updated"

    check("combine_observable_object_will_change",
          willChangeCount == 3 && willChangeSawOldValue,
          "count=\(willChangeCount) oldVal=\(willChangeSawOldValue)")
    check("combine_published_stream",
          publishedValues == [10, 20, 30],
          "values=\(publishedValues)")

    cancellables.removeAll()
    vm.count = 40
    check("combine_published_cancelled",
          publishedValues == [10, 20, 30] && willChangeCount == 3,
          "values=\(publishedValues) willChange=\(willChangeCount)")
}

private func testSubjects() {
    // 1. PassthroughSubject values + finished + post-completion suppression
    let pt = PassthroughSubject<Int, ProbeError>()
    var ptValues: [Int] = []
    var ptFinished = false
    let c1 = pt.sink(
        receiveCompletion: { comp in
            if case .finished = comp { ptFinished = true }
        },
        receiveValue: { ptValues.append($0) }
    )
    pt.send(1)
    pt.send(2)
    pt.send(completion: .finished)
    pt.send(3) // Must be suppressed after completion
    c1.cancel()
    check("combine_passthrough_finish",
          ptValues == [1, 2] && ptFinished,
          "values=\(ptValues) finished=\(ptFinished)")

    // 2. PassthroughSubject error propagation
    let errPt = PassthroughSubject<String, ProbeError>()
    var gotError: ProbeError?
    let c2 = errPt.sink(
        receiveCompletion: { comp in
            if case .failure(let e) = comp { gotError = e }
        },
        receiveValue: { _ in }
    )
    errPt.send(completion: .failure(.expectedFailure(42)))
    c2.cancel()
    check("combine_passthrough_error",
          gotError == .expectedFailure(42),
          "err=\(String(describing: gotError))")

    // 3. CurrentValueSubject initial + updates + completion
    let cv = CurrentValueSubject<Int, Never>(100)
    var cvValues: [Int] = []
    var cvDone = false
    let c3 = cv.sink(
        receiveCompletion: { comp in
            if case .finished = comp { cvDone = true }
        },
        receiveValue: { cvValues.append($0) }
    )
    cv.send(200)
    cv.value = 300
    cv.send(completion: .finished)
    cv.send(400)
    c3.cancel()
    check("combine_current_value_subject",
          cvValues == [100, 200, 300] && cvDone && cv.value == 300,
          "values=\(cvValues) done=\(cvDone) val=\(cv.value)")
}

private func testOperatorsAndSchedulers() {
    // Synchronous operator pipeline: map, filter, removeDuplicates, combineLatest
    let left = PassthroughSubject<Int, Never>()
    let right = PassthroughSubject<String, Never>()
    var combined: [String] = []

    let syncCancel = left
        .map { $0 * 2 }
        .filter { $0 >= 4 }
        .removeDuplicates()
        .combineLatest(right)
        .map { "\($0)-\($1)" }
        .sink { combined.append($0) }

    left.send(1)       // *2 = 2 (filtered out)
    left.send(2)       // *2 = 4 (kept)
    right.send("a")    // emits "4-a"
    left.send(2)       // *2 = 4 (duplicate removed)
    left.send(3)       // *2 = 6 -> emits "6-a"
    right.send("b")    // emits "6-b"
    syncCancel.cancel()
    left.send(4)       // cancelled -> must not emit

    check("combine_sync_operators",
          combined == ["4-a", "6-a", "6-b"],
          "combined=\(combined)")

    // Async scheduler pipeline: debounce(for:scheduler: DispatchQueue.main) + receive(on: DispatchQueue.main)
    let debouncedInput = PassthroughSubject<Int, Never>()
    var debouncedOut: [Int] = []
    var deliveredOnMain = true

    let asyncCancel = debouncedInput
        .debounce(for: .milliseconds(40), scheduler: DispatchQueue.main)
        .receive(on: DispatchQueue.main)
        .sink { val in
            if !Thread.isMainThread {
                deliveredOnMain = false
            }
            debouncedOut.append(val)
        }

    // Burst 1: 10, 11, 12 rapidly -> only 12 should survive debounce
    debouncedInput.send(10)
    debouncedInput.send(11)
    debouncedInput.send(12)

    let gotFirst = pumpMainRunLoop(until: { debouncedOut.count >= 1 }, timeoutSeconds: 5.0)

    // Burst 2: 20, 21 rapidly -> only 21 should survive debounce
    debouncedInput.send(20)
    debouncedInput.send(21)

    let gotSecond = pumpMainRunLoop(until: { debouncedOut.count >= 2 }, timeoutSeconds: 5.0)

    // Explicit cancellation teardown
    asyncCancel.cancel()
    debouncedInput.send(99)
    _ = pumpMainRunLoop(until: { false }, timeoutSeconds: 0.12)

    check("combine_debounce_receive_on_main",
          gotFirst && gotSecond && deliveredOnMain && debouncedOut == [12, 21],
          "out=\(debouncedOut) main=\(deliveredOnMain) got1=\(gotFirst) got2=\(gotSecond)")
}

@available(macOS 14.0, *)
private func testConcurrentStress() {
    let stressSubject = PassthroughSubject<Int, Never>()
    let lock = NSLock()
    var mainDeliveredCount = 0
    var mainDeliveredSum = 0
    var allOnMain = true

    let cancellable = stressSubject
        .receive(on: DispatchQueue.main)
        .sink { val in
            if !Thread.isMainThread {
                allOnMain = false
            }
            mainDeliveredCount += 1
            mainDeliveredSum += val
        }

    let totalItems = 40
    let expectedSum = (totalItems * (totalItems + 1)) / 2
    let group = DispatchGroup()
    let bgQueue = DispatchQueue.global(qos: .userInitiated)

    // Concurrent Combine publishes + concurrent @Observable mutations across global queue
    let sharedModel = CounterModel()
    var obsChanges = 0

    for i in 1...totalItems {
        group.enter()
        bgQueue.async {
            lock.lock()
            stressSubject.send(i)
            lock.unlock()

            lock.lock()
            let fired = withObservationTracking {
                _ = sharedModel.tracked
                return true
            } onChange: {
                obsChanges += 1
            }
            if fired {
                sharedModel.tracked = i
            }
            lock.unlock()
            group.leave()
        }
    }

    let waitResult = group.wait(timeout: .now() + 10.0)
    let drained = pumpMainRunLoop(until: { mainDeliveredCount >= totalItems }, timeoutSeconds: 10.0)
    cancellable.cancel()

    check("concurrent_combine_and_observation",
          waitResult == .success && drained && allOnMain &&
          mainDeliveredCount == totalItems && mainDeliveredSum == expectedSum &&
          obsChanges == totalItems,
          "wait=\(waitResult) drained=\(drained) main=\(allOnMain) cnt=\(mainDeliveredCount)/\(totalItems) sum=\(mainDeliveredSum)/\(expectedSum) obs=\(obsChanges)")
}

@main
struct HBP8CombineObservationProbe {
    static func main() {
        if #available(macOS 14.0, *) {
            testObservation()
            testObservableObjectPublished()
            testSubjects()
            testOperatorsAndSchedulers()
            testConcurrentStress()
        } else {
            check("macos14_availability", false, "requires macOS 14.0+")
        }
        print("FAILS=\(fails)")
        print("HB-P8-COMBINE-OBSERVATION-PROBE-DONE")
        fflush(nil)
        exit(fails == 0 ? 0 : 1)
    }
}
