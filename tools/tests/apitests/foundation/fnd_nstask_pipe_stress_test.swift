// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// Framework test: repeated NSTask/Process launches on a dispatch background
// queue with fresh NSPipe/NSFileHandle pairs, short-lived children, read-to-EOF
// and waitUntilExit, matching real background work. Each task is scoped to one
// iteration so ARC releases it after reaping.

import Foundation
import Dispatch

@main
struct NSTaskPipeStress {
    static func main() {
        let iterations = 500
        var failures = 0
        print("STRESS start iterations=\(iterations)")
        fflush(stdout)

        let sem = DispatchSemaphore(value: 0)
        DispatchQueue.global().async {
            for i in 0..<iterations {
                autoreleasepool {
                    let task = Process()
                    task.executableURL = URL(fileURLWithPath: "/bin/launchctl")
                    task.arguments = ["list"]
                    let outPipe = Pipe()
                    let errPipe = Pipe()
                    task.standardOutput = outPipe
                    task.standardError = errPipe
                    do {
                        try task.run()
                    } catch {
                        print("CHECK iter_\(i)_run: FAIL error=\(error)")
                        failures += 1
                        return
                    }
                    let outData = outPipe.fileHandleForReading.readDataToEndOfFile()
                    let errData = errPipe.fileHandleForReading.readDataToEndOfFile()
                    task.waitUntilExit()
                    if task.terminationStatus != 0 || outData.isEmpty {
                        print("CHECK iter_\(i)_result: FAIL status=\(task.terminationStatus) out=\(outData.count) err=\(errData.count)")
                        failures += 1
                    }
                }
                if i % 100 == 0 {
                    print("DETAIL progress=\(i)")
                    fflush(stdout)
                }
            }
            print("STRESS done")
            fflush(stdout)
            sem.signal()
        }
        sem.wait()

        print("CHECK stress_500_runs: \(failures == 0 ? "PASS" : "FAIL")")
        print("FAILS=\(failures)")
        print("HB-FND-NSTASK-PIPE-STRESS-DONE")
        exit(failures == 0 ? 0 : 1)
    }
}
