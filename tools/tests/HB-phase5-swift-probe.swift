// SPDX-License-Identifier: MPL-2.0
// HB-phase5-swift-probe.swift: Unmodified macOS Swift 6 differential probe (arm64 + x86_64)
// Exercises: String/Array/Dictionary, generics & protocol witnesses, closures,
// Codable/JSONEncoder/JSONDecoder, do/try/catch, async/await (_Concurrency/Task),
// Foundation bridging (NSString, URL, ProcessInfo, FileManager), Regex, and os_log.

import Foundation
import os

// MARK: - Generics & Protocol Witnesses

protocol Describable {
    func describe() -> String
}

protocol Measurable {
    associatedtype Metric: Comparable
    func measure() -> Metric
}

struct Box<T: CustomStringConvertible>: Describable, Measurable {
    let tag: String
    let value: T

    func describe() -> String {
        return "\(tag)=\(value)"
    }

    func measure() -> Int {
        return value.description.count
    }
}

struct Badge: Describable {
    let code: Int
    func describe() -> String {
        return "badge#\(code)"
    }
}

func clamp<T: Comparable>(_ v: T, lo: T, hi: T) -> T {
    if v < lo { return lo }
    if v > hi { return hi }
    return v
}

func totalMeasure<M: Measurable>(_ items: [M]) -> Int where M.Metric == Int {
    return items.reduce(0) { $0 + $1.measure() }
}

// MARK: - Codable

enum Status: String, Codable, Equatable {
    case active
    case archived
}

struct Manifest: Codable, Equatable {
    let id: Int
    let name: String
    let status: Status
    let scores: [Int]
    let meta: [String: Int]
    let note: String?
}

// MARK: - Error Handling

enum ProbeError: Error, Equatable {
    case emptyName
    case outOfRange(Int)
}

func validate(_ name: String, _ n: Int) throws -> Int {
    if name.isEmpty { throw ProbeError.emptyName }
    if n < 0 || n > 100 { throw ProbeError.outOfRange(n) }
    return n * 2
}

func runWithTrace<T>(_ log: inout [String], _ body: () throws -> T) rethrows -> T {
    log.append("enter")
    defer { log.append("defer") }
    let r = try body()
    log.append("ok")
    return r
}

// MARK: - Concurrency

actor Accumulator {
    private var total: Int = 0
    func add(_ x: Int) {
        total += x
    }
    func value() -> Int {
        return total
    }
}

// MARK: - Closures

func makeCounter(start: Int) -> () -> Int {
    var current = start
    return {
        current += 1
        return current
    }
}

func evalLazy(_ cond: Bool, _ expr: @autoclosure () -> Int) -> Int {
    return cond ? expr() : -1
}

@main
struct Phase5SwiftProbe {
    static func main() async throws {
        // 1. String / Array / Dictionary
        let uni = "cafe\u{0301}🚀"
        let sliced = String(uni.prefix(4))
        print("STR count=\(uni.count) utf8=\(uni.utf8.count) prefix=\(sliced)")

        let nums = [5, 1, 9, 2, 7, 4]
        let evensDoubled = nums.filter { $0 % 2 == 0 }.map { $0 * 2 }.sorted()
        let sum = nums.reduce(0, +)
        print("ARR evens=\(evensDoubled) sum=\(sum)")

        var dict: [String: Int] = ["beta": 2, "alpha": 1, "gamma": 3]
        dict["delta"] = 4
        let scaled = dict.mapValues { $0 * 10 }
        let pairs = scaled.keys.sorted().map { "\($0):\(scaled[$0]!)" }.joined(separator: ",")
        print("DICT \(pairs)")

        // 2. Generics & Protocol Witnesses
        let b1 = Box(tag: "int", value: 42)
        let b2 = Box(tag: "str", value: "eden")
        let existentials: [any Describable] = [b1, b2, Badge(code: 7)]
        let desc = existentials.map { $0.describe() }.joined(separator: "|")
        let tm = totalMeasure([b1, Box(tag: "int2", value: 12345)])
        print("GEN clamp=\(clamp(150, lo: 0, hi: 100)),\(clamp("z", lo: "a", hi: "m")) measure=\(tm) desc=\(desc)")

        // 3. Closures
        let c = makeCounter(start: 10)
        let hooks: [() -> Int] = [c, c, { c() * 2 }]
        let hookVals = hooks.map { $0() }
        var sideEffects = 0
        let lazyFalse = evalLazy(false, { sideEffects += 1; return 99 }())
        let lazyTrue = evalLazy(true, { sideEffects += 1; return 42 }())
        print("CLOS hooks=\(hookVals) lazy=\(lazyFalse),\(lazyTrue) side=\(sideEffects)")

        // 4. Codable / JSONEncoder / JSONDecoder
        let orig = Manifest(
            id: 5,
            name: "phase5-swift",
            status: .active,
            scores: [10, 20, 30],
            meta: ["a": 1, "b": 2],
            note: "parity"
        )
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys]
        let encoded = try encoder.encode(orig)
        let jsonStr = String(decoding: encoded, as: UTF8.self)
        let decoded = try JSONDecoder().decode(Manifest.self, from: encoded)
        print("CODABLE eq=\(decoded == orig) json=\(jsonStr)")

