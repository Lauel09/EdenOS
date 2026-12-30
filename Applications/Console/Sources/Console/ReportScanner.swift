// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import Foundation

enum ReportScanner {
    private static let home = URL(fileURLWithPath: NSHomeDirectory(), isDirectory: true)
    private static let userDiagnostics = URL(fileURLWithPath: NSHomeDirectory())
        .appendingPathComponent("Library/Logs/DiagnosticReports", isDirectory: true)
    private static let systemDiagnostics = URL(fileURLWithPath: "/Library/Logs/DiagnosticReports", isDirectory: true)
    private static let userLogs = URL(fileURLWithPath: NSHomeDirectory())
        .appendingPathComponent("Library/Logs", isDirectory: true)
    private static let systemLogs = URL(fileURLWithPath: "/Library/Logs", isDirectory: true)
    private static let varLogs = URL(fileURLWithPath: "/var/log", isDirectory: true)
    private static let userAppAnalytics = home.appendingPathComponent("Library/Logs/AppAnalytics", isDirectory: true)
    private static let systemAppAnalytics = URL(fileURLWithPath: "/Library/Logs/AppAnalytics", isDirectory: true)
    private static let varAppAnalytics = URL(fileURLWithPath: "/private/var/log/AppAnalytics", isDirectory: true)

    /// One directory to scan for a report source, with the extensions and "Kind" it contributes.
    private struct ScanTarget {
        let url: URL
        let extensions: Set<String>
        let kind: String
        let skipDirectories: Set<String>
        let maxDepth: Int
    }

    private static func targets(for source: ReportSource) -> [ScanTarget] {
        switch source {
        case .logReports:
            // Same places macOS Console uses: plain .log files from the user log directory, the
            // system log directory and /var/log, plus the .ips reports in system DiagnosticReports.
            return [
                ScanTarget(url: userLogs, extensions: ["log"], kind: "User",
                           skipDirectories: ["DiagnosticReports"], maxDepth: 8),
                ScanTarget(url: systemLogs, extensions: ["log"], kind: "System",
                           skipDirectories: ["DiagnosticReports", "Retired"], maxDepth: 6),
                ScanTarget(url: varLogs, extensions: ["log"], kind: "System",
                           skipDirectories: [], maxDepth: 6),
                ScanTarget(url: systemDiagnostics, extensions: ["ips"], kind: "System",
                           skipDirectories: ["Retired"], maxDepth: 2)
            ]
        case .analytics:
            // "Mac Analytics Data" in macOS Console reads AppAnalytics folders (plus the
            // Retired diagnostics folders) and accepts .json / .core_analytics files.
            // These folders are normally absent, which is why Apple's list is often empty.
            return [
                ScanTarget(url: userAppAnalytics, extensions: ["json", "core_analytics"], kind: "User",
                           skipDirectories: [], maxDepth: 3),
                ScanTarget(url: systemAppAnalytics, extensions: ["json", "core_analytics"], kind: "System",
                           skipDirectories: [], maxDepth: 3),
                ScanTarget(url: varAppAnalytics, extensions: ["json", "core_analytics"], kind: "System",
                           skipDirectories: [], maxDepth: 3),
                ScanTarget(url: userDiagnostics.appendingPathComponent("Retired", isDirectory: true),
                           extensions: ["json", "core_analytics"], kind: "User",
                           skipDirectories: [], maxDepth: 2),
                ScanTarget(url: systemDiagnostics.appendingPathComponent("Retired", isDirectory: true),
                           extensions: ["json", "core_analytics"], kind: "System",
                           skipDirectories: [], maxDepth: 2)
            ]
        case .crashes, .spins, .diagnostics:
            let exts = source.fileExtensions
            return [
                ScanTarget(url: userDiagnostics, extensions: exts, kind: "User",
                           skipDirectories: [], maxDepth: 2),
                ScanTarget(url: systemDiagnostics, extensions: exts, kind: "System",
                           skipDirectories: [], maxDepth: 2)
            ]
        }
    }

