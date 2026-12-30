// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import Foundation

/// Turns a macOS crash report (`.ips` with a JSON header line + JSON body) into the clean
/// "Translated Report" text that Console shows above the full report. Only crash reports
/// (bug_type 309 with an exception/threads/usedImages structure) are translated; everything
/// else is returned untouched by the caller.
enum CrashReportFormatter {
    static func translatedIfCrash(_ text: String) -> String? {
        guard let newline = text.firstIndex(of: "\n") else { return nil }
        let headerText = String(text[..<newline])
        let bodyText = String(text[text.index(after: newline)...])
        guard let headerData = headerText.data(using: .utf8),
              let header = (try? JSONSerialization.jsonObject(with: headerData)) as? [String: Any],
              let bodyData = bodyText.data(using: .utf8),
              let body = (try? JSONSerialization.jsonObject(with: bodyData)) as? [String: Any] else { return nil }
        guard string(header["bug_type"]) == "309",
              body["exception"] != nil,
              let threads = body["threads"] as? [[String: Any]],
              let images = body["usedImages"] as? [[String: Any]],
              !threads.isEmpty else { return nil }

        var out = ""
        out += "-------------------------------------\n"
        out += "Translated Report (Full Report Below)\n"
        out += "-------------------------------------\n"

        let procName = string(body["procName"]) ?? string(header["app_name"]) ?? "???"
        let pid = int(body["pid"]) ?? 0
        let bundleInfo = body["bundleInfo"] as? [String: Any] ?? [:]
        let identifier = string(bundleInfo["CFBundleIdentifier"])
            ?? string(header["bundleID"])
            ?? procName
        let version: String
        if let short = string(bundleInfo["CFBundleShortVersionString"]), !short.isEmpty {
            version = "\(short) (\(string(bundleInfo["CFBundleVersion"]) ?? "0"))"
        } else {
            version = "???"
        }
        let codeType = string(body["cpuType"]) ?? "???"
        let translated = (body["translated"] as? Bool) ?? false

        out += field("Process:", "\(procName) [\(pid)]")
        out += field("Path:", string(body["procPath"]) ?? "???")
        out += field("Identifier:", identifier)
        out += field("Version:", version)
        out += field("Code Type:", "\(codeType) (\(translated ? "Translated" : "Native"))")
        out += field("Role:", string(body["procRole"]) ?? "Unspecified")
        out += field("Parent Process:", "\(string(body["parentProc"]) ?? "???") [\(int(body["parentPid"]) ?? 0)]")
        out += field("Coalition:", "\(string(body["coalitionName"]) ?? "???") [\(int(body["coalitionID"]) ?? 0)]")
        if let resp = string(body["responsibleProc"]), !resp.isEmpty {
            out += field("Responsible Process:", "\(resp) [\(int(body["responsiblePid"]) ?? 0)]")
        }
        out += field("User ID:", "\(int(body["userID"]) ?? 0)")
        out += "\n"

        out += field("Date/Time:", string(body["captureTime"]) ?? "???")
        out += field("Launch Time:", string(body["procLaunch"]) ?? "???")
        out += field("Hardware Model:", string(body["modelCode"]) ?? "???")
        let os = body["osVersion"] as? [String: Any] ?? [:]
        out += field("OS Version:", "\(string(os["train"]) ?? "???") (\(string(os["build"]) ?? "???"))")
        out += field("Release Type:", string(os["releaseType"]) ?? "???")
        out += "\n"

        out += field("Crash Reporter Key:", string(body["crashReporterKey"]) ?? "???")
        out += field("Incident Identifier:", string(body["incident"]) ?? string(header["incident_id"]) ?? "???")
        out += "\n"

        if let sleepWake = string(body["sleepWakeUUID"]), !sleepWake.isEmpty {
            out += "Sleep/Wake UUID:       \(sleepWake)\n"
            out += "\n"
        }
        if let uptime = int(body["uptime"]) {
            out += "Time Awake Since Boot: \(uptime) seconds\n"
        }
        if let wake = int(body["wakeTime"]) {
            out += "Time Since Wake:       \(wake) seconds\n"
        }
        if body["uptime"] != nil || body["wakeTime"] != nil { out += "\n" }

        if let sip = string(body["sip"]), !sip.isEmpty {
            out += "System Integrity Protection: \(sip)\n"
            out += "\n"
        }

        let faultingThread = int(body["faultingThread"]) ?? 0
        let legacy = body["legacyInfo"] as? [String: Any]
        let legacyTriggered = legacy?["threadTriggered"] as? [String: Any]
        let triggeredQueue = string(legacyTriggered?["queue"])
            ?? (faultingThread < threads.count ? string(threads[faultingThread]["queue"]) : nil)
        if let q = triggeredQueue, !q.isEmpty {
            out += "Triggered by Thread: \(faultingThread), Dispatch Queue: \(q)\n"
        } else {
            out += "Triggered by Thread: \(faultingThread)\n"
        }
        out += "\n"

        if let exception = body["exception"] as? [String: Any] {
            let type = string(exception["type"]) ?? "???"
            let signal = string(exception["signal"])
            out += "Exception Type:    " + type + (signal.map { " (\($0))" } ?? "") + "\n"
            if let codes = string(exception["codes"]) {
                out += "Exception Codes:   \(codes)\n"
            }
            if let subtype = string(exception["subtype"]), !subtype.isEmpty {
                out += "Exception Subtype: \(subtype)\n"
            }
            out += "\n"
        }

        if let termination = body["termination"] as? [String: Any] {
            var line = "Termination Reason:  Namespace \(string(termination["namespace"]) ?? "???"), Code \(int(termination["code"]) ?? 0)"
            if let indicator = string(termination["indicator"]), !indicator.isEmpty {
                line += ", \(indicator)"
            }
            out += line + "\n"
            let byProc = string(termination["byProc"])
            if let byProc = byProc, !byProc.isEmpty {
                out += "Terminating Process: \(byProc) [\(int(termination["byPid"]) ?? 0)]\n"
            }
            out += "\n"
        }

        if let osFault = body["os_fault"] as? [String: Any], !osFault.isEmpty {
            out += "OS Fault:\n"
            for (k, v) in osFault.sorted(by: { $0.key < $1.key }) {
                out += "  \(k): \(describe(v))\n"
            }
            out += "\n"
        }

        if let asi = body["asi"] as? [String: Any], !asi.isEmpty {
            out += "Application Specific Information:\n"
            // Preserve report order where possible (dictionary order is stable enough for a few keys).
            for key in asi.keys.sorted() {
                if let list = asi[key] as? [String] {
                    for entry in list { out += "\(entry)\n" }
                } else if let single = asi[key] as? String {
                    out += "\(single)\n"
                }
            }
            out += "\n"
        }

        if let lastException = body["lastExceptionBacktrace"] as? [[String: Any]], !lastException.isEmpty {
            out += "\nLast Exception Backtrace:\n"
            out += formatFrames(lastException, images: images)
            out += "\n"
        }

        // Threads + frames.
        for (index, thread) in threads.enumerated() {
            let crashed = (index == faultingThread) || ((thread["triggered"] as? Bool) ?? false)
            let queue = string(thread["queue"])
            let name = string(thread["name"])
            var header = "Thread \(index)" + (crashed ? " Crashed" : "") + ":"
            if let queue = queue, !queue.isEmpty {
                header += ":  Dispatch queue: \(queue)"
            } else if let name = name, !name.isEmpty {
                header += ": \(name)"
            }
            out += "\n" + header + "\n"
            if let frames = thread["frames"] as? [[String: Any]] {
                out += formatFrames(frames, images: images)
            }
        }
        out += "\n"

        // Register state of the crashed thread.
        if faultingThread < threads.count,
           let state = threads[faultingThread]["threadState"] as? [String: Any] {
            out += formatThreadState(state, threadIndex: faultingThread) + "\n"
        }

        // Binary images.
        out += "\nBinary Images:\n"
        for image in images {
            let base = uint(image["base"]) ?? 0
            let size = uint(image["size"]) ?? 0
            let end: UInt64 = size == 0 ? UInt64.max : base &+ size &- 1
            let ident = string(image["CFBundleIdentifier"]) ?? string(image["name"]) ?? "???"
            let version = string(image["CFBundleShortVersionString"]) ?? "*"
            let uuid = string(image["uuid"]) ?? "00000000-0000-0000-0000-000000000000"
            let path = string(image["path"]) ?? "???"
            let baseText = "0x" + String(base, radix: 16)
            let endText = "0x" + String(end, radix: 16)
            out += String(repeating: " ", count: max(0, 18 - baseText.count)) + baseText
            out += " - "
            out += String(repeating: " ", count: max(0, 18 - endText.count)) + endText
            out += " \(ident) (\(version)) <\(uuid)> \(path)\n"
        }

        // External modification summary.
        if let ext = body["extMods"] as? [String: Any] {
            out += "\nExternal Modification Summary:\n"
            let sections: [(String, String)] = [
                ("Calls made by other processes targeting this process", "targeted"),
                ("Calls made by this process", "caller"),
                ("Calls made by all processes on this machine", "system")
            ]
            for (title, key) in sections {
                guard let dict = ext[key] as? [String: Any] else { continue }
                out += "  \(title):\n"
                out += "    task_for_pid: \(int(dict["task_for_pid"]) ?? 0)\n"
                out += "    thread_create: \(int(dict["thread_create"]) ?? 0)\n"
                out += "    thread_set_state: \(int(dict["thread_set_state"]) ?? 0)\n"
            }
        }

        // VM region summary.
        if let vm = string(body["vmSummary"]), !vm.isEmpty {
            out += "\nVM Region Summary:\n"
            out += vm
            if !vm.hasSuffix("\n") { out += "\n" }
        }

        out += "\n\n-----------\nFull Report\n-----------\n\n"
        out += text
        return out
    }

