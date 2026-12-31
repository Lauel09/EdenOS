// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Center "No Messages" placeholder with the blue Start streaming link.
final class PlaceholderView: FlippedView {
    var onStart: (() -> Void)?

    private let titleLabel = NSTextField(labelWithString: "No Messages")
    private let subtitleLabel = NSTextField(wrappingLabelWithString: "")
    private let startButton = NSButton(title: "Start streaming", target: nil, action: nil)

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        setLayerBackground(Theme.contentBackground)
        onAppearanceChange = { [weak self] in
            guard let self = self else { return }
            self.setLayerBackground(Theme.contentBackground)
            self.startButton.contentTintColor = Theme.link
            self.applyStartTitle()
        }
        setup()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func draw(_ dirtyRect: NSRect) {
        Theme.contentBackground.setFill()
        dirtyRect.fill()
    }

    private func applyStartTitle() {
        startButton.attributedTitle = NSAttributedString(string: "Start streaming", attributes: [
            .font: Theme.font(13.5, weight: .medium),
            .foregroundColor: Theme.link
        ])
    }

    private func setup() {
        titleLabel.font = Theme.font(20, weight: .semibold)
        titleLabel.textColor = Theme.placeholderText
        titleLabel.alignment = .center
        titleLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(titleLabel)

        subtitleLabel.font = Theme.font(13, weight: .regular)
        subtitleLabel.textColor = Theme.placeholderText
        subtitleLabel.alignment = .center
        subtitleLabel.maximumNumberOfLines = 3
        subtitleLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(subtitleLabel)

        startButton.isBordered = false
        startButton.bezelStyle = .regularSquare
        startButton.focusRingType = .none
        startButton.target = self
        startButton.action = #selector(startPressed)
        startButton.image = Icons.template("now")
        startButton.imagePosition = .imageLeading
        startButton.imageScaling = .scaleProportionallyDown
        startButton.imageHugsTitle = true
        startButton.contentTintColor = Theme.link
        applyStartTitle()
        startButton.translatesAutoresizingMaskIntoConstraints = false
        addSubview(startButton)

        NSLayoutConstraint.activate([
            titleLabel.centerXAnchor.constraint(equalTo: centerXAnchor),
            titleLabel.centerYAnchor.constraint(equalTo: centerYAnchor, constant: -34),
            titleLabel.leadingAnchor.constraint(greaterThanOrEqualTo: leadingAnchor, constant: 20),

            subtitleLabel.centerXAnchor.constraint(equalTo: centerXAnchor),
            subtitleLabel.topAnchor.constraint(equalTo: titleLabel.bottomAnchor, constant: 9),
            subtitleLabel.leadingAnchor.constraint(greaterThanOrEqualTo: leadingAnchor, constant: 20),
            subtitleLabel.trailingAnchor.constraint(lessThanOrEqualTo: trailingAnchor, constant: -20),

            startButton.centerXAnchor.constraint(equalTo: centerXAnchor),
            startButton.topAnchor.constraint(equalTo: subtitleLabel.bottomAnchor, constant: 16)
        ])
    }

    func configure(title: String = "No Messages", subtitle: String, showButton: Bool) {
        titleLabel.stringValue = title
        subtitleLabel.stringValue = subtitle
        startButton.isHidden = !showButton
    }

    @objc private func startPressed() {
        onStart?()
    }
}
