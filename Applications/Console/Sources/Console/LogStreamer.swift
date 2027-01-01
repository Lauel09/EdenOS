// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import Foundation

protocol LogStreamerDelegate: AnyObject {
    func logStreamer(_ streamer: LogStreamer, didReceive messages: [LogMessage])
    func logStreamer(_ streamer: LogStreamer, didUpdateActivityNames names: [UInt64: String])
    func logStreamer(_ streamer: LogStreamer, didFailWithMessage message: String)
    func logStreamer(_ streamer: LogStreamer, didStopUnexpectedly message: String)
}

/// Drives `/usr/bin/log` for live streaming, recent history and `.logarchive` loading.
/// Parsing happens on background queues; batches are coalesced onto the main queue.
final class LogStreamer {
    weak var delegate: LogStreamerDelegate?

    var includeInfo = true
    var includeDebug = true
    var tracksActivities = false

    private(set) var isStreaming = false
    private(set) var isLoading = false

    private var streamProcess: Process?
    private var activityProcess: Process?
    private var showProcess: Process?

    private let lock = NSLock()
    private var pendingMessages: [LogMessage] = []
    private var pendingNames: [UInt64: String] = [:]
    private var flushScheduled = false
    private var generation: UInt64 = 0

    private let streamReadQueue = DispatchQueue(label: "console.stream.read", qos: .userInitiated)
    private let activityReadQueue = DispatchQueue(label: "console.activity.read", qos: .utility)
    private let showReadQueue = DispatchQueue(label: "console.show.read", qos: .userInitiated)

    // MARK: Generation / batching

    private func bumpGeneration() -> UInt64 {
        lock.lock()
        generation &+= 1
        let gen = generation
        pendingMessages.removeAll(keepingCapacity: false)
        pendingNames.removeAll(keepingCapacity: false)
        flushScheduled = false
        lock.unlock()
        return gen
    }

    private func enqueue(messages: [LogMessage], gen: UInt64) {
        guard !messages.isEmpty else { return }
        var schedule = false
        lock.lock()
        if gen == generation {
            if pendingMessages.isEmpty { schedule = !flushScheduled }
            pendingMessages.append(contentsOf: messages)
            if schedule { flushScheduled = true }
        }
        lock.unlock()
        if schedule { DispatchQueue.main.async { [weak self] in self?.flush() } }
    }

    private func enqueue(names: [UInt64: String], gen: UInt64) {
        guard !names.isEmpty else { return }
        var schedule = false
        lock.lock()
        if gen == generation {
            if pendingNames.isEmpty { schedule = !flushScheduled }
            for (k, v) in names { pendingNames[k] = v }
            if schedule { flushScheduled = true }
        }
        lock.unlock()
        if schedule { DispatchQueue.main.async { [weak self] in self?.flush() } }
    }

    private func flush() {
        lock.lock()
        let messages = pendingMessages
        let names = pendingNames
        pendingMessages.removeAll(keepingCapacity: true)
        pendingNames.removeAll(keepingCapacity: true)
        flushScheduled = false
        lock.unlock()

        if !names.isEmpty { delegate?.logStreamer(self, didUpdateActivityNames: names) }
        guard !messages.isEmpty else { return }
        // Keep each main-thread batch reasonably small so the table stays responsive.
        let chunkSize = 500
        var start = 0
        while start < messages.count {
            let end = min(start + chunkSize, messages.count)
            delegate?.logStreamer(self, didReceive: Array(messages[start..<end]))
            start = end
        }
    }

    private func makeFormatter() -> DateFormatter {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "yyyy-MM-dd HH:mm:ss.SSSSSSZZZ"
        return f
    }

    // MARK: Process reading