    // MARK: - Pieces

    private static func field(_ label: String, _ value: String) -> String {
        let padded = label.count >= 21 ? label + " " : label.padding(toLength: 21, withPad: " ", startingAt: 0)
        return padded + value + "\n"
    }

    private static func formatFrames(_ frames: [[String: Any]], images: [[String: Any]]) -> String {
        var out = ""
        for (index, frame) in frames.enumerated() {
            let imageIndex = int(frame["imageIndex"]) ?? -1
            let imageName = (imageIndex >= 0 && imageIndex < images.count) ? (string(images[imageIndex]["name"]) ?? "???") : "???"
            let base = (imageIndex >= 0 && imageIndex < images.count) ? (uint(images[imageIndex]["base"]) ?? 0) : 0
            let offset = uint(frame["imageOffset"]) ?? 0
            let address = base &+ offset
            let addrText = "0x" + String(address, radix: 16)
            let symbol = string(frame["symbol"]) ?? "???"
            let location = uint(frame["symbolLocation"]) ?? 0
            var symbolText = symbol
            if location != 0 || !symbol.isEmpty { symbolText += " + \(location)" }
            if let file = string(frame["sourceFile"]), let line = int(frame["sourceLine"]) {
                symbolText += " (\(file):\(line))"
            }
            var line = "\(index)"
            if line.count < 4 { line += String(repeating: " ", count: 4 - line.count) }
            if imageName.count >= 30 {
                line += imageName + " "
            } else {
                line += imageName + String(repeating: " ", count: 30 - imageName.count)
            }
            if addrText.count < 19 {
                line += String(repeating: " ", count: 19 - addrText.count)
            }
            line += addrText + " " + symbolText + "\n"
            out += line
        }
        return out
    }

