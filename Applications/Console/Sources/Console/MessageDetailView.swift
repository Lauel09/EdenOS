// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

struct ActivitySummary {
    let id: UInt64
    let name: String
    let count: Int
    let process: String
    let firstTimeText: String
    let lastTimeText: String
    let lastTimestampText: String
}

/// Detail pane modelled on macOS Console:
/// - Headline, Subsystem / Category / Details / timestamp
/// - Details toggle reveals the Activity ID / Thread ID / PID row (link becomes "Hide")
///   and appends extended metadata (process, type, format, images, timestamp) below the message.
/// - The full composed message is always shown by default in the system monospaced font.
final class MessageDetailView: FlippedView {
    private let titleLabel = NSTextField(labelWithString: "")
    private let metaRow = NSView()
    private let subsystemLabel = NSTextField(labelWithString: "")
    private let categoryLabel = NSTextField(labelWithString: "")
    private let detailsButton = NSButton(title: "Details", target: nil, action: nil)
    private let timestampLabel = NSTextField(labelWithString: "")

    private let secondMetaRow = NSView()
    private let activityLabel = NSTextField(labelWithString: "")
    private let threadLabel = NSTextField(labelWithString: "")
    private let pidLabel = NSTextField(labelWithString: "")

    private let separator = RuleView(color: Theme.headerSeparator)
    private let bodyScroll = NSScrollView()
    private let bodyTextView = NSTextView()
    private let emptyLabel = NSTextField(labelWithString: "No Message Selected")

    private var separatorTopNormal: NSLayoutConstraint!
    private var separatorTopExpanded: NSLayoutConstraint!

    private(set) var showingDetails = false
    private var currentBody: String = ""
    private var detailsText: String = ""

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        setLayerBackground(Theme.contentBackground)
        onAppearanceChange = { [weak self] in self?.setLayerBackground(Theme.contentBackground) }
        setup()
        showEmpty()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func setup() {
        // Headline
        titleLabel.font = Theme.font(13.5, weight: .semibold)
        titleLabel.textColor = Theme.text
        titleLabel.lineBreakMode = .byTruncatingTail
        titleLabel.maximumNumberOfLines = 1
        titleLabel.cell?.usesSingleLineMode = true
        titleLabel.isSelectable = true
        titleLabel.translatesAutoresizingMaskIntoConstraints = false
        titleLabel.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        titleLabel.setContentHuggingPriority(.defaultLow, for: .horizontal)
        titleLabel.setContentCompressionResistancePriority(.required, for: .vertical)
        addSubview(titleLabel)

        // Metadata row 1: subsystem, category, Details, timestamp
        metaRow.translatesAutoresizingMaskIntoConstraints = false
        addSubview(metaRow)

        for label in [subsystemLabel, categoryLabel] {
            label.font = Theme.font(11.5, weight: .regular)
            label.textColor = Theme.metaText
            label.lineBreakMode = .byTruncatingTail
            label.maximumNumberOfLines = 1
            label.cell?.usesSingleLineMode = true
            label.isSelectable = true
            label.translatesAutoresizingMaskIntoConstraints = false
            label.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
            metaRow.addSubview(label)
        }
        categoryLabel.setContentCompressionResistancePriority(NSLayoutConstraint.Priority(240), for: .horizontal)

        detailsButton.isBordered = false
        detailsButton.bezelStyle = .regularSquare
        detailsButton.focusRingType = .none
        detailsButton.target = self
        detailsButton.action = #selector(toggleDetails)
        detailsButton.translatesAutoresizingMaskIntoConstraints = false
        detailsButton.setContentHuggingPriority(.required, for: .horizontal)
        detailsButton.setContentCompressionResistancePriority(.required, for: .horizontal)
        metaRow.addSubview(detailsButton)
        setDetailsTitle("Details")

        timestampLabel.font = Theme.monoDigits(11, weight: .regular)
        timestampLabel.textColor = Theme.metaText
        timestampLabel.alignment = .right
        timestampLabel.lineBreakMode = .byTruncatingHead
        timestampLabel.maximumNumberOfLines = 1
        timestampLabel.cell?.usesSingleLineMode = true
        timestampLabel.isSelectable = true
        timestampLabel.translatesAutoresizingMaskIntoConstraints = false
        timestampLabel.setContentHuggingPriority(.required, for: .horizontal)
        timestampLabel.setContentCompressionResistancePriority(.required, for: .horizontal)
        metaRow.addSubview(timestampLabel)

        NSLayoutConstraint.activate([
            metaRow.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            metaRow.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),
            metaRow.heightAnchor.constraint(equalToConstant: 18),

            subsystemLabel.leadingAnchor.constraint(equalTo: metaRow.leadingAnchor),
            subsystemLabel.centerYAnchor.constraint(equalTo: metaRow.centerYAnchor),
            subsystemLabel.widthAnchor.constraint(greaterThanOrEqualToConstant: 50),

            categoryLabel.leadingAnchor.constraint(equalTo: subsystemLabel.trailingAnchor, constant: 18),
            categoryLabel.centerYAnchor.constraint(equalTo: metaRow.centerYAnchor),

            detailsButton.leadingAnchor.constraint(equalTo: categoryLabel.trailingAnchor, constant: 16),
            detailsButton.centerYAnchor.constraint(equalTo: metaRow.centerYAnchor),

            timestampLabel.leadingAnchor.constraint(greaterThanOrEqualTo: detailsButton.trailingAnchor, constant: 16),
            timestampLabel.trailingAnchor.constraint(equalTo: metaRow.trailingAnchor),
            timestampLabel.centerYAnchor.constraint(equalTo: metaRow.centerYAnchor)
        ])