        // 5. do / try / catch & defer
        var trace: [String] = []
        let okVal = try runWithTrace(&trace) { try validate("swift", 21) }
        var caught = ""
        do {
            _ = try runWithTrace(&trace) { try validate("swift", 999) }
        } catch ProbeError.outOfRange(let bad) {
            caught = "outOfRange(\(bad))"
        } catch {
            caught = "other"
        }
        var caughtEmpty = ""
        do {
            _ = try validate("", 5)
        } catch ProbeError.emptyName {
            caughtEmpty = "emptyName"
        } catch {
            caughtEmpty = "other"
        }
        print("ERR ok=\(okVal) caught=\(caught) empty=\(caughtEmpty) trace=\(trace.joined(separator: ","))")

        // 6. async / await (_Concurrency / Task / actor / TaskGroup)
        let acc = Accumulator()
        let singleTask = Task<Int, Never> {
            await acc.add(100)
            return 100
        }
        let singleVal = await singleTask.value
        let groupSum = await withTaskGroup(of: Int.self) { group -> Int in
            for i in 1...8 {
                group.addTask {
                    await acc.add(i * i)
                    return i * i
                }
            }
            var s = 0
            for await v in group {
                s += v
            }
            return s
        }
        let accTotal = await acc.value()
        print("ASYNC single=\(singleVal) group=\(groupSum) actor=\(accTotal)")

        // 7. Foundation bridging: NSString, URL, ProcessInfo, FileManager
        let ns: NSString = ("eden-swift-phase5" as NSString)
        let sub: String = ns.substring(with: NSRange(location: 5, length: 5))
        let upper: String = ns.uppercased
        print("NSSTR len=\(ns.length) sub=\(sub) upper=\(upper)")

        let url = URL(fileURLWithPath: "/usr/local/bin")
            .appendingPathComponent("swift-probe")
            .appendingPathExtension("txt")
        print("URL path=\(url.path) last=\(url.lastPathComponent) ext=\(url.pathExtension) parent=\(url.deletingLastPathComponent().path)")

        let pi = ProcessInfo.processInfo
        let envVal = pi.environment["EDEN_SWIFT_PROBE_ENV"] ?? "unset"
        print("PROC name=\(pi.processName) argc_ok=\(pi.arguments.count >= 1) env=\(envVal)")

        let fm = FileManager.default
        let tmpRoot = pi.environment["TMPDIR"] ?? "/tmp"
        let workDir = URL(fileURLWithPath: tmpRoot)
            .appendingPathComponent("hb-phase5-swift-\(pi.processIdentifier)")
        try fm.createDirectory(at: workDir, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: workDir) }

        let fileURL = workDir.appendingPathComponent("sample.txt")
        let payload = Data("eden-swift-fs-ok\n".utf8)
        try payload.write(to: fileURL)
        let exists = fm.fileExists(atPath: fileURL.path)
        let readBack = try Data(contentsOf: fileURL)
        let readStr = String(decoding: readBack, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)
        let attrs = try fm.attributesOfItem(atPath: fileURL.path)
        let fileSize = (attrs[.size] as? NSNumber)?.intValue ?? -1
        let entries = try fm.contentsOfDirectory(atPath: workDir.path).sorted()
        print("FM exists=\(exists) size=\(fileSize) content=\(readStr) entries=\(entries.joined(separator: ","))")

        // 8. Regex (_StringProcessing)
        let re = try Regex("([a-z]+)-([0-9]+)")
        let haystack = "eden-62 and swift-2026!"
        let allMatches = haystack.matches(of: re).map { String(haystack[$0.range]) }
        let firstMatch = haystack.firstMatch(of: re).map { String(haystack[$0.range]) } ?? "none"
        let wholeOk = "eden-62".wholeMatch(of: re) != nil
        let wholeNo = "eden-62!".wholeMatch(of: re) != nil
        var badReThrew = false
        do {
            _ = try Regex("[unclosed")
        } catch {
            badReThrew = true
        }
        print("REGEX all=\(allMatches.joined(separator: ",")) first=\(firstMatch) whole=\(wholeOk),\(wholeNo) invalid_threw=\(badReThrew)")

        // 9. os_log (libswiftos + libsystem_trace)
        let log = OSLog(subsystem: "org.edenos.swift6", category: "probe")
        os_log("HB-PHASE5-OSLOG-DEFAULT code=%{public}d", log: log, type: .default, 42)
        os_log("HB-PHASE5-OSLOG-INFO", log: .default, type: .info)
        print("OSLOG ok=true")

        print("HB-PHASE5-SWIFT-PROBE-DONE")
    }
}
