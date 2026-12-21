// SPDX-License-Identifier: MPL-2.0
// HB-P8-RT-2-objc-swift6-gate.swift
// Unmodified stock-MacOSX.sdk Swift 6 runtime interop probe for P8-RT-2.
import Foundation
import ObjectiveC

@objc class SwiftRT2Box: NSObject {
    @objc var value: Int
    @objc init(value: Int) {
        self.value = value
        super.init()
    }
    @objc func doubled() -> Int {
        return value * 2
    }
}

extension SwiftRT2Box {
    @objc func tripledPlusOne() -> Int {
        return value * 3 + 1
    }
}

class SwiftRT2Generic<T>: NSObject {
    var item: T
    init(_ item: T) {
        self.item = item
        super.init()
    }
}

var fails = 0

func report(_ name: String, _ ok: Bool, _ detail: String) {
    if ok {
        print("PASS \(name) \(detail)")
        print("REF EXACT \(name) 1 1")
    } else {
        print("FAIL \(name) \(detail)")
        print("REF EXACT \(name) 1 0")
        fails += 1
    }
}

// 1. Swift @objc class + extension dispatch via ObjC runtime
do {
    let box = SwiftRT2Box(value: 21)
    let d = box.doubled()
    let t = box.tripledPlusOne()
    let sel = NSSelectorFromString("tripledPlusOne")
    let resp = box.responds(to: sel)
    report("swift6_objc_dispatch", d == 42 && t == 64 && resp, "d=\(d) t=\(t) resp=\(resp)")
}

// 2. Swift class name demangling via class_getName / NSStringFromClass
do {
    let clsName = String(cString: class_getName(SwiftRT2Box.self))
    let nsName = NSStringFromClass(SwiftRT2Box.self)
    let genericObj = SwiftRT2Generic<Int>(99)
    let genName = String(cString: class_getName(type(of: genericObj)))
    let ok = (strstr(clsName, "SwiftRT2Box") != nil) &&
             (strstr(nsName, "SwiftRT2Box") != nil) &&
             (strstr(genName, "SwiftRT2Generic") != nil)
    report("swift6_lazy_class_name", ok, "cls=\(clsName) gen=\(genName)")
}

// 3. Tagged pointer bridging (NSNumber, NSString, NSDate)
do {
    let n = NSNumber(value: 77)
    let s = NSString(string: "hi")
    let d = NSDate(timeIntervalSinceReferenceDate: 100.0)
    let ok = (n.intValue == 77) && (s.isEqual(to: "hi")) && (d.timeIntervalSinceReferenceDate == 100.0)
    report("swift6_tagged_bridging", ok, "n=\(n.intValue) s=\(s) d=\(d.timeIntervalSinceReferenceDate)")
}

// 4. Weak reference zeroing across Swift/ObjC interop
do {
    weak var weakRef: SwiftRT2Box? = nil
    autoreleasepool {
        let tmp = SwiftRT2Box(value: 55)
        weakRef = tmp
        _ = tmp.doubled()
    }
    let ok = (weakRef == nil)
    report("swift6_weak_zeroing", ok, "zeroed=\(ok)")
}

print("SUMMARY FAILS=\(fails)")
exit(fails == 0 ? 0 : 1)
