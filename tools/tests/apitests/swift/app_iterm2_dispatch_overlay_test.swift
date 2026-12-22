// SPDX-License-Identifier: MPL-2.0
// app_iterm2_dispatch_overlay_test.swift
// macOS-clean differential apitest for libswiftDispatch.dylib overlay APIs
// required by iTerm2 3.7.10 and CotEditor 7.2.1.

import Darwin
import Dispatch

private var gChecks = 0
private var gFails = 0

private func emitCheck(_ key: String, _ value: String, ok: Bool) {
  gChecks += 1
  if !ok {
    gFails += 1
  }
  print("CHECK \(key): \(value)")
}

@main
struct AppIterm2DispatchOverlayTest {
  static func main() {
    testDispatchDataAndIterator()
    testDispatchPredicate()
    testDispatchQueueSpecific()
    testDispatchIOPipe()
    testDispatchSourceTimer()
    testDispatchSourceUserData()
    testDispatchSourceReadWritePipe()
    testDispatchSourceSignal()
    testDispatchSourceProcess()

    print("CHECKS=\(gChecks)")
    print("FAILS=\(gFails)")
    print("HB-APP-ITERM2-DISPATCH-PROBE-DONE")
    if gFails != 0 {
      exit(1)
    }
  }

  static func testDispatchDataAndIterator() {
    let bytes: [UInt8] = [0x45, 0x64, 0x65, 0x6E, 0x4F, 0x53] // "EdenOS"
    let dd = bytes.withUnsafeBytes { rawBuf in
      DispatchData(bytes: rawBuf)
    }
    emitCheck("data_count", "\(dd.count)", ok: dd.count == 6)

    var collected: [UInt8] = []
    var it: DispatchDataIterator = dd.makeIterator()
    while let b = it.next() {
      collected.append(b)
    }
    emitCheck("data_iter_eq", "\(collected == bytes)", ok: collected == bytes)

    var seqSum = 0
    for b in dd {
      seqSum += Int(b)
    }
    let expectedSum = bytes.reduce(0) { $0 + Int($1) }
    emitCheck("data_seq_sum", "\(seqSum)", ok: seqSum == expectedSum)

    // RandomAccessCollection subscript + distance + slicing
    let idxOk = dd[0] == 0x45 && dd[5] == 0x53 && dd.distance(from: dd.startIndex, to: dd.endIndex) == 6
    emitCheck("data_rac_index", "\(idxOk)", ok: idxOk)

    let sub = dd.subdata(in: 1..<5)
    let subArr = Array(sub)
    emitCheck("data_subdata", "\(subArr == [0x64, 0x65, 0x6E, 0x4F])", ok: subArr == [0x64, 0x65, 0x6E, 0x4F])

    var combined = dd
    let suffix: [UInt8] = [0x21, 0x32]
    suffix.withUnsafeBytes { combined.append($0) }
    emitCheck("data_append_count", "\(combined.count)", ok: combined.count == 8 && combined[6] == 0x21 && combined[7] == 0x32)
  }

  static func testDispatchPredicate() {
    let serialQ = DispatchQueue(label: "org.edenos.test.predicate.serial")
    let concQ = DispatchQueue(label: "org.edenos.test.predicate.concurrent", attributes: .concurrent)

    var onSerial = false
    serialQ.sync {
      onSerial = _dispatchPreconditionTest(.onQueue(serialQ))
      dispatchPrecondition(condition: .onQueue(serialQ))
    }
    emitCheck("pred_on_queue", "\(onSerial)", ok: onSerial)

    let notOnSerial = _dispatchPreconditionTest(.notOnQueue(serialQ))
    emitCheck("pred_not_on_queue", "\(notOnSerial)", ok: notOnSerial)

    var onBarrier = false
    concQ.sync(flags: .barrier) {
      onBarrier = _dispatchPreconditionTest(.onQueueAsBarrier(concQ))
    }
    emitCheck("pred_on_barrier", "\(onBarrier)", ok: onBarrier)
  }