    static func kindLabel(for url: URL) -> String {
        let ext = url.pathExtension.lowercased()
        switch ext {
        case "ips": return "IPS Report"
        case "crash": return "Crash Report"
        case "json_crash": return "JSON Crash Report"
        case "spin": return "Spin Report"
        case "hang": return "Hang Report"
        case "sample": return "Sample Report"
        case "tailspin": return "Tailspin Report"
        case "diag": return "Diagnostic Report"
        case "panic": return "Panic Report"
        case "shutdownstall": return "Shutdown Stall"
        case "gpurestart": return "GPU Restart"
        case "asl": return "Log Report"
        case "log": return "Log File"
        case "json": return "JSON File"
        case "core_analytics": return "Analytics File"
        case "txt": return "Text File"
        default: return ext.isEmpty ? "Report" : ext.uppercased()
        }
    }

    static func makeReportFile(url: URL, kind: String? = nil, displayName: String? = nil) -> ReportFile {
        let values = try? url.resourceValues(forKeys: [.fileSizeKey, .contentModificationDateKey, .isRegularFileKey])
        let size = Int64(values?.fileSize ?? 0)
        let modified = values?.contentModificationDate ?? (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? Date()
        return ReportFile(url: url, name: url.lastPathComponent, displayName: displayName, kind: kind ?? kindLabel(for: url), size: size, modified: modified)
    }

    static func files(for source: ReportSource) -> [ReportFile] {
        let fm = FileManager.default
        var results: [ReportFile] = []
        var seen = Set<String>()

        for target in targets(for: source) {
            guard let enumerator = fm.enumerator(at: target.url,
                                                 includingPropertiesForKeys: [.isRegularFileKey, .fileSizeKey, .contentModificationDateKey, .isHiddenKey, .isDirectoryKey],
                                                 options: [.skipsHiddenFiles, .skipsPackageDescendants],
                                                 errorHandler: nil) else { continue }
            for case let url as URL in enumerator {
                if enumerator.level > target.maxDepth {
                    enumerator.skipDescendants()
                    continue
                }
                let values = try? url.resourceValues(forKeys: [.isRegularFileKey, .isDirectoryKey])
                if values?.isDirectory == true {
                    if target.skipDirectories.contains(url.lastPathComponent) {
                        enumerator.skipDescendants()
                    }
                    continue
                }
                let ext = url.pathExtension.lowercased()
                guard target.extensions.contains(ext) else { continue }
                guard values?.isRegularFile == true else { continue }
                let key = url.standardizedFileURL.path
                guard !seen.contains(key) else { continue }
                seen.insert(key)
                if source == .crashes {
                    results.append(makeReportFile(url: url, kind: target.kind, displayName: crashDisplayName(for: url)))
                } else {
                    results.append(makeReportFile(url: url, kind: target.kind))
                }
            }
        }
        results.sort { $0.modified > $1.modified }
        return Array(results.prefix(500))
    }

    /// The list column "Process Name": macOS Console shows the crashed process, not the file name.
    private static func crashDisplayName(for url: URL) -> String {
        let fallback = url.lastPathComponent
        let ext = url.pathExtension.lowercased()
        if ext == "ips" || ext == "json_crash" {
            if let handle = try? FileHandle(forReadingFrom: url) {
                defer { try? handle.close() }
                if let data = try? handle.read(upToCount: 4096) {
                    let head = String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1) ?? ""
                    let firstLine = head.split(separator: "\n", maxSplits: 1, omittingEmptySubsequences: false).first.map(String.init) ?? head
                    if let lineData = firstLine.data(using: .utf8),
                       let obj = (try? JSONSerialization.jsonObject(with: lineData)) as? [String: Any] {
                        if let app = obj["app_name"] as? String, !app.isEmpty { return app }
                        if let name = obj["name"] as? String, !name.isEmpty { return name }
                        if let bundle = obj["bundleID"] as? String, !bundle.isEmpty { return bundle }
                    }
                }
            }
        }
        var stem = (fallback as NSString).deletingPathExtension
        if let r = stem.range(of: #"_\d{4}-\d{2}-\d{2}-\d+.*$"#, options: .regularExpression) {
            stem.removeSubrange(r)
        }
        if let r = stem.range(of: #"-\d{4}-\d{2}-\d{2}-\d{6}(?:\.\d+)?$"#, options: .regularExpression) {
            stem.removeSubrange(r)
        }
        return stem.isEmpty ? fallback : stem
    }

