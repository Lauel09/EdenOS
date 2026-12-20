// SPDX-License-Identifier: MPL-2.0
// HB-P7-swift-gui-overlays-probe.swift: Dual-arch Swift 6.2 Desktop & GUI Darwin
// overlays runtime probe (compiled unmodified against stock MacOSX.sdk).
// Exercises libswiftCoreFoundation, libswiftIOKit, libswiftQuartzCore, libswiftXPC,
// libswiftUniformTypeIdentifiers, libswiftMetal, and libswiftAppKit.

import AppKit
import CoreFoundation
import CoreGraphics
import Darwin
import Foundation
import IOKit
import Metal
import QuartzCore
import UniformTypeIdentifiers
import XPC

@main
struct SwiftGUIOverlaysProbe {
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
    // 1. CoreFoundation overlay: CGFloat + CFTypeRef equality/hashing
    // ------------------------------------------------------------------
    let cgfA: CGFloat = 12.5
    let cgfB = CGFloat(3.5)
    let cgfSum = cgfA + cgfB
    check("cf_cgfloat_math", cgfSum == 16.0 && Double(cgfSum) == 16.0 && Int(cgfSum) == 16)

    let cfStr1: CFString = "EdenOS-CF" as CFString
    let cfStr2: CFString = ("EdenOS" + "-CF") as CFString
    let cfStr3: CFString = "Different" as CFString
    check(
      "cf_cftyperef_eq_hash",
      CFEqual(cfStr1, cfStr2) && !CFEqual(cfStr1, cfStr3) && CFHash(cfStr1) == CFHash(cfStr2)
    )

    // ------------------------------------------------------------------
    // 2. IOKit overlay: kIOReturn* constants + service matching lookup
    // ------------------------------------------------------------------
    check(
      "iokit_return_codes",
      kIOReturnSuccess == 0
        && kIOReturnError != 0
        && kIOReturnBusy != kIOReturnError
        && kIOReturnNotFound != kIOReturnBusy
        && kIOReturnBadArgument != kIOReturnNotFound
    )
    let matchDict = IOServiceMatching("IOResources")
    let matchOk = (matchDict != nil)
    if let md = matchDict {
      let svc = IOServiceGetMatchingService(kIOMasterPortDefault, md)
      if svc != 0 {
        IOObjectRelease(svc)
      }
    }
    check("iokit_service_matching", matchOk)

    // ------------------------------------------------------------------
    // 3. QuartzCore overlay: CATransform3D math/NSValue + CAFrameRateRange + CALayer
    // ------------------------------------------------------------------
    let tId = CATransform3DIdentity
    let tTrans = CATransform3DMakeTranslation(10.0, 20.0, 30.0)
    let tInv = CATransform3DInvert(tTrans)
    let tBack = CATransform3DConcat(tTrans, tInv)
    check(
      "qc_transform3d_math",
      CATransform3DEqualToTransform(tId, CATransform3DIdentity)
        && !CATransform3DEqualToTransform(tId, tTrans)
        && CATransform3DEqualToTransform(tBack, tId)
    )

    let tVal = NSValue(caTransform3D: tTrans)
    let tUnboxed = tVal.caTransform3DValue
    check("qc_transform3d_nsvalue", CATransform3DEqualToTransform(tTrans, tUnboxed))

    var fr1 = CAFrameRateRange(minimum: 30, maximum: 120, preferred: 60)
    let fr2 = CAFrameRateRange(minimum: 30, maximum: 120, preferred: 60)
    let frEq = (fr1 == fr2 && fr1.preferred == 60)
    fr1.preferred = 120
    check("qc_framerate_range", frEq && fr1 != fr2 && fr1.preferred == 120)

    let layer = CALayer()
    layer.bounds = CGRect(x: 0, y: 0, width: 128, height: 64)
    let timing = CAMediaTimingFunction(name: .easeInEaseOut)
    var cp: [Float] = [0, 0]
    timing.getControlPoint(at: 0, values: &cp)
    check("qc_calayer_timing", layer.bounds.width == 128 && layer.bounds.height == 64 && cp[0] == 0)

    // ------------------------------------------------------------------
    // 4. XPC overlay: dictionary create/get/set + XPC_TYPE_* + XPC_BOOL_* + UUID
    // ------------------------------------------------------------------
    let xdict = xpc_dictionary_create(nil, nil, 0)
    xpc_dictionary_set_int64(xdict, "version", 62)
    xpc_dictionary_set_string(xdict, "os", "EdenOS")
    xpc_dictionary_set_bool(xdict, "gui", true)
    let xVer = xpc_dictionary_get_int64(xdict, "version")
    let xOSPtr = xpc_dictionary_get_string(xdict, "os")
    let xOS = xOSPtr.map { String(cString: $0) } ?? ""
    let xGUI = xpc_dictionary_get_bool(xdict, "gui")
    check(
      "xpc_dict_roundtrip",
      xpc_get_type(xdict) == XPC_TYPE_DICTIONARY && xVer == 62 && xOS == "EdenOS" && xGUI == true
    )

    let xTrueOk = (xpc_get_type(XPC_BOOL_TRUE) == XPC_TYPE_BOOL && xpc_bool_get_value(XPC_BOOL_TRUE))
    let xFalseOk = (xpc_get_type(XPC_BOOL_FALSE) == XPC_TYPE_BOOL && !xpc_bool_get_value(XPC_BOOL_FALSE))
    check("xpc_bool_globals", xTrueOk && xFalseOk)

