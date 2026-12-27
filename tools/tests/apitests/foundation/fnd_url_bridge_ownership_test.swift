// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// Framework test: Swift Foundation URL -> NSURL bridging must return an owned
// (+1) object to Swift. An autoreleased (+0) result is over-released by Swift,
// leaving a stale autorelease-pool entry that later corrupts another object
// reusing the address.

import Foundation
import CoreFoundation

@inline(never)
func bridgeFileURL(into storage: inout NSURL?) {
    let ns = URL(fileURLWithPath: "/tmp/eden-url-bridge-ownership-test") as NSURL
    storage = ns
}

@inline(never)
func bridgeHTTPURL(into storage: inout NSURL?) {
    let ns = URL(string: "https://example.com/eden-url-bridge")! as NSURL
    storage = ns
}

@main
struct URLBridgeOwnershipTest {
    static func main() {
        var failures = 0
        func check(_ ok: Bool, _ label: String) {
            print("CHECK \(label): \(ok ? "PASS" : "FAIL")")
            if !ok { failures += 1 }
        }

        var keptFile: NSURL? = nil
        weak var weakFile: NSURL? = nil
        autoreleasepool {
            bridgeFileURL(into: &keptFile)
            weakFile = keptFile
            let rc = Int(CFGetRetainCount(keptFile!))
            print("DETAIL file_url_bridge_retain_count=\(rc)")
        }
        check(weakFile != nil, "file_url_bridge_survives_pool_drain")
        check(keptFile?.path == "/tmp/eden-url-bridge-ownership-test", "file_url_path")

        var keptHTTP: NSURL? = nil
        weak var weakHTTP: NSURL? = nil
        autoreleasepool {
            bridgeHTTPURL(into: &keptHTTP)
            weakHTTP = keptHTTP
            let rc = Int(CFGetRetainCount(keptHTTP!))
            print("DETAIL http_url_bridge_retain_count=\(rc)")
        }
        check(weakHTTP != nil, "http_url_bridge_survives_pool_drain")
        check(keptHTTP?.absoluteString == "https://example.com/eden-url-bridge", "http_url_string")

        autoreleasepool {
            var temp: NSURL? = nil
            bridgeFileURL(into: &temp)
            let pointer = UInt(bitPattern: Unmanaged.passUnretained(temp!).toOpaque())
            temp = nil
            check(pointer != 0, "url_bridge_nonzero_pointer")
        }

        print("FAILS=\(failures)")
        print("HB-FND-URL-BRIDGE-OWNERSHIP-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
