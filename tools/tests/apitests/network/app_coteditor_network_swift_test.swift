// SPDX-License-Identifier: MPL-2.0
// MacOS-clean Swift apitest for APP-COTEDITOR-NETWORK-1:
// Exercises Swift Network.framework APIs required by CotEditor 7.2.1:
//   IPv6Address, NWEndpoint.Host, NWEndpoint.Port, NWInterface.InterfaceType,
//   NWError, NWParametersBuilder, ProtocolStackBuilder, TCP,
//   NetworkListener, NetworkConnection, NetworkChannel.send/receive.

import Foundation
import Network

private actor ReadyWaiter {
    private var result: (ready: Bool, port: NWEndpoint.Port?, failed: Bool)?
    private var waiters: [CheckedContinuation<(ready: Bool, port: NWEndpoint.Port?, failed: Bool), Never>] = []

    func resolve(ready: Bool, port: NWEndpoint.Port?, failed: Bool) {
        guard result == nil else { return }
        let res = (ready, port, failed)
        result = res
        let pending = waiters
        waiters.removeAll()
        for w in pending {
            w.resume(returning: res)
        }
    }

    func wait() async -> (ready: Bool, port: NWEndpoint.Port?, failed: Bool) {
        if let r = result { return r }
        return await withCheckedContinuation { cont in
            waiters.append(cont)
        }
    }
}

@main
struct AppCotEditorNetworkSwiftTest {
    static func main() async {
        var checks = 0
        var fails = 0

        func record(_ name: String, _ detail: String, _ ok: Bool) {
            checks += 1
            if !ok { fails += 1 }
            print("CHECK \(name): \(detail) ok=\(ok ? 1 : 0)")
        }

        // 1. IPv6Address static values & parsing
        let v6Any = IPv6Address.any
        let v6Loop = IPv6Address.loopback
        let v6Parsed = IPv6Address("::1")
        let ok1 = v6Any.isAny && !v6Any.isLoopback && v6Loop.isLoopback && v6Any.rawValue.count == 16 && v6Parsed == v6Loop
        record("ipv6_address", "any=\(v6Any.isAny ? 1 : 0) loop=\(v6Loop.isLoopback ? 1 : 0) len=\(v6Any.rawValue.count)", ok1)

        // 2. NWEndpoint.Host, NWEndpoint.Port, NWEndpoint.hostPort
        let port0 = NWEndpoint.Port(rawValue: 0)
        let port8080 = NWEndpoint.Port(rawValue: 8080)
        let hostAny = NWEndpoint.Host.ipv6(.any)
        let ep = NWEndpoint.hostPort(host: hostAny, port: port0 ?? .any)
        let ep2 = NWEndpoint.hostPort(host: .ipv6(.any), port: NWEndpoint.Port(rawValue: 0)!)
        let ok2 = (port0?.rawValue == 0) && (port8080?.rawValue == 8080) && (ep == ep2)
        record("endpoint_host_port", "p0=\(port0?.rawValue ?? 99) p8080=\(port8080?.rawValue ?? 0) eq=\(ep == ep2 ? 1 : 0)", ok2)

        // 3. NWError.posix & Error conformance
        let errA: Error = NWError.posix(.EADDRINUSE)
        let errB = NWError.posix(.EADDRINUSE)
        let errC = NWError.posix(.ECONNREFUSED)
        let isMatch: Bool
        if let nwErr = errA as? NWError {
            isMatch = (nwErr == errB) && (nwErr != errC)
        } else {
            isMatch = false
        }
        record("nwerror_posix", "match=\(isMatch ? 1 : 0)", isMatch)

        // 4. NWParametersBuilder + ProtocolStackBuilder + TCP options + requiredInterfaceType(.loopback)
        let builder = NWParametersBuilder {
            TCP()
                .keepalive(idleTimeInSeconds: 10, count: 3, intervalInSeconds: 5)
                .persistTimeout(30)
                .retransmitConnectionDropTime(60)
        }
        .localEndpoint(.hostPort(host: .ipv6(.any), port: NWEndpoint.Port(rawValue: 0)!))
        .requiredInterfaceType(.loopback)
        let ok4 = (builder.parameters.requiredInterfaceType == .loopback)
        record("parameters_builder_tcp", "loopback=\(ok4 ? 1 : 0)", ok4)

        // 5. Loopback NetworkListener + NetworkConnection send/receive echo
        let waiter = ReadyWaiter()
        var echoOK = false
        var readyOK = false
        var portNonZero = false
        var echoPayload = ""

        do {
            let listener = try NetworkListener(for: nil, using: builder)
            listener.onStateUpdate { l, state in
                switch state {
                case .ready:
                    let p = l.port
                    Task { await waiter.resolve(ready: true, port: p, failed: false) }
                case .failed:
                    Task { await waiter.resolve(ready: false, port: nil, failed: true) }
                case .waiting:
                    break
                default:
                    break
                }
            }

            let serverTask = Task {
                try await listener.run { connection in
                    let (reqData, _) = try await connection.receive(atLeast: 1, atMost: 1024)
                    var reply = Data("ECHO:".utf8)
                    reply.append(reqData)
                    try await connection.send(reply, endOfStream: true)
                }
            }

            let timeoutTask = Task {
                try? await Task.sleep(nanoseconds: 8_000_000_000)
                await waiter.resolve(ready: false, port: nil, failed: false)
            }

            let waitRes = await waiter.wait()
            timeoutTask.cancel()
            readyOK = waitRes.ready && !waitRes.failed
            if let boundPort = waitRes.port, boundPort.rawValue > 0 {
                portNonZero = true
                let clientBuilder = NWParametersBuilder<TCP>({
                    TCP()
                })
                let conn = NetworkConnection(
                    to: .hostPort(host: .ipv6(.loopback), port: boundPort),
                    using: clientBuilder
                )
                let ping = Data("COTEDITOR-NW-PING".utf8)
                try await conn.send(ping, endOfStream: false)

                var received = Data()
                for _ in 0..<8 {
                    let (chunk, meta) = try await conn.receive(atLeast: 1, atMost: 1024)
                    received.append(chunk)
                    if meta.endOfStream || received.count >= "ECHO:COTEDITOR-NW-PING".utf8.count {
                        break
                    }
                }
                echoPayload = String(decoding: received, as: UTF8.self)
                echoOK = (echoPayload == "ECHO:COTEDITOR-NW-PING")
            }

            serverTask.cancel()
            _ = try? await serverTask.value
        } catch {
            echoPayload = "ERR:\(error)"
        }

        let ok5 = readyOK && portNonZero && echoOK
        record("loopback_listener_echo", "ready=\(readyOK ? 1 : 0) port_nz=\(portNonZero ? 1 : 0) echo=\(echoPayload)", ok5)

        print("CHECKS=\(checks)")
        print("FAILS=\(fails)")
        print("HB-APP-COTEDITOR-NETWORK-PROBE-DONE")
        if fails != 0 {
            Foundation.exit(1)
        }
    }
}
