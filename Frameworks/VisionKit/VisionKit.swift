// SPDX-License-Identifier: MPL-2.0
// VisionKit.swift — Dual-arch Swift ABI implementation of VisionKit.framework
// for EdenOS (APP-COTEDITOR-VISIONKIT-1).

import AppKit
import CoreGraphics
import Foundation
import ImageIO

@available(macOS 13.0, *)
public final class ImageAnalysis {
    private let _transcript: String
    private let _analysisTypes: ImageAnalyzer.AnalysisTypes

    internal init(transcript: String = "", analysisTypes: ImageAnalyzer.AnalysisTypes = []) {
        self._transcript = transcript
        self._analysisTypes = analysisTypes
    }

    public final var transcript: String {
        return _transcript
    }

    public final func hasResults(for analysisTypes: ImageAnalyzer.AnalysisTypes) -> Bool {
        if _transcript.isEmpty {
            return false
        }
        return !_analysisTypes.intersection(analysisTypes).isEmpty
    }
}

@available(macOS 13.0, *)
public final class ImageAnalyzer: @unchecked Sendable {
    public struct Configuration {
        public let analysisTypes: ImageAnalyzer.AnalysisTypes
        public var locales: [String]

        public init(_ types: ImageAnalyzer.AnalysisTypes) {
            self.analysisTypes = types
            self.locales = []
        }
    }

    public struct AnalysisTypes: OptionSet {
        public var rawValue: UInt

        public init(rawValue: UInt) {
            self.rawValue = rawValue
        }

        public static let text = AnalysisTypes(rawValue: 1 << 0)
        public static let machineReadableCode = AnalysisTypes(rawValue: 1 << 1)
        public static let visualLookUp = AnalysisTypes(rawValue: 1 << 2)
    }

    public init() {}

    public final class var isSupported: Bool {
        return true
    }

    public final class var supportedTextRecognitionLanguages: [String] {
        return ["en-US"]
    }

    public final func analyze(
        _ image: NSImage,
        orientation: CGImagePropertyOrientation,
        configuration: ImageAnalyzer.Configuration
    ) async throws -> ImageAnalysis {
        return ImageAnalysis(transcript: "", analysisTypes: configuration.analysisTypes)
    }

    public final func analyze(
        _ cgImage: CGImage,
        orientation: CGImagePropertyOrientation,
        configuration: ImageAnalyzer.Configuration
    ) async throws -> ImageAnalysis {
        return ImageAnalysis(transcript: "", analysisTypes: configuration.analysisTypes)
    }

    public final func analyze(
        imageAt url: URL,
        orientation: CGImagePropertyOrientation,
        configuration: ImageAnalyzer.Configuration
    ) async throws -> ImageAnalysis {
        return ImageAnalysis(transcript: "", analysisTypes: configuration.analysisTypes)
    }
}

@available(macOS 13.0, *)
@MainActor
public protocol ImageAnalysisOverlayViewDelegate: AnyObject {
    func overlayView(
        _ overlayView: ImageAnalysisOverlayView,
        shouldBeginAt point: CGPoint,
        forAnalysisType analysisType: ImageAnalysisOverlayView.InteractionTypes
    ) -> Bool
    func contentsRect(for overlayView: ImageAnalysisOverlayView) -> CGRect
    func contentView(for overlayView: ImageAnalysisOverlayView) -> NSView?
    func overlayView(_ overlayView: ImageAnalysisOverlayView, shouldHandleKeyDownEvent event: NSEvent) -> Bool
    func overlayView(_ overlayView: ImageAnalysisOverlayView, shouldShowMenuForEvent event: NSEvent, atPoint point: CGPoint) -> Bool
    func overlayView(_ overlayView: ImageAnalysisOverlayView, liveTextButtonDidChangeToVisible visible: Bool)
    func overlayView(_ overlayView: ImageAnalysisOverlayView, highlightSelectedItemsDidChange highlightSelectedItems: Bool)
    func textSelectionDidChange(_ overlayView: ImageAnalysisOverlayView)
    func overlayView(_ overlayView: ImageAnalysisOverlayView, updatedMenuFor menu: NSMenu, for event: NSEvent, at point: CGPoint) -> NSMenu
    func overlayView(_ overlayView: ImageAnalysisOverlayView, needsUpdate menu: NSMenu)
    func overlayView(_ overlayView: ImageAnalysisOverlayView, willOpen menu: NSMenu)
    func overlayView(_ overlayView: ImageAnalysisOverlayView, didClose menu: NSMenu)
    func overlayView(_ overlayView: ImageAnalysisOverlayView, menu: NSMenu, willHighlight menuItem: NSMenuItem?)
}

@available(macOS 13.0, *)
extension ImageAnalysisOverlayViewDelegate {
    @MainActor
    public func overlayView(
        _ overlayView: ImageAnalysisOverlayView,
        shouldBeginAt point: CGPoint,
        forAnalysisType analysisType: ImageAnalysisOverlayView.InteractionTypes
    ) -> Bool {
        return true
    }

