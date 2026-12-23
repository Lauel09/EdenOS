// SPDX-License-Identifier: MPL-2.0
// app_coteditor_developertoolssupport_test.swift — macOS-clean differential
// parity probe for DeveloperToolsSupport.framework
// (APP-COTEDITOR-DEVELOPERTOOLSSUPPORT-1).

import DeveloperToolsSupport
import Foundation

private var totalChecks = 0
private var totalFails = 0

private func check(_ key: String, _ ok: Bool, _ detail: String) {
    totalChecks += 1
    if ok {
        print("CHECK \(key): PASS \(detail)")
    } else {
        totalFails += 1
        print("CHECK \(key): FAIL \(detail)")
    }
}

private func isHashableSendable<T: Hashable & Sendable>(_ value: T) -> Bool {
    return true
}

@main
struct AppCoteditorDeveloperToolsSupportTest {
    static func main() {
        let mainBundle = Bundle.main
        let fdnBundle = Bundle(for: NSString.self)

        // 1. ColorResource construction, equality, hashing & Hashable/Sendable conformance
        let c1 = ColorResource(name: "AccentColor", bundle: mainBundle)
        let c2 = ColorResource(name: "AccentColor", bundle: mainBundle)
        let c3 = ColorResource(name: "EditorBackground", bundle: mainBundle)
        let c4 = ColorResource(name: "AccentColor", bundle: fdnBundle)

        let colorSet: Set<ColorResource> = [c1, c2, c3, c4]
        let expectedColorCount = (mainBundle === fdnBundle) ? 2 : 3
        let colorOk = isHashableSendable(c1)
            && (c1 == c2)
            && (c1.hashValue == c2.hashValue)
            && (c1 != c3)
            && (colorSet.count == expectedColorCount)
        check("color_resource_hashable_equatable", colorOk, "equal=true distinct=true")

        // 2. ImageResource construction, equality, hashing & Hashable/Sendable conformance
        let i1 = ImageResource(name: "DocumentIcon", bundle: mainBundle)
        let i2 = ImageResource(name: "DocumentIcon", bundle: mainBundle)
        let i3 = ImageResource(name: "SidebarGlyph", bundle: mainBundle)
        let i4 = ImageResource(name: "DocumentIcon", bundle: fdnBundle)

        let imageSet: Set<ImageResource> = [i1, i2, i3, i4]
        let expectedImageCount = (mainBundle === fdnBundle) ? 2 : 3
        let imageOk = isHashableSendable(i1)
            && (i1 == i2)
            && (i1.hashValue == i2.hashValue)
            && (i1 != i3)
            && (imageSet.count == expectedImageCount)
        check("image_resource_hashable_equatable", imageOk, "equal=true distinct=true")

        // 3. Dictionary key usage for both resource types
        var colorMap: [ColorResource: String] = [:]
        colorMap[c1] = "accent"
        colorMap[c3] = "bg"

        var imageMap: [ImageResource: Int] = [:]
        imageMap[i1] = 10
        imageMap[i3] = 20

        let dictOk = colorMap[c2] == "accent"
            && colorMap[c3] == "bg"
            && imageMap[i2] == 10
            && imageMap[i3] == 20
        check("resource_dictionary_keys", dictOk, "lookup=true")

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-COTEDITOR-DEVELOPERTOOLSSUPPORT-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