    static func preview(for file: ReportFile) -> String {
        let url = file.url
        var isDir: ObjCBool = false
        if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), isDir.boolValue {
            if url.pathExtension.lowercased() == "logarchive" {
                return "This is a log archive package.\nUse File > Open… and choose this .logarchive to load its messages into the log viewer."
            }
            return "This item is a folder."
        }
        let ext = url.pathExtension.lowercased()
        if ext == "asl" {
            return aslPreview(for: url)
        }

        guard let handle = try? FileHandle(forReadingFrom: url) else {
            return "Unable to read this report.\n\nPath: \(url.path)"
        }
        defer { try? handle.close() }
        let limit = 3_000_000
        let data = (try? handle.read(upToCount: limit)) ?? Data()
        let truncated = data.count >= limit && ((try? handle.read(upToCount: 1))?.isEmpty == false)
        var text = String(data: data, encoding: .utf8)
            ?? String(data: data, encoding: .isoLatin1)
            ?? "This report contains binary data and cannot be shown as text."
        if ext == "ips" {
            // Crash reports (bug_type 309) are shown as a clean translated report first, with the
            // full JSON below — exactly like Console. Other .ips reports (Jetsam, analytics)
            // are shown verbatim.
            if let translated = CrashReportFormatter.translatedIfCrash(text) {
                text = translated
            }
        } else if ext == "json_crash" {
            text = prettyJSONReport(text)
        } else if ext == "diag" {
            if let pretty = prettyJSONString(text) { text = pretty }
        }
        if text.isEmpty { text = "(This file is empty.)" }
        if truncated { text += "\n\n… (preview truncated)" }
        return text
    }

    /// ASL log reports in /var/log/DiagnosticMessages are decoded with the system syslog tool.
    private static func aslPreview(for url: URL) -> String {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/syslog")
        process.arguments = ["-f", url.path]
        let outPipe = Pipe()
        let errPipe = Pipe()
        process.standardOutput = outPipe
        process.standardError = errPipe
        process.standardInput = FileHandle.nullDevice
        do {
            try process.run()
        } catch {
            return "Unable to read this log report: \(error.localizedDescription)"
        }
        let outData = outPipe.fileHandleForReading.readDataToEndOfFile()
        _ = errPipe.fileHandleForReading.readDataToEndOfFile()
        process.waitUntilExit()
        var out = String(data: outData, encoding: .utf8)
            ?? String(data: outData, encoding: .isoLatin1)
            ?? ""
        out = out.trimmingCharacters(in: .whitespacesAndNewlines)
        if out.isEmpty {
            return "No readable log entries were found in this ASL log report.\n\nPath: \(url.path)"
        }
        return out
    }

    private static func prettyJSONString(_ s: String) -> String? {
        guard let data = s.data(using: .utf8),
              let obj = try? JSONSerialization.jsonObject(with: data),
              let out = try? JSONSerialization.data(withJSONObject: obj, options: [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes]),
              let str = String(data: out, encoding: .utf8) else { return nil }
        return str
    }

    /// .json_crash files contain JSON on the first line (header) and JSON in the body.
    private static func prettyJSONReport(_ text: String) -> String {
        guard let newline = text.firstIndex(of: "\n") else { return text }
        let header = String(text[..<newline])
        let body = String(text[text.index(after: newline)...])
        var result = prettyJSONString(header) ?? header
        result += "\n\n"
        result += prettyJSONString(body) ?? body
        return result
    }
}
