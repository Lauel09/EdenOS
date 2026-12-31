// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Shared, persisted text size for the report preview pane and for the separate log windows
/// opened by double-clicking a report. Cmd + / Cmd - / Cmd 0 change it from any window and all
/// open report views update live; the choice is remembered for every log window opened later.
enum ReportTextSize {
    static let didChange = Notification.Name("ConsoleCatalina.ReportTextSizeDidChange")
    private static let defaultsKey = "ReportTextFontSize"

    static let defaultSize: CGFloat = 10.5
    static let minimumSize: CGFloat = 8
    static let maximumSize: CGFloat = 22
    static let step: CGFloat = 1

    static var size: CGFloat {
        get {
            let stored = UserDefaults.standard.double(forKey: defaultsKey)
            guard stored > 0 else { return defaultSize }
            return min(max(CGFloat(stored), minimumSize), maximumSize)
        }
        set {
            let halfPoints = (min(max(newValue, minimumSize), maximumSize) * 2).rounded() / 2
            guard abs(halfPoints - size) > 0.01 else { return }
            UserDefaults.standard.set(Double(halfPoints), forKey: defaultsKey)
            NotificationCenter.default.post(name: didChange, object: nil)
        }
    }

    static var titleSize: CGFloat { size + 2 }
    static var metaSize: CGFloat { size }

    static func bigger() { size += step }
    static func smaller() { size -= step }
    static func reset() { size = defaultSize }
}
