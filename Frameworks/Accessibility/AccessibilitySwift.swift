// SPDX-License-Identifier: MPL-2.0
import Foundation

@available(iOS 17.0, macOS 14.0, tvOS 17.0, watchOS 10.0, *)
public protocol _AccessibilityNotifications {
    associatedtype _Info
    func post()
}

@available(iOS 17.0, macOS 14.0, tvOS 17.0, watchOS 10.0, *)
public enum AccessibilityNotification {
    public struct Announcement: _AccessibilityNotifications {
        public typealias _Info = NSAttributedString

        internal let _attributedMessage: NSAttributedString

        public init(_ announcement: String) {
            self._attributedMessage = NSAttributedString(string: announcement)
        }

        public init(_ announcement: NSAttributedString) {
            self._attributedMessage =
                (announcement.copy() as? NSAttributedString) ?? announcement
        }
    }

    public struct LayoutChanged: _AccessibilityNotifications {
        public typealias _Info = Any?

        internal let _element: Any?

        public init(_ element: Any? = nil) {
            self._element = element
        }
    }

    public struct ScreenChanged: _AccessibilityNotifications {
        public typealias _Info = Any?

        internal let _element: Any?

        public init(_ element: Any? = nil) {
            self._element = element
        }
    }

    public struct PageScrolled: _AccessibilityNotifications {
        public typealias _Info = NSAttributedString

        internal let _attributedMessage: NSAttributedString

        public init(_ announcement: String) {
            self._attributedMessage = NSAttributedString(string: announcement)
        }

        public init(_ announcement: NSAttributedString) {
            self._attributedMessage =
                (announcement.copy() as? NSAttributedString) ?? announcement
        }
    }
}

@available(iOS 17.0, macOS 14.0, tvOS 17.0, watchOS 10.0, *)
extension _AccessibilityNotifications {
    public func post() {
        if let announcement = self as? AccessibilityNotification.Announcement {
            let userInfo: [AnyHashable: Any] = [
                "AXAnnouncementKey": announcement._attributedMessage.string,
                "AXAttributedAnnouncementKey": announcement._attributedMessage,
            ]
            NotificationCenter.default.post(
                name: NSNotification.Name("AXAnnouncementRequested"),
                object: nil,
                userInfo: userInfo
            )
        } else if let layoutChanged = self as? AccessibilityNotification.LayoutChanged {
            NotificationCenter.default.post(
                name: NSNotification.Name("AXLayoutChanged"),
                object: layoutChanged._element
            )
        } else if let screenChanged = self as? AccessibilityNotification.ScreenChanged {
            NotificationCenter.default.post(
                name: NSNotification.Name("AXScreenChanged"),
                object: screenChanged._element
            )
        } else if let pageScrolled = self as? AccessibilityNotification.PageScrolled {
            let userInfo: [AnyHashable: Any] = [
                "AXAnnouncementKey": pageScrolled._attributedMessage.string,
                "AXAttributedAnnouncementKey": pageScrolled._attributedMessage,
            ]
            NotificationCenter.default.post(
                name: NSNotification.Name("AXPageScrolled"),
                object: nil,
                userInfo: userInfo
            )
        }
    }
}
