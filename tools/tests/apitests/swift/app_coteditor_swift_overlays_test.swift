// SPDX-License-Identifier: MPL-2.0
// Differential parity test for libswiftDispatch (Combine.Scheduler),
// libswift_DarwinFoundation1 (POSIXErrorCode + errno), and libswiftSynchronization (Mutex + _Cell)
// for APP-COTEDITOR-SWIFT-OVERLAYS-2 (coteditor 7.2.1).
// Strictly macOS-clean: compiles and runs against stock MacOSX.sdk (macOS 15.0+).

import Combine
import Darwin
import Dispatch
import Synchronization

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ ok: Bool, _ detail: String) {
    gChecks += 1
    if !ok {
        gFails += 1
    }
    print("CHECK \(name): status=\(ok ? "PASS" : "FAIL") \(detail)")
}

private func testDispatchCombineScheduler() {
    // 1. SchedulerOptions
    let opts = DispatchQueue.SchedulerOptions(qos: .userInitiated, flags: [.enforceQoS])
    let optsOk = (opts.qos == .userInitiated) && opts.flags.contains(.enforceQoS) && (opts.group == nil)
    check("dispatch_scheduler_options", optsOk, "qos_ok=\(opts.qos == .userInitiated)")

    // 2. SchedulerTimeType.Stride floatLiteral + unit constructors + arithmetic
    let sFloat: DispatchQueue.SchedulerTimeType.Stride = 0.05
    let sMs: DispatchQueue.SchedulerTimeType.Stride = .milliseconds(25)
    let sSum = sFloat + sMs
    let sDiff = sFloat - sMs
    let strideOk =
        (sFloat.magnitude == 50_000_000) &&
        (sMs.magnitude == 25_000_000) &&
        (sSum.magnitude == 75_000_000) &&
        (sDiff.magnitude == 25_000_000) &&
        (sMs < sFloat)
    check("dispatch_scheduler_stride", strideOk, "float_ns=\(sFloat.magnitude) sum_ns=\(sSum.magnitude)")

    // 3. SchedulerTimeType advance & distance
    let t0 = DispatchQueue.SchedulerTimeType(.init(uptimeNanoseconds: 1_000_000_000))
    let t1 = t0.advanced(by: .milliseconds(100))
    let dist = t0.distance(to: t1)
    let timeOk = (dist.magnitude == 100_000_000) && (t0 < t1)
    check("dispatch_scheduler_time_math", timeOk, "dist_ns=\(dist.magnitude)")

    // 4. DispatchQueue.schedule(options:) + schedule(after:tolerance:options:)
    let queue = DispatchQueue(label: "org.edenos.test.coteditor.scheduler")
    let sem1 = DispatchSemaphore(value: 0)
    let ran1 = Mutex<Bool>(false)
    queue.schedule(options: opts) {
        ran1.withLock { $0 = true }
        sem1.signal()
    }
    let w1 = sem1.wait(timeout: .now() + .seconds(5))
    let r1 = ran1.withLock { $0 }
    check("dispatch_schedule_immediate", w1 == .success && r1, "ran=\(r1)")

    let sem2 = DispatchSemaphore(value: 0)
    let ran2 = Mutex<Bool>(false)
    queue.schedule(after: queue.now.advanced(by: .milliseconds(10)), tolerance: .milliseconds(5), options: opts) {
        ran2.withLock { $0 = true }
        sem2.signal()
    }
    let w2 = sem2.wait(timeout: .now() + .seconds(5))
    let r2 = ran2.withLock { $0 }
    check("dispatch_schedule_after", w2 == .success && r2, "ran=\(r2)")

    // 5. Combine Publisher.receive(on: DispatchQueue, options:) using Scheduler conformance
    let sem3 = DispatchSemaphore(value: 0)
    let received = Mutex<Int>(0)
    let cancellable = Just(123)
        .receive(on: queue, options: opts)
        .sink { val in
            received.withLock { $0 = val }
            sem3.signal()
        }
    let w3 = sem3.wait(timeout: .now() + .seconds(5))
    let recVal = received.withLock { $0 }
    withExtendedLifetime(cancellable) {}
    check("combine_receive_on_dispatch_queue", w3 == .success && recVal == 123, "val=\(recVal)")
}

private func testDarwinFoundation1() {
    // 6. POSIXErrorCode init(rawValue:) & rawValue
    let enoent = POSIXErrorCode(rawValue: ENOENT)
    let einval = POSIXErrorCode(rawValue: EINVAL)
    let unknown = POSIXErrorCode(rawValue: 99999)
    let posixOk =
        (enoent == .ENOENT) &&
        (enoent?.rawValue == ENOENT) &&
        (einval == .EINVAL) &&
        (einval?.rawValue == EINVAL) &&
        (POSIXErrorCode.EWOULDBLOCK == .EAGAIN) &&
        (unknown == nil)
    check("darwin_posix_error_code", posixOk, "enoent=\(enoent?.rawValue ?? -1) einval=\(einval?.rawValue ?? -1)")

    // 7. Darwin.errno getter/setter + real ENOENT from open()
    Darwin.errno = 0
    let zeroOk = (Darwin.errno == 0)
    let fd = "/nonexistent_eden_coteditor_overlay_probe_file".withCString { cpath in
        Darwin.open(cpath, O_RDONLY)
    }
    let errAfter = Darwin.errno
    let mapped = POSIXErrorCode(rawValue: errAfter)
    let errnoOk = zeroOk && (fd == -1) && (errAfter == ENOENT) && (mapped == .ENOENT)
    check("darwin_errno_enoent", errnoOk, "fd=\(fd) enoent=\(errAfter == ENOENT)")
}

private func testSynchronizationMutex() {
    // 8. Mutex<Int> basic withLock mutation & return value
    let state = Mutex<Int>(10)
    let updated = state.withLock { v -> Int in
        v += 32
        return v
    }
    let readBack = state.withLock { $0 }
    check("sync_mutex_state_mutation", updated == 42 && readBack == 42, "updated=\(updated) read=\(readBack)")

    // 9. Mutex<Int> withLockIfAvailable
    let tryRes = state.withLockIfAvailable { v -> Int in
        v += 8
        return v
    }
    check("sync_mutex_try_lock", tryRes == 50, "val=\(tryRes ?? -1)")

    // 10. Mutex<Int> multi-threaded contention
    let counter = Mutex<Int>(0)
    let iterations = 1000
    DispatchQueue.concurrentPerform(iterations: iterations) { _ in
        counter.withLock { c in
            c += 1
        }
    }
    let total = counter.withLock { $0 }
    check("sync_mutex_contention", total == iterations, "sum=\(total)")

    // 11. Mutex<[Int]> exercises _Cell with heap-managed value & deinit
    var listSum = 0
    do {
        let listMutex = Mutex<[Int]>([1, 2, 3])
        listMutex.withLock { arr in
            arr.append(4)
            arr.append(5)
        }
        listSum = listMutex.withLock { $0.reduce(0, +) }
    }
    check("sync_mutex_cell_value_lifecycle", listSum == 15, "sum=\(listSum)")
}

@main
struct AppCotEditorSwiftOverlaysProbe {
    static func main() {
        testDispatchCombineScheduler()
        testDarwinFoundation1()
        testSynchronizationMutex()
        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-APP-COTEDITOR-SWIFT-OVERLAYS-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
