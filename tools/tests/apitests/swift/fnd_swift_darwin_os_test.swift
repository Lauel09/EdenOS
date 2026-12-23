// SPDX-License-Identifier: MPL-2.0
// Differential parity test for libswiftDarwin.dylib and libswiftos.dylib
// (FND-SWIFT-DARWIN-OS-1: hex-fiend 2.18.1, iterm2 3.7.10, coteditor 7.2.1).
// Strictly macOS-clean: compiles and runs against stock MacOSX.sdk.

import Darwin
import Dispatch
import os

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ ok: Bool, _ detail: String) {
    gChecks += 1
    if !ok {
        gFails += 1
    }
    print("CHECK \(name): status=\(ok ? "PASS" : "FAIL") \(detail)")
}

private func testDarwinConstantsAndGlobals() {
    // 1. TIOCGWINSZ
    let tioc = Darwin.TIOCGWINSZ
    check("darwin_tiocgwinsz", tioc == 0x4008_7468, "val=\(String(tioc, radix: 16))")

    // 2. POSIX mode constants (S_IR*, S_IX*, S_IRWXU, S_IF*)
    let permsOk =
        Darwin.S_IRUSR == 0o400 &&
        Darwin.S_IWUSR == 0o200 &&
        Darwin.S_IXUSR == 0o100 &&
        Darwin.S_IRWXU == 0o700 &&
        Darwin.S_IRGRP == 0o040 &&
        Darwin.S_IXGRP == 0o010 &&
        Darwin.S_IROTH == 0o004 &&
        Darwin.S_IXOTH == 0o001 &&
        Darwin.S_IFREG == 0o100000 &&
        Darwin.S_IFDIR == 0o040000
    check("darwin_mode_bits", permsOk, "rwxu=\(Darwin.S_IRWXU) irgrp=\(Darwin.S_IRGRP) ixoth=\(Darwin.S_IXOTH)")

    // 3. SIG_IGN
    let prevSig = signal(SIGPIPE, Darwin.SIG_IGN)
    let restored = signal(SIGPIPE, prevSig)
    let sigIgnMatches = unsafeBitCast(restored, to: Int.self) == unsafeBitCast(Darwin.SIG_IGN, to: Int.self)
    check("darwin_sig_ign", sigIgnMatches, "restored_matches_ign=\(sigIgnMatches)")

    // 4. stdout / stderr
    let outFd = fileno(Darwin.stdout)
    let errFd = fileno(Darwin.stderr)
    check("darwin_stdio_streams", outFd == 1 && errFd == 2, "stdout_fd=\(outFd) stderr_fd=\(errFd)")

    // 5. environ
    let envp = Darwin.environ
    var hasEntry = false
    var i = 0
    while let entry = envp[i] {
        if String(cString: entry).contains("=") {
            hasEntry = true
            break
        }
        i += 1
    }
    check("darwin_environ", hasEntry, "has_kv=\(hasEntry)")
}

