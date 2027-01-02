// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// `NSScrollView` subclass supporting TextEdit-style zoom (`Actual Size`,
/// `Zoom In`, `Zoom Out`).
final class ScalingScrollView: NSScrollView {
    static let zoomSteps: [CGFloat] = [0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0]
    static let minScale: CGFloat = 0.25
    static let maxScale: CGFloat = 4.0

    private(set) var scaleFactor: CGFloat = 1.0
    var onScaleChanged: ((CGFloat) -> Void)?

    override var preservesContentDuringLiveResize: Bool { true }

    func setScaleFactor(_ newScale: CGFloat) {
        let clamped = min(max(newScale, Self.minScale), Self.maxScale)
        guard abs(clamped - scaleFactor) > 0.0001 else { return }

        let delta = clamped / scaleFactor
        scaleFactor = clamped

        contentView.scaleUnitSquare(to: NSSize(width: delta, height: delta))
        if let docView = documentView {
            let visibleSize = contentView.bounds.size
            docView.setFrameSize(NSSize(width: max(visibleSize.width, 1), height: max(docView.frame.height, visibleSize.height)))
            docView.needsLayout = true
            docView.needsDisplay = true
        }
        reflectScrolledClipView(contentView)
        onScaleChanged?(scaleFactor)
    }

    @objc func zoomIn(_ sender: Any?) {
        if let next = Self.zoomSteps.first(where: { $0 > scaleFactor + 0.01 }) {
            setScaleFactor(next)
        } else {
            setScaleFactor(Self.maxScale)
        }
    }

    @objc func zoomOut(_ sender: Any?) {
        if let prev = Self.zoomSteps.last(where: { $0 < scaleFactor - 0.01 }) {
            setScaleFactor(prev)
        } else {
            setScaleFactor(Self.minScale)
        }
    }

    @objc func zoomToActualSize(_ sender: Any?) {
        setScaleFactor(1.0)
    }
}