    private func launchReader(process: Process,
                              pipe: Pipe,
                              errorPipe: Pipe?,
                              queue: DispatchQueue,
                              gen: UInt64,
                              onLine: @escaping (Data, DateFormatter, UInt64) -> Void,
                              completion: ((Int32, String?) -> Void)? = nil) {
        queue.async { [weak self] in
            guard let self = self else { return }
            let handle = pipe.fileHandleForReading
            let formatter = self.makeFormatter()
            var buffer = Data()
            let chunkSize = 65_536
            while true {
                let data: Data
                do {
                    data = try handle.read(upToCount: chunkSize) ?? Data()
                } catch {
                    break
                }
                if data.isEmpty { break }
                buffer.append(data)
                while let nl = buffer.firstIndex(of: 0x0A) {
                    let line = buffer.subdata(in: buffer.startIndex..<nl)
                    buffer.removeSubrange(buffer.startIndex...nl)
                    if !line.isEmpty { autoreleasepool { onLine(line, formatter, gen) } }
                }
                if buffer.count > 8_000_000 { buffer.removeAll(keepingCapacity: true) }
            }
            if !buffer.isEmpty { autoreleasepool { onLine(buffer, formatter, gen) } }

            var status: Int32 = 0
            var errorText: String?
            if let errorPipe = errorPipe {
                let errData = errorPipe.fileHandleForReading.readDataToEndOfFile()
                errorText = String(data: errData, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines)
            }
            if process.isRunning { process.waitUntilExit() }
            status = process.terminationStatus
            if let completion = completion {
                DispatchQueue.main.async { completion(status, errorText) }
            }
        }
    }

    @discardableResult
    private func configure(_ process: Process, args: [String], stdout: Pipe, stderr: Any?) -> Bool {
        process.executableURL = URL(fileURLWithPath: "/usr/bin/log")
        process.arguments = args
        process.standardOutput = stdout
        process.standardInput = FileHandle.nullDevice
        if let stderr = stderr { process.standardError = stderr } else { process.standardError = FileHandle.nullDevice }
        do {
            try process.run()
            return true
        } catch {
            return false
        }
    }

    // MARK: Live streaming

    func startStreaming() -> String? {
        stopStreaming()
        let gen = bumpGeneration()

        let level = includeDebug ? "debug" : (includeInfo ? "info" : "default")
        let process = Process()
        let pipe = Pipe()
        let errPipe = Pipe()
        guard configure(process, args: ["stream", "--style", "ndjson", "--level", level], stdout: pipe, stderr: errPipe) else {
            return "Unable to launch /usr/bin/log."
        }
        streamProcess = process
        isStreaming = true

        launchReader(process: process,
                     pipe: pipe,
                     errorPipe: errPipe,
                     queue: streamReadQueue,
                     gen: gen,
                     onLine: { [weak self] line, formatter, gen in
                         guard let self = self else { return }
                         if let message = LogMessage.parse(ndjsonLine: line, formatter: formatter) {
                             self.enqueue(messages: [message], gen: gen)
                         }
                     },
                     completion: { [weak self, weak process] _, errorText in
                         guard let self = self, let process = process, self.streamProcess === process else { return }
                         if self.isStreaming {
                             self.isStreaming = false
                             self.streamProcess = nil
                             let trimmed = errorText?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
                             let reason: String
                             if !trimmed.isEmpty {
                                 reason = trimmed
                             } else if process.terminationReason == .uncaughtSignal {
                                 reason = "Log streaming was interrupted."
                             } else {
                                 reason = "Log streaming stopped unexpectedly."
                             }
                             self.delegate?.logStreamer(self, didStopUnexpectedly: reason)
                         }
                     })

        if tracksActivities { startActivityStream(gen: gen) }
        return nil
    }

    private func currentGeneration() -> UInt64 {
        lock.lock()
        defer { lock.unlock() }
        return generation
    }

    func setActivityTracking(_ enabled: Bool) {
        tracksActivities = enabled
        if enabled {
            if isStreaming && activityProcess == nil {
                startActivityStream(gen: currentGeneration())
            }
        } else {
            if let p = activityProcess, p.isRunning { p.terminate() }
            activityProcess = nil
        }
    }