  static func testDispatchQueueSpecific() {
    let q = DispatchQueue(label: "org.edenos.test.specific")
    let strKey = DispatchSpecificKey<String>()
    let intKey = DispatchSpecificKey<Int>()

    let beforeNil = q.getSpecific(key: strKey) == nil
    q.setSpecific(key: strKey, value: "iterm2-dispatch")
    q.setSpecific(key: intKey, value: 42)

    let instStr = q.getSpecific(key: strKey) ?? "nil"
    let instInt = q.getSpecific(key: intKey) ?? -1

    var staticStr = "nil"
    var staticInt = -1
    q.sync {
      staticStr = DispatchQueue.getSpecific(key: strKey) ?? "nil"
      staticInt = DispatchQueue.getSpecific(key: intKey) ?? -1
    }

    q.setSpecific(key: strKey, value: "updated")
    let updatedStr = q.getSpecific(key: strKey) ?? "nil"

    q.setSpecific(key: strKey, value: nil)
    let clearedNil = q.getSpecific(key: strKey) == nil

    emitCheck("specific_before_nil", "\(beforeNil)", ok: beforeNil)
    emitCheck("specific_inst_str", instStr, ok: instStr == "iterm2-dispatch")
    emitCheck("specific_inst_int", "\(instInt)", ok: instInt == 42)
    emitCheck("specific_static_str", staticStr, ok: staticStr == "iterm2-dispatch")
    emitCheck("specific_static_int", "\(staticInt)", ok: staticInt == 42)
    emitCheck("specific_updated_str", updatedStr, ok: updatedStr == "updated")
    emitCheck("specific_cleared_nil", "\(clearedNil)", ok: clearedNil)
  }

  static func testDispatchIOPipe() {
    var fds: [Int32] = [-1, -1]
    guard pipe(&fds) == 0 else {
      emitCheck("io_pipe_roundtrip", "pipe_failed", ok: false)
      return
    }
    let readFd = fds[0]
    let writeFd = fds[1]
    let ioQueue = DispatchQueue(label: "org.edenos.test.io")

    let writeCleanupSem = DispatchSemaphore(value: 0)
    let readCleanupSem = DispatchSemaphore(value: 0)
    let writeDoneSem = DispatchSemaphore(value: 0)
    let readDoneSem = DispatchSemaphore(value: 0)

    let payload: [UInt8] = Array("hello-dispatch-io-pipe".utf8)
    let outData = payload.withUnsafeBytes { DispatchData(bytes: $0) }

    let writeChannel = DispatchIO(type: .stream, fileDescriptor: writeFd, queue: ioQueue) { _ in
      close(writeFd)
      writeCleanupSem.signal()
    }
    let readChannel = DispatchIO(type: .stream, fileDescriptor: readFd, queue: ioQueue) { _ in
      close(readFd)
      readCleanupSem.signal()
    }

    var writeErr: Int32 = -1
    writeChannel.write(offset: 0, data: outData, queue: ioQueue) { done, _, err in
      if done {
        writeErr = err
        writeChannel.close(flags: [])
        writeDoneSem.signal()
      }
    }

    var received: [UInt8] = []
    var readErr: Int32 = -1
    readChannel.read(offset: 0, length: payload.count, queue: ioQueue) { done, data, err in
      if let d = data {
        for b in d {
          received.append(b)
        }
      }
      if done {
        readErr = err
        readDoneSem.signal()
      }
    }

    let wWait = writeDoneSem.wait(timeout: .now() + .seconds(5))
    let rWait = readDoneSem.wait(timeout: .now() + .seconds(5))
    readChannel.close(flags: .stop)
    let wcWait = writeCleanupSem.wait(timeout: .now() + .seconds(5))
    let rcWait = readCleanupSem.wait(timeout: .now() + .seconds(5))

    let ok = (wWait == .success) && (rWait == .success) && (wcWait == .success) && (rcWait == .success)
      && (writeErr == 0) && (readErr == 0) && (received == payload)
    emitCheck("io_pipe_roundtrip", "\(ok)", ok: ok)
  }