    let uuidBytes: [UInt8] = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]
    let xUUID = uuidBytes.withUnsafeBufferPointer { xpc_uuid_create($0.baseAddress!) }
    let gotPtr = xpc_uuid_get_bytes(xUUID)
    check(
      "xpc_uuid_roundtrip",
      xpc_get_type(xUUID) == XPC_TYPE_UUID && gotPtr?[0] == 1 && gotPtr?[15] == 16
    )

    // ------------------------------------------------------------------
    // 5. UniformTypeIdentifiers overlay: UTType constants, init, conformance
    // ------------------------------------------------------------------
    let utPlain = UTType.plainText
    let utUTF8 = UTType.utf8PlainText
    let utJSON = UTType.json
    let utPNG = UTType.png
    let utJPEG = UTType.jpeg
    let utPDF = UTType.pdf
    let utDir = UTType.directory
    let utApp = UTType.applicationBundle

    check(
      "ut_core_identifiers",
      utPlain.identifier == "public.plain-text"
        && utUTF8.identifier == "public.utf8-plain-text"
        && utJSON.identifier == "public.json"
        && utPNG.identifier == "public.png"
        && utJPEG.identifier == "public.jpeg"
        && utPDF.identifier == "com.adobe.pdf"
        && utDir.identifier == "public.directory"
        && utApp.identifier == "com.apple.application-bundle"
    )

    let utByExtJSON = UTType(filenameExtension: "json")
    let utByExtPNG = UTType(filenameExtension: "png")
    let utByMime = UTType(mimeType: "text/plain")
    let utById = UTType("public.plain-text")
    check(
      "ut_ext_and_mime_init",
      utByExtJSON?.preferredFilenameExtension == "json"
        && utByExtPNG?.preferredFilenameExtension == "png"
        && utByMime != nil
        && utById == utPlain
        && utPNG.preferredFilenameExtension == "png"
    )

    check(
      "ut_conformance",
      utPlain.conforms(to: utPlain)
        && utPNG.conforms(to: utPNG)
        && !utPNG.conforms(to: utPlain)
        && utApp != utDir
    )

    // ------------------------------------------------------------------
    // 6. Metal overlay: descriptors + device probe + overlay dylib load
    // ------------------------------------------------------------------
    let texDesc = MTLTextureDescriptor()
    texDesc.width = 256
    texDesc.height = 128
    texDesc.pixelFormat = .bgra8Unorm
    let rpDesc = MTLRenderPassDescriptor()
    let sampDesc = MTLSamplerDescriptor()
    sampDesc.minFilter = .linear
    check(
      "metal_descriptors",
      texDesc.width == 256 && texDesc.height == 128 && texDesc.pixelFormat == .bgra8Unorm
        && rpDesc.colorAttachments[0] != nil && sampDesc.minFilter == .linear
    )

    var metalDevOk = true
    if let dev = MTLCreateSystemDefaultDevice() {
      let buf = dev.makeBuffer(length: 256, options: .storageModeShared)
      metalDevOk = (buf != nil && (buf?.length ?? 0) >= 256)
    }
    check("metal_device_or_headless", metalDevOk)

    let metalHandle = dlopen("/usr/lib/swift/libswiftMetal.dylib", RTLD_NOW)
    let metalSym = metalHandle.flatMap { dlsym($0, "$s5Metal15MTLLogContainerVMa") }
    check("metal_overlay_dylib", metalHandle != nil && metalSym != nil)

    // ------------------------------------------------------------------
    // 7. AppKit overlay: headless-safe NSColor, NSFont, NSAttributedString,
    //    NSRect/NSEdgeInsets, NSBezierPath + overlay dylib symbol verification
    // ------------------------------------------------------------------
    let color = NSColor(srgbRed: 0.25, green: 0.5, blue: 0.75, alpha: 1.0)
    let colorOk = (abs(color.redComponent - 0.25) < 0.01 && abs(color.alphaComponent - 1.0) < 0.01)
    check("appkit_nscolor_srgb", colorOk)

    let font = NSFont.systemFont(ofSize: 14.0)
    let attrStr = NSAttributedString(
      string: "EdenOS Swift GUI",
      attributes: [.font: font, .foregroundColor: color]
    )
    check("appkit_font_and_attrstr", !font.fontName.isEmpty && attrStr.string == "EdenOS Swift GUI")

    let rect = NSRect(origin: NSPoint(x: 4, y: 8), size: NSSize(width: 320, height: 240))
    let insets = NSEdgeInsets(top: 10, left: 12, bottom: 10, right: 12)
    let path = NSBezierPath(rect: rect)
    check(
      "appkit_geometry_and_path",
      rect.width == 320 && rect.height == 240 && insets.top == 10 && insets.left == 12
        && path.bounds.width == 320
    )

    let appkitHandle = dlopen("/usr/lib/swift/libswiftAppKit.dylib", RTLD_NOW)
    let appMainSym = appkitHandle.flatMap {
      dlsym($0, "$s6AppKit17NSApplicationMainys5Int32VAD_SpySpys4Int8VGSgGtF")
    }
    let colorLitSym = appkitHandle.flatMap {
      dlsym($0, "$sSo7NSColorC6AppKitE16_colorLiteralRed5green4blue5alphaABSf_S3ftcfC")
    }
    check("appkit_overlay_dylib", appkitHandle != nil && appMainSym != nil && colorLitSym != nil)

    print("FAILS=\(fails)")
    print("HB-P7-SWIFT-GUI-OVERLAYS-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
