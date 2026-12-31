// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit
import Foundation

// MARK: - Sources

enum ReportSource: Equatable {
    case crashes
    case spins
    case logReports
    case diagnostics
    case analytics

    var title: String {
        switch self {
        case .crashes: return "Crash Reports"
        case .spins: return "Spin Reports"
        case .logReports: return "Log Reports"
        case .diagnostics: return "Diagnostic Reports"
        case .analytics: return "Mac Analytics Data"
        }
    }

    var symbolName: String {
        switch self {
        case .crashes: return "exclamationmark.triangle"
        case .spins: return "fanblades"
        case .logReports: return "doc.text"
        case .diagnostics: return "wrench.and.screwdriver"
        case .analytics: return "chart.bar"
        }
    }

    var fileExtensions: Set<String> {
        switch self {
        case .crashes: return ["crash", "ips", "json_crash"]
        case .spins: return ["spin", "hang", "sample", "tailspin"]
        case .logReports: return ["asl"]
        case .diagnostics: return ["diag", "panic", "shutdownstall", "gpurestart"]
        case .analytics: return ["ips"]
        }
    }
}

enum SourceKind: Equatable {
    case device
    case reports(ReportSource)
    case systemLog
}

enum MessageFilter: Int {
    case all = 0
    case errorsAndFaults = 1
}

// MARK: - Log message

enum LogLevel: String {
    case `default` = "Default"
    case info = "Info"
    case debug = "Debug"
    case error = "Error"
    case fault = "Fault"
}

struct LogMessage: Identifiable {
    let id = UUID()
    let date: Date
    /// "15:07:45.459156-0500"
    let timeText: String
    /// "2019-10-03 15:07:45.459156-0500"
    let fullTimestampText: String
    let process: String
    let pid: Int
    let subsystem: String
    let category: String
    let message: String
    let formatString: String
    let level: LogLevel
    let activityID: UInt64
    let parentActivityID: UInt64
    let threadID: UInt64
    let senderImagePath: String
    let processImagePath: String
    let searchHaystack: String

    var isErrorOrFault: Bool { level == .error || level == .fault }

    /// First line of the composed message, used as the detail pane headline.
    var titleText: String {
        let lines = message.components(separatedBy: "\n")
        if let first = lines.first(where: { !$0.trimmingCharacters(in: .whitespaces).isEmpty }) {
            return first
        }
        if !formatString.isEmpty { return formatString }
        return subsystem.isEmpty ? "Log Message" : subsystem
    }

    /// Everything after the headline line.
    var bodyText: String {
        let lines = message.components(separatedBy: "\n")
        guard lines.count > 1 else { return "" }
        return lines.dropFirst().joined(separator: "\n")
    }

    static let timestampFormatter: DateFormatter = {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "yyyy-MM-dd HH:mm:ss.SSSSSSZZZ"
        return f
    }()

    static func parse(ndjsonLine line: Data, formatter: DateFormatter) -> LogMessage? {
        guard !line.isEmpty,
              let obj = try? JSONSerialization.jsonObject(with: line),
              let dict = obj as? [String: Any] else { return nil }
        // Activity-only records are handled by the activity stream, not the log table.
        let eventType = dict["eventType"] as? String ?? ""
        if eventType != "logEvent" && !eventType.isEmpty { return nil }

        let timestamp: String
        let date: Date
        if let ts = dict["timestamp"] as? String, !ts.isEmpty {
            timestamp = ts
            date = formatter.date(from: ts) ?? Date()
        } else if let wallNsNum = dict["wall_ns"] as? NSNumber {
            let wallNs = wallNsNum.uint64Value
            date = wallNs > 0 ? Date(timeIntervalSince1970: Double(wallNs) / 1_000_000_000.0) : Date()
            timestamp = formatter.string(from: date)
        } else {
            return nil
        }

        let timeText: String
        if let space = timestamp.firstIndex(of: " ") {
            timeText = String(timestamp[timestamp.index(after: space)...])
        } else {
            timeText = timestamp
        }

        let processPath = (dict["processImagePath"] as? String) ?? (dict["process"] as? String) ?? ""
        var process = (processPath as NSString).lastPathComponent
        if process.isEmpty { process = "kernel" }

        let message = (dict["eventMessage"] as? String)
            ?? (dict["message"] as? String)
            ?? (dict["formatString"] as? String)
            ?? ""
        let formatString = dict["formatString"] as? String ?? ""
        guard !message.isEmpty else { return nil }
        let subsystem = dict["subsystem"] as? String ?? ""
        let category = dict["category"] as? String ?? ""
        let levelRaw = (dict["messageType"] as? String) ?? (dict["level"] as? String) ?? "Default"
        let level = LogLevel(rawValue: levelRaw) ?? levelName(from: levelRaw)
        let pid = (dict["processID"] as? NSNumber)?.intValue
            ?? (dict["pid"] as? NSNumber)?.intValue
            ?? 0
        let activityID = (dict["activityIdentifier"] as? NSNumber)?.uint64Value
            ?? (dict["activity_id"] as? NSNumber)?.uint64Value
            ?? 0
        let parentActivityID = (dict["parentActivityIdentifier"] as? NSNumber)?.uint64Value
            ?? (dict["parent_activity_id"] as? NSNumber)?.uint64Value
            ?? 0
        let threadID = (dict["threadID"] as? NSNumber)?.uint64Value
            ?? (dict["tid"] as? NSNumber)?.uint64Value
            ?? 0
        let senderPath = dict["senderImagePath"] as? String ?? ""
        let haystack = "\(process)\n\(subsystem)\n\(category)\n\(message)".lowercased()

        return LogMessage(date: date,
                          timeText: timeText,
                          fullTimestampText: timestamp,
                          process: process,
                          pid: pid,
                          subsystem: subsystem,
                          category: category,
                          message: message,
                          formatString: formatString,
                          level: level,
                          activityID: activityID,
                          parentActivityID: parentActivityID,
                          threadID: threadID,
                          senderImagePath: senderPath,
                          processImagePath: processPath,
                          searchHaystack: haystack)
    }