private func testDarwinFcntlOpenatIoctl() {
    // 6. openat (4-arg with mode_t) + fcntl (2-arg F_GETFD, 3-arg int F_SETFD, 3-arg ptr F_GETLK)
    let tmpPath = "/tmp/fnd_swift_darwin_os_probe_\(getpid()).txt"
    let mode: UInt16 = Darwin.S_IRUSR | Darwin.S_IWUSR | Darwin.S_IRGRP | Darwin.S_IROTH
    let fd = tmpPath.withCString { cpath in
        Darwin.openat(AT_FDCWD, cpath, O_CREAT | O_RDWR | O_TRUNC, mode)
    }
    let openOk = fd >= 0
    check("darwin_openat_4arg", openOk, "opened=\(openOk)")

    if fd >= 0 {
        // 2-arg fcntl(fd, F_GETFD)
        let fdFlags0 = Darwin.fcntl(fd, F_GETFD)
        // 3-arg int fcntl(fd, F_SETFD, FD_CLOEXEC)
        let setRc = Darwin.fcntl(fd, F_SETFD, FD_CLOEXEC)
        let fdFlags1 = Darwin.fcntl(fd, F_GETFD)
        let fcntlIntOk = (fdFlags0 >= 0) && (setRc == 0) && ((fdFlags1 & FD_CLOEXEC) != 0)
        check("darwin_fcntl_2arg_3arg_int", fcntlIntOk, "set_rc=\(setRc) cloexec=\((fdFlags1 & FD_CLOEXEC) != 0)")

        // 3-arg pointer fcntl(fd, F_GETLK, &fl)
        var fl = flock()
        fl.l_start = 0
        fl.l_len = 0
        fl.l_pid = 0
        fl.l_type = Int16(F_WRLCK)
        fl.l_whence = Int16(SEEK_SET)
        let lkRc = withUnsafeMutablePointer(to: &fl) { ptr in
            Darwin.fcntl(fd, F_GETLK, UnsafeMutableRawPointer(ptr))
        }
        let lkOk = (lkRc == 0) && (fl.l_type == Int16(F_UNLCK))
        check("darwin_fcntl_3arg_ptr", lkOk, "lk_rc=\(lkRc) unlocked=\(fl.l_type == Int16(F_UNLCK))")

        close(fd)
        unlink(tmpPath)
    } else {
        check("darwin_fcntl_2arg_3arg_int", false, "skipped")
        check("darwin_fcntl_3arg_ptr", false, "skipped")
    }

    // 7. ioctl (3-arg pointer) on pipe: TIOCGWINSZ -> ENOTTY, FIONREAD -> 5 bytes
    var pipeFds: [Int32] = [-1, -1]
    let pipeRc = pipe(&pipeFds)
    if pipeRc == 0 {
        var ws = winsize()
        let wsRc = withUnsafeMutablePointer(to: &ws) { ptr in
            Darwin.ioctl(pipeFds[0], Darwin.TIOCGWINSZ, UnsafeMutableRawPointer(ptr))
        }
        let wsErr = Darwin.errno
        let wsOk = (wsRc == -1) && (wsErr == ENOTTY)
        check("darwin_ioctl_tiocgwinsz_pipe", wsOk, "rc=\(wsRc) enotty=\(wsErr == ENOTTY)")

        let payload: [UInt8] = [0x45, 0x44, 0x45, 0x4E, 0x21]
        _ = payload.withUnsafeBytes { buf in
            write(pipeFds[1], buf.baseAddress, buf.count)
        }
        var avail: Int32 = 0
        let fionread: UInt = 0x4004_667f
        let avRc = withUnsafeMutablePointer(to: &avail) { ptr in
            Darwin.ioctl(pipeFds[0], fionread, UnsafeMutableRawPointer(ptr))
        }
        check("darwin_ioctl_fionread_pipe", avRc == 0 && avail == 5, "rc=\(avRc) avail=\(avail)")

        close(pipeFds[0])
        close(pipeFds[1])
    } else {
        check("darwin_ioctl_tiocgwinsz_pipe", false, "pipe_failed")
        check("darwin_ioctl_fionread_pipe", false, "pipe_failed")
    }
}

private func testOSAllocatedUnfairLock() {
    // 8. State mutation + return value
    let stateLock = OSAllocatedUnfairLock<Int>(initialState: 10)
    let nextVal = stateLock.withLock { value -> Int in
        value += 32
        return value
    }
    let readBack = stateLock.withLock { $0 }
    check("os_lock_state_mutation", nextVal == 42 && readBack == 42, "next=\(nextVal) read=\(readBack)")

    // 9. withLockIfAvailable
    let tryVal = stateLock.withLockIfAvailable { value -> Int in
        value += 8
        return value
    }
    check("os_lock_try_available", tryVal == 50, "val=\(tryVal ?? -1)")

    // 10. Void-state lock() / unlock() / lockIfAvailable()
    let voidLock = OSAllocatedUnfairLock()
    let firstTry = voidLock.lockIfAvailable()
    let secondTry = voidLock.lockIfAvailable()
    voidLock.unlock()
    let thirdTry = voidLock.lockIfAvailable()
    voidLock.unlock()
    let voidRan = voidLock.withLock { true }
    let voidOk = firstTry && !secondTry && thirdTry && voidRan
    check("os_lock_void_api", voidOk, "t1=\(firstTry) t2=\(secondTry) t3=\(thirdTry) ran=\(voidRan)")

    // 11. Multi-threaded contention
    let counterLock = OSAllocatedUnfairLock<Int>(initialState: 0)
    let iterations = 1000
    DispatchQueue.concurrentPerform(iterations: iterations) { _ in
        counterLock.withLock { count in
            count += 1
        }
    }
    let finalCount = counterLock.withLock { $0 }
    check("os_lock_contention", finalCount == iterations, "sum=\(finalCount)")
}

private func testOSLog() {
    // 12. os_log(_:dso:log:_:_:) — type-first overload (CotEditor)
    let customLog = OSLog(subsystem: "org.edenos.test", category: "fnd-darwin-os")
    os_log(.info, log: customLog, "FND-SWIFT-DARWIN-OS-1 type-first %d", 7)
    os_log(.default, log: .default, "FND-SWIFT-DARWIN-OS-1 default-log")

    // 13. os_log(_:dso:log:type:_:) — message-first overload + Logger
    os_log("FND-SWIFT-DARWIN-OS-1 msg-first %d", log: customLog, type: .debug, 9)
    let _ = Logger(subsystem: "org.edenos.test", category: "logger")
    check("os_log_overloads", true, "emitted=true")
}

@main
struct FndSwiftDarwinOSProbe {
    static func main() {
        testDarwinConstantsAndGlobals()
        testDarwinFcntlOpenatIoctl()
        testOSAllocatedUnfairLock()
        testOSLog()
        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-FND-SWIFT-DARWIN-OS-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