    @MainActor
    public func contentsRect(for overlayView: ImageAnalysisOverlayView) -> CGRect {
        return CGRect(x: 0, y: 0, width: 1, height: 1)
    }

    @MainActor
    public func contentView(for overlayView: ImageAnalysisOverlayView) -> NSView? {
        return nil
    }

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, shouldHandleKeyDownEvent event: NSEvent) -> Bool {
        return true
    }

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, shouldShowMenuForEvent event: NSEvent, atPoint point: CGPoint) -> Bool {
        return true
    }

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, liveTextButtonDidChangeToVisible visible: Bool) {}

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, highlightSelectedItemsDidChange highlightSelectedItems: Bool) {}

    @MainActor
    public func textSelectionDidChange(_ overlayView: ImageAnalysisOverlayView) {}

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, updatedMenuFor menu: NSMenu, for event: NSEvent, at point: CGPoint) -> NSMenu {
        return menu
    }

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, needsUpdate menu: NSMenu) {}

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, willOpen menu: NSMenu) {}

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, didClose menu: NSMenu) {}

    @MainActor
    public func overlayView(_ overlayView: ImageAnalysisOverlayView, menu: NSMenu, willHighlight menuItem: NSMenuItem?) {}
}

@available(macOS 13.0, *)
@objc
@MainActor
public final class ImageAnalysisOverlayView: NSView {
    public struct InteractionTypes: OptionSet {
        public var rawValue: UInt

        public init(rawValue: UInt) {
            self.rawValue = rawValue
        }

        public static let automatic = InteractionTypes(rawValue: 1 << 0)
        public static let textSelection = InteractionTypes(rawValue: 1 << 1)
        public static let dataDetectors = InteractionTypes(rawValue: 1 << 2)
        public static let imageSubject = InteractionTypes(rawValue: 1 << 3)
        public static let visualLookUp = InteractionTypes(rawValue: 1 << 4)
        public static let automaticTextOnly = InteractionTypes(rawValue: 1 << 5)
    }

    @available(macOS 14.0, *)
    public struct MenuTag {
        public static let copyImage: Int = 1
        public static let shareImage: Int = 2
        public static let copySubject: Int = 3
        public static let shareSubject: Int = 4
        public static let lookupItem: Int = 5
        public static let recommendedAppItems: Int = 6
    }

    public weak var delegate: (any ImageAnalysisOverlayViewDelegate)?

    public var analysis: ImageAnalysis? {
        didSet {
            if analysis == nil {
                resetSelection()
            }
        }
    }

    public var preferredInteractionTypes: InteractionTypes = []

    public var activeInteractionTypes: InteractionTypes {
        guard analysis != nil else { return [] }
        return preferredInteractionTypes
    }

    public var selectableItemsHighlighted: Bool = false {
        didSet {
            if oldValue != selectableItemsHighlighted {
                delegate?.overlayView(self, highlightSelectedItemsDidChange: selectableItemsHighlighted)
            }
        }
    }

    public weak var trackingImageView: NSImageView?

    public var hasActiveTextSelection: Bool {
        return !selectedRanges.isEmpty
    }

    public var text: String {
        return analysis?.transcript ?? ""
    }

    public var selectedText: String {
        guard let transcript = analysis?.transcript, !selectedRanges.isEmpty else {
            return ""
        }
        return selectedRanges.map { String(transcript[$0]) }.joined(separator: "\n")
    }

    public var selectedRanges: [Range<String.Index>] = []

    public var contentsRect: CGRect {
        if let rect = delegate?.contentsRect(for: self) {
            return rect
        }
        return bounds
    }

    public var liveTextButtonVisible: Bool {
        return false
    }

    public var isSupplementaryInterfaceHidden: Bool = false

    public var supplementaryInterfaceContentInsets: NSEdgeInsets = NSEdgeInsets()

    public var supplementaryInterfaceFont: NSFont?

    @objc
    public override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
    }

    @objc
    public required init?(coder: NSCoder) {
        super.init(coder: coder)
    }

    public convenience init(_ delegate: any ImageAnalysisOverlayViewDelegate) {
        self.init(frame: .zero)
        self.delegate = delegate
    }

    public override func viewDidMoveToSuperview() {
        super.viewDidMoveToSuperview()
    }

    public func resetSelection() {
        if !selectedRanges.isEmpty {
            selectedRanges = []
            delegate?.textSelectionDidChange(self)
        }
    }

    public func setContentsRectNeedsUpdate() {}

    public func hasInteractiveItem(at point: CGPoint) -> Bool {
        return false
    }

    public func hasText(at point: CGPoint) -> Bool {
        return false
    }

    public func hasDataDetector(at point: CGPoint) -> Bool {
        return false
    }

    public func hasSupplementaryInterface(at point: CGPoint) -> Bool {
        return false
    }

    public func analysisHasText(at point: CGPoint) -> Bool {
        return false
    }

    public func setSupplementaryInterfaceHidden(_ hidden: Bool, animated: Bool) {
        isSupplementaryInterfaceHidden = hidden
    }
}
