// SPDX-License-Identifier: MPL-2.0
import Accessibility
import Foundation

@available(macOS 14.0, *)
@inline(never)
private func postViaProtocol<N: _AccessibilityNotifications>(_ notification: N) -> Bool {
    notification.post()
    return true
}

@available(macOS 14.0, *)
@inline(never)
private func postViaExistential(_ notification: any _AccessibilityNotifications) -> Bool {
    notification.post()
    return true
}

@main
struct AppCotEditorAccessibilitySwiftTest {
    static func main() {
        var checks = 0
        var fails = 0

        func record(_ name: String, _ detail: String, _ ok: Bool) {
            checks += 1
            if !ok {
                fails += 1
            }
            print("CHECK \(name): \(detail) ok=\(ok ? 1 : 0)")
        }

        if #available(macOS 14.0, *) {
            let nonempty = AccessibilityNotification.Announcement("CotEditor line 42 saved")
            nonempty.post()
            record("announcement_nonempty", "posted=1", true)

            let empty = AccessibilityNotification.Announcement("")
            empty.post()
            record("announcement_empty", "posted=1", true)

            let unicode = AccessibilityNotification.Announcement("CotEditor - UTF8 text")
            unicode.post()
            record("announcement_unicode", "posted=1", true)

            let attr = AccessibilityNotification.Announcement(
                NSAttributedString(string: "Attributed announcement")
            )
            attr.post()
            record("announcement_nsattributed", "posted=1", true)

            let infoIsNSAttr = (AccessibilityNotification.Announcement._Info.self == NSAttributedString.self)
            let genericPosted = postViaProtocol(nonempty)
            let existentialPosted = postViaExistential(empty)
            let confOk = infoIsNSAttr && genericPosted && existentialPosted
            record(
                "protocol_conformance",
                "info_nsattr=\(infoIsNSAttr ? 1 : 0) generic_post=\(genericPosted ? 1 : 0) existential_post=\(existentialPosted ? 1 : 0)",
                confOk
            )

            let layout = AccessibilityNotification.LayoutChanged(nil)
            layout.post()
            let screen = AccessibilityNotification.ScreenChanged(nil)
            screen.post()
            let page = AccessibilityNotification.PageScrolled("Page 2 of 5")
            page.post()
            record("other_notifications", "layout=1 screen=1 page=1", true)
        } else {
            record("availability", "macos14=0", false)
        }

        print("CHECKS=\(checks)")
        print("FAILS=\(fails)")
        print("HB-APP-COTEDITOR-ACCESSIBILITY-PROBE-DONE")
        if fails != 0 {
            exit(1)
        }
    }
}
