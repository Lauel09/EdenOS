// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Loads our own bundled template PDF icons from Contents/Resources/Icons.
/// Falls back to a code-drawn placeholder if a resource is ever missing, so no
/// SF Symbols or other Apple-provided icon assets are required at runtime.
enum Icons {
    private static var cache: [String: NSImage] = [:]

    private static func iconURL(_ name: String) -> URL? {
        if let url = Bundle.main.url(forResource: name, withExtension: "pdf", subdirectory: "Icons") {
            return url
        }
        if let res = Bundle.main.resourceURL {
            let url = res.appendingPathComponent("Icons/\(name).pdf")
            if FileManager.default.fileExists(atPath: url.path) { return url }
        }
        // Development convenience when running the raw binary from the package directory.
        let dev = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
            .appendingPathComponent("Resources/Icons/\(name).pdf")
        if FileManager.default.fileExists(atPath: dev.path) { return dev }
        return nil
    }

    /// A monochrome template image, tinted by AppKit (contentTintColor) at draw time.
    static func template(_ name: String) -> NSImage {
        if let cached = cache[name] { return cached }
        let image: NSImage
        if let url = iconURL(name), let loaded = NSImage(contentsOf: url) {
            image = loaded
        } else {
            image = fallbackImage(name)
        }
        image.size = NSSize(width: 24, height: 24)
        image.isTemplate = true
        cache[name] = image
        return image
    }

    /// A separate template copy of an icon at a specific point size. `template(_:)` keeps the
    /// shared 24pt original in the cache, so compact controls (titlebar buttons) ask for their
    /// own sized copy instead of resizing the cached one.
    static func resizedTemplate(_ name: String, side: CGFloat) -> NSImage {
        let image: NSImage
        if let url = iconURL(name), let loaded = NSImage(contentsOf: url) {
            image = loaded
        } else {
            image = fallbackImage(name)
        }
        image.size = NSSize(width: side, height: side)
        image.isTemplate = true
        return image
    }

    /// A pre-tinted copy for controls (buttons, etc.) that need a coloured image.
    static func tinted(_ name: String, color: NSColor) -> NSImage {
        let base = template(name)
        let size = base.size
        let out = NSImage(size: size, flipped: false) { rect in
            base.draw(in: rect)
            color.set()
            rect.fill(using: .sourceAtop)
            return true
        }
        out.isTemplate = false
        return out
    }

    /// Convenience for configuring an NSImageView with a template icon and tint.
    static func imageView(_ name: String, tint: NSColor) -> NSImageView {
        let v = NSImageView()
        v.image = template(name)
        v.imageScaling = .scaleProportionallyUpOrDown
        v.contentTintColor = tint
        v.translatesAutoresizingMaskIntoConstraints = false
        return v
    }

    /// Code-drawn fallback (simple ring with the icon's initial) for missing resources.
    private static func fallbackImage(_ name: String) -> NSImage {
        let img = NSImage(size: NSSize(width: 24, height: 24), flipped: false) { rect in
            NSColor.black.setStroke()
            let ring = NSBezierPath(ovalIn: rect.insetBy(dx: 3, dy: 3))
            ring.lineWidth = 1.8
            ring.stroke()
            let initial = String(name.prefix(1)).uppercased() as NSString
            let attrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.systemFont(ofSize: 10, weight: .semibold),
                .foregroundColor: NSColor.black
            ]
            let sz = initial.size(withAttributes: attrs)
            initial.draw(at: NSPoint(x: rect.midX - sz.width / 2, y: rect.midY - sz.height / 2), withAttributes: attrs)
            return true
        }
        return img
    }
}
