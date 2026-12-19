// SPDX-License-Identifier: MPL-2.0
// HB-P7-swift-overlays-probe.swift: Dual-arch Swift Darwin overlay runtime probe
// Exercises libswiftDispatch, libswiftObjectiveC, libswiftCoreGraphics, and
// libswiftFoundation ObjC bridging (compiled unmodified against stock MacOSX.sdk).

import CoreFoundation
import CoreGraphics
import Dispatch
import Foundation
import ObjectiveC

@main
struct SwiftOverlaysProbe {
  static var fails = 0

  static func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    if !cond {
      fails += 1
    }
    if detail.isEmpty {
      print("CHECK \(name) ok=\(cond)")
    } else {
      print("CHECK \(name) ok=\(cond) \(detail)")
    }
  }

  static func main() {
    // ------------------------------------------------------------------
    // 1. ObjectiveC overlay: ObjCBool + NSObject ==
    // ------------------------------------------------------------------
    let obTrue: ObjCBool = true
    let obFalse = ObjCBool(false)
    check("objc_bool_true", obTrue.boolValue == true)
    check("objc_bool_false", obFalse.boolValue == false)
    let obMirror = Mirror(reflecting: obTrue)
    check("objc_bool_mirror", obMirror.subjectType == Bool.self || obMirror.subjectType == ObjCBool.self)

    let nsStr1: NSObject = NSString(string: "EdenOS")
    let nsStr2: NSObject = NSString(string: "EdenOS")
    let nsStr3: NSObject = NSString(string: "Other")
    check("objc_nsobject_eq_str", nsStr1 == nsStr2)
    check("objc_nsobject_ne_str", !(nsStr1 == nsStr3))

    let nsNum1: NSObject = NSNumber(value: 2026)
    let nsNum2: NSObject = NSNumber(value: 2026)
    let nsNum3: NSObject = NSNumber(value: 1999)
    check("objc_nsobject_eq_num", nsNum1 == nsNum2)
    check("objc_nsobject_ne_num", !(nsNum1 == nsNum3))

    // ------------------------------------------------------------------
    // 2. Dispatch overlay: WorkItemFlags, QoS, main.async, bg + semaphore
    // ------------------------------------------------------------------
    var flags: DispatchWorkItemFlags = []
    flags.insert(.barrier)
    check("dispatch_flags_setalgebra", flags.contains(.barrier) && !flags.contains(.detached))
    let qosUnspec = DispatchQoS.unspecified
    check("dispatch_qos_unspecified", qosUnspec == DispatchQoS(qosClass: .unspecified, relativePriority: 0))

    let sem = DispatchSemaphore(value: 0)
    let bgQueue = DispatchQueue(label: "org.edenos.p7.overlays.bg")
    var bgRan = false
    bgQueue.async(group: nil, qos: .unspecified, flags: []) {
      bgRan = true
      sem.signal()
    }
    let bgWait = sem.wait(timeout: .now() + .seconds(5))
    check("dispatch_bg_semaphore", bgWait == .success && bgRan)

    var mainRan = false
    DispatchQueue.main.async(group: nil, qos: .unspecified, flags: []) {
      mainRan = true
    }
    _ = CFRunLoopRunInMode(.defaultMode, 1.0, true)
    check("dispatch_main_async", mainRan)

    // ------------------------------------------------------------------
    // 3. CoreGraphics overlay: CGPoint, CGSize, CGRect, CGContext
    // ------------------------------------------------------------------
    let pt = CGPoint(x: 10.5, y: 20.25)
    let sz = CGSize(width: 100.0, height: 50.0)
    let rect = CGRect(origin: pt, size: sz)
    let inset = rect.insetBy(dx: 5.0, dy: 5.0)
    check(
      "cg_geometry",
      rect.width == 100.0 && rect.height == 50.0 && inset.width == 90.0 && inset.height == 40.0
    )

    let cs = CGColorSpaceCreateDeviceRGB()
    let bitmapInfo = CGImageAlphaInfo.premultipliedLast.rawValue
    let ctx = CGContext(
      data: nil,
      width: 16,
      height: 16,
      bitsPerComponent: 8,
      bytesPerRow: 16 * 4,
      space: cs,
      bitmapInfo: bitmapInfo
    )
    var cgCtxOk = false
    if let ctx = ctx {
      ctx.setFillColor(red: 0.25, green: 0.5, blue: 0.75, alpha: 1.0)
      ctx.fill(CGRect(x: 0, y: 0, width: 16, height: 16))
      if let img = ctx.makeImage() {
        cgCtxOk = (img.width == 16 && img.height == 16)
      }
    }
    check("cg_context_bitmap", cgCtxOk)

    // ------------------------------------------------------------------
    // 4. Foundation ObjC bridging
    // ------------------------------------------------------------------
    let nsNotif = NSNotification(
      name: NSNotification.Name("org.edenos.P7OverlayTest"),
      object: NSString(string: "sender"),
      userInfo: ["count": NSNumber(value: 7)]
    )
    let swiftNotif = nsNotif as Notification
    let notifNameOk = (swiftNotif.name.rawValue == "org.edenos.P7OverlayTest")
    let notifInfoOk = (swiftNotif.userInfo?["count"] as? NSNumber)?.intValue == 7
    check("fdn_notification_from_objc", notifNameOk && notifInfoOk)

    let nsURL = NSURL(fileURLWithPath: "/tmp/eden-swift-test")
    let swiftURL = nsURL as URL
    check(
      "fdn_url_from_objc",
      swiftURL.scheme == "file" && swiftURL.path == "/tmp/eden-swift-test"
    )

    let swiftData = Data([0x45, 0x64, 0x65, 0x6E])
    let nsData = swiftData as NSData
    var firstByte: UInt8 = 0
    nsData.getBytes(&firstByte, length: 1)
    check("fdn_data_to_objc", nsData.length == 4 && firstByte == 0x45)

    let swiftDict: [String: Any] = ["name": "HexFiend", "major": 2]
    let nsDict = swiftDict as NSDictionary
    let dictMajor = (nsDict.object(forKey: "major") as? NSNumber)?.intValue
    check("fdn_dict_to_objc", nsDict.count == 2 && dictMajor == 2)

    let swiftArr: [Int] = [10, 20, 30]
    let nsArr = swiftArr as NSArray
    let arrMid = (nsArr.object(at: 1) as? NSNumber)?.intValue
    check("fdn_array_to_objc", nsArr.count == 3 && arrMid == 20)

    let intVal: Int = -42
    let uintVal: UInt = 99
    let nsInt = intVal as NSNumber
    let nsUInt = uintVal as NSNumber
    check("fdn_int_uint_to_objc", nsInt.intValue == -42 && nsUInt.uintValue == 99)

    let pred = NSPredicate(format: "SELF CONTAINS[cd] %@", "eden")
    check(
      "fdn_nspredicate_format",
      pred.evaluate(with: "Welcome to EdenOS") && !pred.evaluate(with: "Unrelated")
    )

    let hay = "Hex Fiend on EdenOS"
    check(
      "fdn_localized_ci_contains",
      hay.localizedCaseInsensitiveContains("edenos")
        && !hay.localizedCaseInsensitiveContains("missing")
    )

    print("FAILS=\(fails)")
    print("HB-P7-SWIFT-OVERLAYS-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