    private static func formatThreadState(_ state: [String: Any], threadIndex: Int) -> String {
        let flavor = string(state["flavor"]) ?? "ARM_THREAD_STATE64"
        let title: String
        if flavor.contains("ARM") {
            title = "ARM Thread State (64-bit)"
        } else if flavor.contains("X86") {
            title = "X86 Thread State (64-bit)"
        } else {
            title = flavor
        }
        let registers: [String]
        if flavor.contains("X86") {
            registers = ["rax", "rbx", "rcx", "rdx", "rdi", "rsi", "rbp", "rsp", "r8", "r9", "r10", "r11",
                         "r12", "r13", "r14", "r15", "rip", "rflags", "cs", "fs", "gs"]
        } else {
            registers = (0...28).map { "x\($0)" } + ["fp", "lr", "sp", "pc", "cpsr", "far", "esr"]
        }
        var items: [String] = []
        let xRegisters = state["x"] as? [[String: Any]] ?? []
        for name in registers {
            var reg: [String: Any]?
            if name.hasPrefix("x"), let number = Int(name.dropFirst()), number < xRegisters.count {
                reg = xRegisters[number]
            } else {
                reg = state[name] as? [String: Any]
            }
            guard let reg = reg, let value = uint(reg["value"]) else { continue }
            let hex: String
            if name == "cpsr" || name == "esr" {
                hex = String(format: "0x%08llx", value)
            } else {
                hex = String(format: "0x%016llx", value)
            }
            var text = String(repeating: " ", count: max(0, 4 - name.count)) + name + ": " + hex
            if name == "esr", let desc = string(reg["description"]) {
                text += desc.hasPrefix("(") ? " \(desc)" : " (\(desc))"
            }
            items.append(text)
        }
        var out = "Thread \(threadIndex) crashed with \(title):\n"
        if flavor.contains("X86") {
            var row: [String] = []
            for (i, item) in items.enumerated() {
                row.append(item)
                if row.count == 4 || i == items.count - 1 {
                    out += "  " + row.joined(separator: "  ") + "\n"
                    row.removeAll()
                }
            }
            return out
        }
        // ARM layout used by Console: seven rows of four x-registers, then x28/fp/lr,
        // sp/pc/cpsr and far/esr.
        var index = 0
        func take(_ count: Int) -> String? {
            guard index < items.count else { return nil }
            let end = min(index + count, items.count)
            let row = Array(items[index..<end])
            index = end
            return "  " + row.joined(separator: "  ") + "\n"
        }
        while index + 4 <= 28 && index < items.count {
            if let line = take(4) { out += line }
        }
        if let line = take(3) { out += line }
        if let line = take(3) { out += line }
        if let line = take(2) { out += line }
        return out
    }

    // MARK: - JSON helpers

    private static func string(_ value: Any?) -> String? {
        if let s = value as? String { return s }
        return nil
    }

    private static func int(_ value: Any?) -> Int? {
        if let n = value as? NSNumber { return n.intValue }
        if let s = value as? String { return Int(s) }
        return nil
    }

    private static func uint(_ value: Any?) -> UInt64? {
        if let n = value as? NSNumber { return n.uint64Value }
        if let s = value as? String { return UInt64(s) }
        return nil
    }

    private static func describe(_ value: Any) -> String {
        if let s = value as? String { return s }
        if let n = value as? NSNumber { return "\(n)" }
        if let arr = value as? [Any] { return "[" + arr.map { describe($0) }.joined(separator: ", ") + "]" }
        if let dict = value as? [String: Any] {
            return "{" + dict.map { "\($0.key): \(describe($0.value))" }.joined(separator: ", ") + "}"
        }
        return "\(value)"
    }
}