    private func startActivityStream(gen: UInt64) {
        let process = Process()
        let pipe = Pipe()
        guard configure(process, args: ["stream", "--style", "ndjson", "--type", "activity"], stdout: pipe, stderr: nil) else { return }
        activityProcess = process
        launchReader(process: process, pipe: pipe, errorPipe: nil, queue: activityReadQueue, gen: gen) { [weak self] line, _, gen in
            guard let self = self,
                  let obj = try? JSONSerialization.jsonObject(with: line),
                  let dict = obj as? [String: Any] else { return }
            let eventType = dict["eventType"] as? String ?? ""
            guard eventType == "activityCreateEvent" || dict["activityName"] != nil else { return }
            let id = (dict["activityIdentifier"] as? NSNumber)?.uint64Value ?? 0
            guard id != 0 else { return }
            let name = (dict["activityName"] as? String) ?? (dict["eventMessage"] as? String) ?? ""
            let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
            if !trimmed.isEmpty {
                self.enqueue(names: [id: trimmed], gen: gen)
            }
        }
    }

    func stopStreaming() {
        isStreaming = false
        _ = bumpGeneration()
        if let p = streamProcess, p.isRunning { p.terminate() }
        streamProcess = nil
        if let p = activityProcess, p.isRunning { p.terminate() }
        activityProcess = nil
    }

    // MARK: Recent history / archives

    func loadRecent(seconds: Int = 60, completion: @escaping (String?) -> Void) {
        var args = ["show", "--last", "\(seconds)s", "--style", "ndjson"]
        if includeDebug {
            args += ["--info", "--debug"]
        } else if includeInfo {
            args += ["--info"]
        }
        runShow(args: args, completion: completion)
    }

    func loadArchive(url: URL, completion: @escaping (String?) -> Void) {
        runShow(args: ["show", "--archive", url.path, "--style", "ndjson", "--info", "--debug"], completion: completion)
    }

    private func runShow(args: [String], completion: @escaping (String?) -> Void) {
        if let existing = showProcess, existing.isRunning { existing.terminate() }
        showProcess = nil
        let gen = bumpGeneration()
        isLoading = true

        let process = Process()
        let pipe = Pipe()
        let errPipe = Pipe()
        guard configure(process, args: args, stdout: pipe, stderr: errPipe) else {
            isLoading = false
            completion("Unable to launch /usr/bin/log.")
            return
        }
        showProcess = process

        let queue = showReadQueue
        queue.async { [weak self] in
            guard let self = self else { return }
            let handle = pipe.fileHandleForReading
            let formatter = self.makeFormatter()
            var buffer = Data()
            while true {
                let data: Data
                do { data = try handle.read(upToCount: 65_536) ?? Data() } catch { break }
                if data.isEmpty { break }
                buffer.append(data)
                while let nl = buffer.firstIndex(of: 0x0A) {
                    let line = buffer.subdata(in: buffer.startIndex..<nl)
                    buffer.removeSubrange(buffer.startIndex...nl)
                    autoreleasepool {
                        if let message = LogMessage.parse(ndjsonLine: line, formatter: formatter) {
                            self.enqueue(messages: [message], gen: gen)
                        }
                    }
                }
            }
            if !buffer.isEmpty {
                autoreleasepool {
                    if let message = LogMessage.parse(ndjsonLine: buffer, formatter: formatter) {
                        self.enqueue(messages: [message], gen: gen)
                    }
                }
            }
            let errData = errPipe.fileHandleForReading.readDataToEndOfFile()
            let errText = String(data: errData, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines)
            if process.isRunning { process.waitUntilExit() }
            let status = process.terminationStatus
            DispatchQueue.main.async { [weak self] in
                guard let self = self else { return }
                if self.showProcess === process {
                    self.showProcess = nil
                    self.isLoading = false
                    completion(status == 0 ? nil : (errText?.isEmpty == false ? errText : "The log command could not read that source."))
                }
            }
        }
    }

    func stopAll() {
        stopStreaming()
        if let p = showProcess, p.isRunning { p.terminate() }
        showProcess = nil
        isLoading = false
        _ = bumpGeneration()
    }
}