        // Metadata row 2 (shown only while Details is expanded)
        secondMetaRow.translatesAutoresizingMaskIntoConstraints = false
        secondMetaRow.isHidden = true
        addSubview(secondMetaRow)

        for label in [activityLabel, threadLabel, pidLabel] {
            label.font = Theme.font(11.5, weight: .regular)
            label.textColor = Theme.metaText
            label.lineBreakMode = .byTruncatingTail
            label.maximumNumberOfLines = 1
            label.cell?.usesSingleLineMode = true
            label.isSelectable = true
            label.translatesAutoresizingMaskIntoConstraints = false
            label.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
            secondMetaRow.addSubview(label)
        }
        NSLayoutConstraint.activate([
            secondMetaRow.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            secondMetaRow.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),
            secondMetaRow.heightAnchor.constraint(equalToConstant: 18),

            activityLabel.leadingAnchor.constraint(equalTo: secondMetaRow.leadingAnchor),
            activityLabel.centerYAnchor.constraint(equalTo: secondMetaRow.centerYAnchor),

            threadLabel.leadingAnchor.constraint(equalTo: activityLabel.trailingAnchor, constant: 18),
            threadLabel.centerYAnchor.constraint(equalTo: secondMetaRow.centerYAnchor),

            pidLabel.leadingAnchor.constraint(equalTo: threadLabel.trailingAnchor, constant: 18),
            pidLabel.centerYAnchor.constraint(equalTo: secondMetaRow.centerYAnchor),
            pidLabel.trailingAnchor.constraint(lessThanOrEqualTo: secondMetaRow.trailingAnchor)
        ])

        // Separator
        addSubview(separator)
        NSLayoutConstraint.activate([
            separator.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            separator.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),
            separator.heightAnchor.constraint(equalToConstant: 1)
        ])

        // Body
        bodyScroll.translatesAutoresizingMaskIntoConstraints = false
        bodyScroll.hasVerticalScroller = true
        bodyScroll.autohidesScrollers = true
        bodyScroll.drawsBackground = false
        bodyScroll.borderType = .noBorder
        bodyScroll.automaticallyAdjustsContentInsets = false
        addSubview(bodyScroll)

        bodyTextView.isEditable = false
        bodyTextView.isSelectable = true
        bodyTextView.drawsBackground = false
        bodyTextView.font = Theme.mono(12)
        bodyTextView.textColor = Theme.text
        bodyTextView.textContainerInset = NSSize(width: 0, height: 2)
        bodyTextView.textContainer?.lineFragmentPadding = 0
        bodyTextView.isVerticallyResizable = true
        bodyTextView.isHorizontallyResizable = false
        bodyTextView.autoresizingMask = [.width]
        bodyTextView.minSize = .zero
        bodyTextView.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        bodyTextView.textContainer?.containerSize = NSSize(width: 100, height: CGFloat.greatestFiniteMagnitude)
        bodyTextView.textContainer?.widthTracksTextView = true
        bodyScroll.documentView = bodyTextView

        // Empty state
        emptyLabel.font = Theme.font(13, weight: .regular)
        emptyLabel.textColor = Theme.subtleText
        emptyLabel.alignment = .center
        emptyLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(emptyLabel)
        NSLayoutConstraint.activate([
            emptyLabel.centerXAnchor.constraint(equalTo: centerXAnchor),
            emptyLabel.centerYAnchor.constraint(equalTo: centerYAnchor)
        ])

        NSLayoutConstraint.activate([
            titleLabel.topAnchor.constraint(equalTo: topAnchor, constant: 13),
            titleLabel.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            titleLabel.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),

            metaRow.topAnchor.constraint(equalTo: titleLabel.bottomAnchor, constant: 7),
            secondMetaRow.topAnchor.constraint(equalTo: metaRow.bottomAnchor, constant: 4),

            bodyScroll.topAnchor.constraint(equalTo: separator.bottomAnchor, constant: 14),
            bodyScroll.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            bodyScroll.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),
            bodyScroll.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -12)
        ])
        separatorTopNormal = separator.topAnchor.constraint(equalTo: metaRow.bottomAnchor, constant: 13)
        separatorTopExpanded = separator.topAnchor.constraint(equalTo: secondMetaRow.bottomAnchor, constant: 11)
        separatorTopNormal.isActive = true
    }

    private func setDetailsTitle(_ title: String) {
        detailsButton.attributedTitle = NSAttributedString(string: title, attributes: [
            .font: Theme.font(11.5, weight: .regular),
            .foregroundColor: Theme.link
        ])
        detailsButton.invalidateIntrinsicContentSize()
    }

    // MARK: Configuration

    private func showContent() {
        emptyLabel.isHidden = true
        titleLabel.isHidden = false
        metaRow.isHidden = false
        separator.isHidden = false
        bodyScroll.isHidden = false
    }

    func configure(message: LogMessage) {
        showContent()
        titleLabel.stringValue = message.titleText
        let subsystem = message.subsystem.isEmpty ? "" : message.subsystem
        let category = message.category.isEmpty ? "" : message.category
        subsystemLabel.stringValue = "Subsystem: \(subsystem)"
        categoryLabel.stringValue = "Category: \(category)"
        timestampLabel.stringValue = message.fullTimestampText

        activityLabel.stringValue = "Activity ID: \(message.activityID)"
        threadLabel.stringValue = "Thread ID: 0x\(String(message.threadID, radix: 16))"
        pidLabel.stringValue = "PID: \(message.pid)"

        // The composed message is shown by default in monospace, including for single-line entries.
        let fullMessage = message.message.isEmpty ? message.formatString : message.message
        currentBody = fullMessage
        showingDetails = false

        var lines: [String] = []
        lines.append("Process: \(message.process) (PID \(message.pid))")
        lines.append("Type: \(message.level.rawValue)")
        if message.activityID != 0 { lines.append("Activity ID: \(message.activityID)") }
        if message.parentActivityID != 0 { lines.append("Parent Activity ID: \(message.parentActivityID)") }
        if !message.formatString.isEmpty { lines.append("Format: \(message.formatString)") }
        if !message.senderImagePath.isEmpty { lines.append("Sender Image: \(message.senderImagePath)") }
        if !message.processImagePath.isEmpty { lines.append("Process Image: \(message.processImagePath)") }
        lines.append("Timestamp: \(message.fullTimestampText)")
        detailsText = lines.joined(separator: "\n")
        applyDetailsState()
    }

    func configure(activity: ActivitySummary) {
        showContent()
        titleLabel.stringValue = activity.name
        subsystemLabel.stringValue = "Subsystem: "
        categoryLabel.stringValue = "Category: Activity"
        timestampLabel.stringValue = activity.lastTimestampText

        activityLabel.stringValue = "Activity ID: \(activity.id)"
        threadLabel.stringValue = "Messages: \(activity.count)"
        pidLabel.stringValue = "Process: \(activity.process)"

        currentBody = """
        Activity ID: \(activity.id)
        Process: \(activity.process)
        Messages: \(activity.count)
        First message: \(activity.firstTimeText)
        Last message: \(activity.lastTimeText)
        """
        showingDetails = false
        detailsText = """
        First message: \(activity.firstTimeText)
        Last message: \(activity.lastTimeText)
        Last timestamp: \(activity.lastTimestampText)
        """
        applyDetailsState()
    }

    private func applyDetailsState() {
        secondMetaRow.isHidden = !showingDetails
        separatorTopNormal.isActive = !showingDetails
        separatorTopExpanded.isActive = showingDetails
        setDetailsTitle(showingDetails ? "Hide" : "Details")

        if showingDetails {
            bodyTextView.string = currentBody.isEmpty ? detailsText : currentBody + "\n\n" + detailsText
        } else {
            bodyTextView.string = currentBody
        }
        bodyTextView.scrollToBeginningOfDocument(nil)
        bodyTextView.layoutSubtreeIfNeeded()
        needsLayout = true
    }

    func showEmpty() {
        currentBody = ""
        detailsText = ""
        showingDetails = false
        emptyLabel.isHidden = false
        titleLabel.isHidden = true
        metaRow.isHidden = true
        secondMetaRow.isHidden = true
        separatorTopExpanded.isActive = false
        separatorTopNormal.isActive = true
        separator.isHidden = true
        bodyScroll.isHidden = true
        setDetailsTitle("Details")
    }

    @objc private func toggleDetails() {
        guard !metaRow.isHidden else { return }
        showingDetails.toggle()
        applyDetailsState()
        layoutSubtreeIfNeeded()
    }
}
