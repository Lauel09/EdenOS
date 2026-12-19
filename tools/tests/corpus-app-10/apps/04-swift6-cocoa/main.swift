// SPDX-License-Identifier: MPL-2.0
// 04-swift6-cocoa: Unmodified stock-SDK Swift 6.2 Cocoa .app bundle
// (Foundation + Codable + Swift Concurrency Actor + AppKit ObjC runtime bridge
// over the Swift 6.2 dyld overlay).

import Darwin
import Foundation

struct CorpusPayload: Codable, Equatable {
    let app: String
    let values: [Int]
    let checksum: Int
}

actor Accumulator {
    private var total: Int = 0
    func add(_ x: Int) { total += x }
    func value() -> Int { total }
}

@main
struct CorpusSwiftApp {
    static func main() async {
        // 1. Load AppKit framework and verify Cocoa classes are live via ObjC runtime
        let handle = dlopen("/System/Library/Frameworks/AppKit.framework/AppKit", RTLD_LAZY)
        let hasAppKit = (handle != nil &&
                         NSClassFromString("NSApplication") != nil &&
                         NSClassFromString("NSWindow") != nil &&
                         NSClassFromString("NSView") != nil) ? 1 : 0

        // 2. Foundation Codable JSON roundtrip
        let payload = CorpusPayload(app: "CorpusSwiftApp", values: [3, 1, 4, 1, 5, 9, 2, 6], checksum: 31)
        var codableOK = 0
        if let encoded = try? JSONEncoder().encode(payload),
           let decoded = try? JSONDecoder().decode(CorpusPayload.self, from: encoded),
           decoded == payload {
            codableOK = 1
        }

        // 3. Swift 6.2 structured concurrency + Actor isolation
        let acc = Accumulator()
        for v in payload.values {
            await acc.add(v)
        }
        let actorSum = await acc.value()
        let actorOK = (actorSum == 31) ? 1 : 0

        // 4. Bundle identity verification
        let bundleID = Bundle.main.bundleIdentifier ?? ""
        let bundleOK = (bundleID == "org.edenos.CorpusSwiftApp") ? 1 : 0

        print("APP_RESULT 04-swift6-cocoa appkit=\(hasAppKit) codable=\(codableOK) actor=\(actorOK) bundle=\(bundleOK) sum=\(actorSum)")
        fflush(nil)
        exit((hasAppKit == 1 && codableOK == 1 && actorOK == 1 && bundleOK == 1) ? 0 : 1)
    }
}
