// SPDX-License-Identifier: Apache-2.0
// HB-P8-FND-1-bridging-runloop-gate.swift
// Swift 6.2 FoundationEssentials + ObjC bridging + RunLoop/GCD verification probe for P8-FND-1.

import Foundation
import Dispatch

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ cond: Bool) {
    gChecks += 1
    if cond {
        print("CHECK PASS swift_\(name)")
    } else {
        gFails += 1
        print("CHECK FAIL swift_\(name)")
    }
}

private struct Payload: Codable, Equatable {
    let name: String
    let count: Int
    let tags: [String]
}

@main
struct P8Fnd1SwiftProbe {
    static func main() {
        // 1. UUID & Data
        let u1 = UUID()
        let u2 = UUID(uuidString: u1.uuidString)
        check("uuid_roundtrip", u2 == u1 && u1.uuidString.count == 36)

        let raw = Data([0x45, 0x64, 0x65, 0x6E, 0x4F, 0x53]) // "EdenOS"
        check("data_utf8", String(data: raw, encoding: .utf8) == "EdenOS" && raw.count == 6)

        // 2. URL (fileURLWithPath)
        let url = URL(fileURLWithPath: "/tmp/edenos/docs/foundation.txt")
        check("url_components",
              url.scheme == "file" &&
              url.path == "/tmp/edenos/docs/foundation.txt" &&
              url.lastPathComponent == "foundation.txt")

        // 3. Date
        let d1 = Date(timeIntervalSinceReferenceDate: 700_000_000.0)
        let d2 = Date(timeIntervalSinceReferenceDate: 700_000_060.0)
        check("date_interval", abs(d2.timeIntervalSince(d1) - 60.0) < 0.001)

        // 4. JSONEncoder / JSONDecoder
        let orig = Payload(name: "P8-FND-1", count: 18, tags: ["arm64", "amd64"])
        var jsonOK = false
        if let encoded = try? JSONEncoder().encode(orig),
           let decoded = try? JSONDecoder().decode(Payload.self, from: encoded) {
            jsonOK = (decoded == orig)
        }
        check("json_codable_roundtrip", jsonOK)

        // 5. ObjC collection & string bridging
        let arr: NSArray = ["one", "two", "three"] as NSArray
        let dict: NSDictionary = ["k": 42] as NSDictionary
        check("objc_collection_bridging", arr.count == 3 && (dict["k"] as? Int) == 42)

        // 6. DispatchQueue.main + RunLoop.main integration
        var ranMain = false
        DispatchQueue.main.async {
            ranMain = true
        }
        let deadline = Date(timeIntervalSinceNow: 1.0)
        while !ranMain && deadline.timeIntervalSinceNow > 0 {
            RunLoop.main.run(mode: .default, before: Date(timeIntervalSinceNow: 0.05))
        }
        check("runloop_gcd_main", ranMain)

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-P8-FND-1-SWIFT-PROBE-DONE")
        if gFails != 0 {
            exit(1)
        }
    }
}