  static func testDispatchSourceTimer() {
    let q = DispatchQueue(label: "org.edenos.test.timer")
    let regSem = DispatchSemaphore(value: 0)
    let fireSem = DispatchSemaphore(value: 0)
    let cancelSem = DispatchSemaphore(value: 0)

    let timer = DispatchSource.makeTimerSource(flags: .strict, queue: q)
    var regFired = false
    var fireCount = 0
    var sawDataPositive = false
    var cancelFired = false

    timer.setRegistrationHandler(qos: .default, flags: []) {
      regFired = true
      regSem.signal()
    }
    timer.setEventHandler(qos: .userInitiated, flags: []) {
      if timer.data > 0 {
        sawDataPositive = true
      }
      fireCount += 1
      if fireCount == 2 {
        fireSem.signal()
      }
    }
    timer.setCancelHandler(qos: .default, flags: []) {
      cancelFired = true
      cancelSem.signal()
    }

    timer.schedule(deadline: .now() + .milliseconds(10), repeating: 0.015, leeway: .milliseconds(5))
    timer.activate()

    let regOk = regSem.wait(timeout: .now() + .seconds(5)) == .success && regFired
    let fireOk = fireSem.wait(timeout: .now() + .seconds(5)) == .success && fireCount >= 2 && sawDataPositive

    timer.suspend()
    timer.resume()
    timer.cancel()

    let cancelOk = cancelSem.wait(timeout: .now() + .seconds(5)) == .success && cancelFired

    emitCheck("source_timer_reg", "\(regOk)", ok: regOk)
    emitCheck("source_timer_fire", "\(fireOk)", ok: fireOk)
    emitCheck("source_timer_cancel", "\(cancelOk)", ok: cancelOk)
  }

  static func testDispatchSourceUserData() {
    let q = DispatchQueue(label: "org.edenos.test.userdata")

    // UserDataAdd with DispatchWorkItem event handler
    let addSem = DispatchSemaphore(value: 0)
    let addSrc = DispatchSource.makeUserDataAddSource(queue: q)
    var addTotal: UInt = 0
    let workItem = DispatchWorkItem {
      addTotal += addSrc.data
      if addTotal >= 15 {
        addSem.signal()
      }
    }
    addSrc.setEventHandler(handler: workItem)
    addSrc.resume()
    addSrc.add(data: 5)
    addSrc.add(data: 10)
    let addOk = addSem.wait(timeout: .now() + .seconds(5)) == .success && addTotal == 15
    addSrc.cancel()
    emitCheck("source_userdata_add", "\(addTotal)", ok: addOk)

    // UserDataOr
    let orSem = DispatchSemaphore(value: 0)
    let orSrc = DispatchSource.makeUserDataOrSource(queue: q)
    var orMask: UInt = 0
    orSrc.setEventHandler(qos: .default, flags: []) {
      orMask |= orSrc.data
      if orMask == 0x5 {
        orSem.signal()
      }
    }
    orSrc.activate()
    orSrc.or(data: 0x1)
    orSrc.or(data: 0x4)
    let orOk = orSem.wait(timeout: .now() + .seconds(5)) == .success && orMask == 0x5
    orSrc.cancel()
    emitCheck("source_userdata_or", "\(orMask)", ok: orOk)
  }