    static func levelName(from raw: String) -> LogLevel {
        switch raw.lowercased() {
        case "error": return .error
        case "fault": return .fault
        case "info": return .info
        case "debug": return .debug
        default: return .default
        }
    }

    /// Parser for classic /var/log/system.log lines:
    /// "Dec 29 18:30:00 host process[pid]: message"
    static func parseSystemLog(line: String, formatter: DateFormatter) -> LogMessage? {
        let ns = line as NSString
        guard let regex = try? NSRegularExpression(pattern: #"^([A-Z][a-z]{2}\s+\d+\s+\d{2}:\d{2}:\d{2})\s+\S+\s+([^\[:]+?)(?:\[(\d+)\])?:\s?(.*)$"#),
              let match = regex.firstMatch(in: line, range: NSRange(location: 0, length: ns.length)),
              match.numberOfRanges >= 5 else { return nil }
        func group(_ i: Int) -> String {
            let r = match.range(at: i)
            return r.location == NSNotFound ? "" : ns.substring(with: r)
        }
        let stamp = group(1)
        let process = group(2).trimmingCharacters(in: .whitespaces)
        let pid = Int(group(3)) ?? 0
        let message = group(4)
        let date = formatter.date(from: stamp) ?? Date()
        let timePart: String
        if let lastSpace = stamp.range(of: " ", options: .backwards) {
            timePart = String(stamp[lastSpace.upperBound...])
        } else { timePart = stamp }
        let year = Calendar.current.component(.year, from: Date())
        let full = "\(year) \(stamp)"
        let haystack = "\(process)\n\(message)".lowercased()
        return LogMessage(date: date,
                          timeText: timePart,
                          fullTimestampText: full,
                          process: process,
                          pid: pid,
                          subsystem: "",
                          category: "",
                          message: message,
                          formatString: "",
                          level: .default,
                          activityID: 0,
                          parentActivityID: 0,
                          threadID: 0,
                          senderImagePath: "",
                          processImagePath: process,
                          searchHaystack: haystack)
    }
}

// MARK: - Reports

struct ReportFile: Identifiable, Hashable {
    let id = UUID()
    let url: URL
    /// File name on disk (also used as the title of a separate report window).
    let name: String
    /// Name shown in the report list: the process name for crash reports, otherwise the file name.
    let displayName: String
    let kind: String
    let size: Int64
    let modified: Date

    init(url: URL, name: String, displayName: String? = nil, kind: String, size: Int64, modified: Date) {
        self.url = url
        self.name = name
        self.displayName = displayName ?? name
        self.kind = kind
        self.size = size
        self.modified = modified
    }

    var sizeText: String {
        let formatter = ByteCountFormatter()
        formatter.countStyle = .file
        formatter.allowedUnits = [.useKB, .useMB, .useGB]
        return formatter.string(fromByteCount: size)
    }

    var modifiedText: String {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "MMM d, yyyy 'at' h:mm:ss a"
        return f.string(from: modified)
    }

    static func == (lhs: ReportFile, rhs: ReportFile) -> Bool { lhs.url == rhs.url }
    func hash(into hasher: inout Hasher) { hasher.combine(url) }
}