  static func testDispatchSourceReadWritePipe() {
    var fds: [Int32] = [-1, -1]
    guard pipe(&fds) == 0 else {
      emitCheck("source_rw_pipe", "pipe_failed", ok: false)
      return
    }
    let readFd = fds[0]
    let writeFd = fds[1]
    let q = DispatchQueue(label: "org.edenos.test.rw")

    let writeSem = DispatchSemaphore(value: 0)
    let readSem = DispatchSemaphore(value: 0)

    let writeSrc = DispatchSource.makeWriteSource(fileDescriptor: writeFd, queue: q)
    var wroteOk = false
    writeSrc.setEventHandler {
      var msg: [UInt8] = [0x41, 0x42, 0x43, 0x44]
      let n = Darwin.write(writeFd, &msg, msg.count)
      wroteOk = (n == 4)
      writeSrc.cancel()
      writeSem.signal()
    }

    let readSrc = DispatchSource.makeReadSource(fileDescriptor: readFd, queue: q)
    var readBytes: [UInt8] = []
    var availPositive = false
    readSrc.setEventHandler {
      if readSrc.data > 0 {
        availPositive = true
      }
      var buf = [UInt8](repeating: 0, count: 16)
      let n = Darwin.read(readFd, &buf, buf.count)
      if n > 0 {
        readBytes.append(contentsOf: buf[0..<n])
      }
      if readBytes.count >= 4 {
        readSrc.cancel()
        readSem.signal()
      }
    }

    readSrc.activate()
    writeSrc.activate()

    let wOk = writeSem.wait(timeout: .now() + .seconds(5)) == .success && wroteOk
    let rOk = readSem.wait(timeout: .now() + .seconds(5)) == .success && availPositive && readBytes == [0x41, 0x42, 0x43, 0x44]
    close(readFd)
    close(writeFd)
    emitCheck("source_rw_pipe", "\(wOk && rOk)", ok: wOk && rOk)
  }

  static func testDispatchSourceSignal() {
    let q = DispatchQueue(label: "org.edenos.test.signal")
    let sigIgn = unsafeBitCast(1 as Int, to: (@convention(c) (Int32) -> Void).self)
    _ = signal(SIGUSR1, sigIgn)
    let sigSem = DispatchSemaphore(value: 0)
    let sigSrc = DispatchSource.makeSignalSource(signal: SIGUSR1, queue: q)
    var sigCount: UInt = 0
    sigSrc.setEventHandler {
      sigCount += sigSrc.data
      sigSem.signal()
    }
    sigSrc.activate()
    kill(getpid(), SIGUSR1)
    let sigOk = sigSem.wait(timeout: .now() + .seconds(5)) == .success && sigCount >= 1
    sigSrc.cancel()
    emitCheck("source_signal_usr1", "\(sigOk)", ok: sigOk)
  }

  static func testDispatchSourceProcess() {
    let q = DispatchQueue(label: "org.edenos.test.proc")
    var pid: pid_t = 0
    var argv: [UnsafeMutablePointer<CChar>?] = [
      strdup("/bin/sh"),
      strdup("-c"),
      strdup("sleep 0.05; exit 0"),
      nil,
    ]
    defer {
      for ptr in argv where ptr != nil {
        free(ptr)
      }
    }
    let spawnRc = posix_spawn(&pid, "/bin/sh", nil, nil, &argv, nil)
    guard spawnRc == 0, pid > 0 else {
      emitCheck("source_proc_exit", "spawn_failed_\(spawnRc)", ok: false)
      return
    }

    let procSem = DispatchSemaphore(value: 0)
    let procSrc = DispatchSource.makeProcessSource(identifier: pid, eventMask: .exit, queue: q)
    var sawExit = false
    procSrc.setEventHandler {
      if procSrc.data.contains(.exit) {
        sawExit = true
      }
      procSem.signal()
    }
    procSrc.activate()
    let procOk = procSem.wait(timeout: .now() + .seconds(5)) == .success && sawExit
    procSrc.cancel()
    var status: Int32 = 0
    _ = waitpid(pid, &status, 0)
    emitCheck("source_proc_exit", "\(procOk)", ok: procOk)
  }
}
