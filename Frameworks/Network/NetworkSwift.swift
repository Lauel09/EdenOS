// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift Network.framework overlay backed by EdenOS C Network.framework.

import Darwin
import Dispatch
import Foundation

// MARK: - C Network.framework bindings (exported by nw_core.c / nw_connection.c)

@_silgen_name("nw_retain")
private func _nw_retain(_ obj: UnsafeMutableRawPointer?) -> UnsafeMutableRawPointer?

@_silgen_name("nw_release")
private func _nw_release(_ obj: UnsafeMutableRawPointer?)

@_silgen_name("nw_endpoint_create_host")
private func _nw_endpoint_create_host(_ hostname: UnsafePointer<CChar>, _ port: UnsafePointer<CChar>) -> UnsafeMutableRawPointer?

@_silgen_name("nw_endpoint_create_address")
private func _nw_endpoint_create_address(_ address: UnsafePointer<sockaddr>) -> UnsafeMutableRawPointer?

@_silgen_name("nw_endpoint_create_url")
private func _nw_endpoint_create_url(_ url: UnsafePointer<CChar>) -> UnsafeMutableRawPointer?

@_silgen_name("nw_endpoint_create_bonjour_service")
private func _nw_endpoint_create_bonjour_service(
    _ name: UnsafePointer<CChar>,
    _ type: UnsafePointer<CChar>,
    _ domain: UnsafePointer<CChar>
) -> UnsafeMutableRawPointer?

@_silgen_name("nw_endpoint_get_port")
private func _nw_endpoint_get_port(_ endpoint: UnsafeMutableRawPointer) -> UInt16

@_silgen_name("nw_error_get_error_domain")
private func _nw_error_get_error_domain(_ error: UnsafeMutableRawPointer) -> Int32

@_silgen_name("nw_error_get_error_code")
private func _nw_error_get_error_code(_ error: UnsafeMutableRawPointer) -> Int32

@_silgen_name("nw_parameters_create")
private func _nw_parameters_create() -> UnsafeMutableRawPointer?

@_silgen_name("nw_parameters_copy")
private func _nw_parameters_copy(_ parameters: UnsafeMutableRawPointer) -> UnsafeMutableRawPointer?

@_silgen_name("nw_parameters_copy_default_protocol_stack")
private func _nw_parameters_copy_default_protocol_stack(_ parameters: UnsafeMutableRawPointer) -> UnsafeMutableRawPointer?

@_silgen_name("nw_parameters_set_local_endpoint")
private func _nw_parameters_set_local_endpoint(_ parameters: UnsafeMutableRawPointer, _ endpoint: UnsafeMutableRawPointer?)

@_silgen_name("nw_parameters_set_reuse_local_address")
private func _nw_parameters_set_reuse_local_address(_ parameters: UnsafeMutableRawPointer, _ reuse: Bool)

@_silgen_name("nw_parameters_set_allow_local_endpoint_reuse")
private func _nw_parameters_set_allow_local_endpoint_reuse(_ parameters: UnsafeMutableRawPointer, _ allow: Bool)

@_silgen_name("nw_parameters_set_required_interface_type")
private func _nw_parameters_set_required_interface_type(_ parameters: UnsafeMutableRawPointer, _ interfaceType: Int32)

@_silgen_name("nw_parameters_set_include_peer_to_peer")
private func _nw_parameters_set_include_peer_to_peer(_ parameters: UnsafeMutableRawPointer, _ include: Bool)

@_silgen_name("nw_protocol_stack_set_transport_protocol")
private func _nw_protocol_stack_set_transport_protocol(_ stack: UnsafeMutableRawPointer, _ options: UnsafeMutableRawPointer)

@_silgen_name("nw_tcp_create_options")
private func _nw_tcp_create_options() -> UnsafeMutableRawPointer?

@_silgen_name("nw_tcp_options_set_no_delay")
private func _nw_tcp_options_set_no_delay(_ options: UnsafeMutableRawPointer, _ noDelay: Bool)

@_silgen_name("nw_tcp_options_set_enable_keepalive")
private func _nw_tcp_options_set_enable_keepalive(_ options: UnsafeMutableRawPointer, _ enable: Bool)

@_silgen_name("nw_tcp_options_set_connection_timeout")
private func _nw_tcp_options_set_connection_timeout(_ options: UnsafeMutableRawPointer, _ timeout: UInt32)

@_silgen_name("nw_content_context_create")
private func _nw_content_context_create(_ identifier: UnsafePointer<CChar>) -> UnsafeMutableRawPointer?

@_silgen_name("nw_content_context_set_is_final")
private func _nw_content_context_set_is_final(_ context: UnsafeMutableRawPointer, _ isFinal: Bool)

@_silgen_name("nw_connection_create")
private func _nw_connection_create(_ endpoint: UnsafeMutableRawPointer, _ parameters: UnsafeMutableRawPointer) -> UnsafeMutableRawPointer?

@_silgen_name("nw_connection_set_queue")
private func _nw_connection_set_queue(_ connection: UnsafeMutableRawPointer, _ queue: DispatchQueue)

@_silgen_name("nw_connection_set_state_changed_handler")
private func _nw_connection_set_state_changed_handler(
    _ connection: UnsafeMutableRawPointer,
    _ handler: (@convention(block) (Int32, UnsafeMutableRawPointer?) -> Void)?
)

@_silgen_name("nw_connection_start")
private func _nw_connection_start(_ connection: UnsafeMutableRawPointer)

@_silgen_name("nw_connection_cancel")
private func _nw_connection_cancel(_ connection: UnsafeMutableRawPointer)

@_silgen_name("nw_connection_send")
private func _nw_connection_send(
    _ connection: UnsafeMutableRawPointer,
    _ content: UnsafeRawPointer?,
    _ context: UnsafeMutableRawPointer?,
    _ isComplete: Bool,
    _ completion: (@convention(block) (UnsafeMutableRawPointer?) -> Void)?
)

@_silgen_name("nw_connection_receive")
private func _nw_connection_receive(
    _ connection: UnsafeMutableRawPointer,
    _ minimumIncompleteLength: UInt32,
    _ maximumLength: UInt32,
    _ completion: @escaping @convention(block) (UnsafeRawPointer?, UnsafeMutableRawPointer?, Bool, UnsafeMutableRawPointer?) -> Void
)

@_silgen_name("nw_listener_create")
private func _nw_listener_create(_ parameters: UnsafeMutableRawPointer) -> UnsafeMutableRawPointer?

@_silgen_name("nw_listener_set_queue")
private func _nw_listener_set_queue(_ listener: UnsafeMutableRawPointer, _ queue: DispatchQueue)

@_silgen_name("nw_listener_set_state_changed_handler")
private func _nw_listener_set_state_changed_handler(
    _ listener: UnsafeMutableRawPointer,
    _ handler: (@convention(block) (Int32, UnsafeMutableRawPointer?) -> Void)?
)

@_silgen_name("nw_listener_set_new_connection_handler")
private func _nw_listener_set_new_connection_handler(
    _ listener: UnsafeMutableRawPointer,
    _ handler: (@convention(block) (UnsafeMutableRawPointer) -> Void)?
)

@_silgen_name("nw_listener_set_advertise_descriptor")
private func _nw_listener_set_advertise_descriptor(_ listener: UnsafeMutableRawPointer, _ descriptor: UnsafeMutableRawPointer?)

@_silgen_name("nw_advertise_descriptor_create_bonjour_service")
private func _nw_advertise_descriptor_create_bonjour_service(
    _ name: UnsafePointer<CChar>?,
    _ type: UnsafePointer<CChar>,
    _ domain: UnsafePointer<CChar>?
) -> UnsafeMutableRawPointer?

@_silgen_name("nw_listener_start")
private func _nw_listener_start(_ listener: UnsafeMutableRawPointer)

@_silgen_name("nw_listener_cancel")
private func _nw_listener_cancel(_ listener: UnsafeMutableRawPointer)

@_silgen_name("nw_listener_get_port")
private func _nw_listener_get_port(_ listener: UnsafeMutableRawPointer) -> UInt16

@_silgen_name("dispatch_data_create")
private func _nw_dispatch_data_create(
    _ buffer: UnsafeRawPointer?,
    _ size: Int,
    _ queue: UnsafeRawPointer?,
    _ destructor: UnsafeRawPointer?
) -> UnsafeMutableRawPointer?

@_silgen_name("dispatch_data_get_size")
private func _nw_dispatch_data_get_size(_ data: UnsafeRawPointer) -> Int

@_silgen_name("dispatch_data_create_map")
private func _nw_dispatch_data_create_map(
    _ data: UnsafeRawPointer,
    _ bufferPtr: UnsafeMutablePointer<UnsafeRawPointer?>,
    _ sizePtr: UnsafeMutablePointer<Int>
) -> UnsafeMutableRawPointer?

@_silgen_name("dispatch_release")
private func _nw_dispatch_release(_ obj: UnsafeMutableRawPointer)

private let _nwSharedQueue = DispatchQueue(label: "org.edenos.network.swift", attributes: .concurrent)

// MARK: - Internal Lock Helper

private final class _NWLock: @unchecked Sendable {
    private var mutex = pthread_mutex_t()

    init() {
        pthread_mutex_init(&mutex, nil)
    }

    deinit {
        pthread_mutex_destroy(&mutex)
    }

    func withLock<T>(_ body: () throws -> T) rethrows -> T {
        pthread_mutex_lock(&mutex)
        defer { pthread_mutex_unlock(&mutex) }
        return try body()
    }
}

// MARK: - NWInterface

public struct NWInterface: Hashable, CustomDebugStringConvertible, Sendable {
    public enum InterfaceType: Hashable, Sendable {
        case other
        case wifi
        case cellular
        case wiredEthernet
        case loopback

        internal var cValue: Int32 {
            switch self {
            case .other: return 0
            case .wifi: return 1
            case .cellular: return 2
            case .wiredEthernet: return 3
            case .loopback: return 4
            }
        }
    }

    public let type: NWInterface.InterfaceType
    public let name: String
    public let index: Int

    internal init(type: InterfaceType = .other, name: String = "", index: Int = 0) {
        self.type = type
        self.name = name
        self.index = index
    }

    public var debugDescription: String {
        return name.isEmpty ? "NWInterface(\(type))" : name
    }
}

// MARK: - IPAddress, IPv4Address, IPv6Address

public protocol IPAddress: Sendable {
    var rawValue: Data { get }
    init?(_ rawValue: Data, _ interface: NWInterface?)
    init?(_ string: String)
    var interface: NWInterface? { get }
    var isLoopback: Bool { get }
    var isLinkLocal: Bool { get }
    var isMulticast: Bool { get }
}

public struct IPv4Address: IPAddress, Hashable, CustomDebugStringConvertible {
    public static let any = IPv4Address(Data([0, 0, 0, 0]))!
    public static let broadcast = IPv4Address(Data([255, 255, 255, 255]))!
    public static let loopback = IPv4Address(Data([127, 0, 0, 1]))!
    public static let allHostsGroup = IPv4Address(Data([224, 0, 0, 1]))!
    public static let allRoutersGroup = IPv4Address(Data([224, 0, 0, 2]))!
    public static let allReportsGroup = IPv4Address(Data([224, 0, 0, 22]))!
    public static let mdnsGroup = IPv4Address(Data([224, 0, 0, 251]))!

    public let rawValue: Data
    public let interface: NWInterface?

    public init?(_ rawValue: Data, _ interface: NWInterface? = nil) {
        guard rawValue.count == 4 else { return nil }
        self.rawValue = Data(rawValue)
        self.interface = interface
    }

    public init?(_ string: String) {
        var addr = in_addr()
        guard string.withCString({ inet_pton(AF_INET, $0, &addr) }) == 1 else {
            return nil
        }
        var bytes = [UInt8](repeating: 0, count: 4)
        withUnsafeBytes(of: addr) { src in
            for i in 0..<4 { bytes[i] = src[i] }
        }
        self.rawValue = Data(bytes)
        self.interface = nil
    }

    public var isLoopback: Bool { rawValue[0] == 127 }
    public var isLinkLocal: Bool { rawValue[0] == 169 && rawValue[1] == 254 }
    public var isMulticast: Bool { (rawValue[0] & 0xF0) == 0xE0 }

    public var debugDescription: String {
        "\(rawValue[0]).\(rawValue[1]).\(rawValue[2]).\(rawValue[3])"
    }

    public static func == (lhs: IPv4Address, rhs: IPv4Address) -> Bool {
        lhs.rawValue == rhs.rawValue && lhs.interface == rhs.interface
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(rawValue)
        hasher.combine(interface)
    }
}

public struct IPv6Address: IPAddress, Hashable, CustomDebugStringConvertible {
    public static let any = IPv6Address(Data([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]))!
    public static let broadcast = IPv6Address(Data([0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]))!
    public static let loopback = IPv6Address(Data([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]))!
    public static let nodeLocalNodes = IPv6Address(Data([0xff, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]))!
    public static let linkLocalNodes = IPv6Address(Data([0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]))!
    public static let linkLocalRouters = IPv6Address(Data([0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2]))!

    public enum Scope: UInt8, Sendable {
        case nodeLocal = 0x1
        case linkLocal = 0x2
        case siteLocal = 0x5
        case organizationLocal = 0x8
        case global = 0xe
    }

    public let rawValue: Data
    public let interface: NWInterface?

    public init?(_ rawValue: Data, _ interface: NWInterface? = nil) {
        guard rawValue.count == 16 else { return nil }
        self.rawValue = Data(rawValue)
        self.interface = interface
    }

    public init?(_ string: String) {
        var addr = in6_addr()
        let baseStr: String
        if let pctIdx = string.firstIndex(of: "%") {
            baseStr = String(string[..<pctIdx])
        } else {
            baseStr = string
        }
        guard baseStr.withCString({ inet_pton(AF_INET6, $0, &addr) }) == 1 else {
            return nil
        }
        var bytes = [UInt8](repeating: 0, count: 16)
        withUnsafeBytes(of: addr) { src in
            for i in 0..<16 { bytes[i] = src[i] }
        }
        self.rawValue = Data(bytes)
        self.interface = nil
    }

    public var isAny: Bool {
        rawValue.allSatisfy { $0 == 0 }
    }

    public var isLoopback: Bool {
        for i in 0..<15 {
            if rawValue[i] != 0 { return false }
        }
        return rawValue[15] == 1
    }

    public var isLinkLocal: Bool {
        rawValue[0] == 0xfe && (rawValue[1] & 0xc0) == 0x80
    }

    public var isMulticast: Bool {
        rawValue[0] == 0xff
    }

    public var isIPv4Mapped: Bool {
        for i in 0..<10 { if rawValue[i] != 0 { return false } }
        return rawValue[10] == 0xff && rawValue[11] == 0xff
    }

    public var asIPv4: IPv4Address? {
        guard isIPv4Mapped else { return nil }
        return IPv4Address(rawValue.subdata(in: 12..<16), interface)
    }

    public var debugDescription: String {
        var addr = in6_addr()
        withUnsafeMutableBytes(of: &addr) { dst in
            for i in 0..<16 { dst[i] = rawValue[i] }
        }
        var buf = [CChar](repeating: 0, count: Int(INET6_ADDRSTRLEN))
        if inet_ntop(AF_INET6, &addr, &buf, socklen_t(buf.count)) != nil {
            return String(cString: buf)
        }
        return "::"
    }

    public static func == (lhs: IPv6Address, rhs: IPv6Address) -> Bool {
        lhs.rawValue == rhs.rawValue && lhs.interface == rhs.interface
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(rawValue)
        hasher.combine(interface)
    }
}

// MARK: - NWEndpoint

public enum NWEndpoint: Hashable, CustomDebugStringConvertible, Sendable {
    case hostPort(host: NWEndpoint.Host, port: NWEndpoint.Port)
    case service(name: String, type: String, domain: String, interface: NWInterface?)
    case unix(path: String)
    case url(URL)

    public enum Host: Hashable, CustomDebugStringConvertible, ExpressibleByStringLiteral, Sendable {
        public typealias StringLiteralType = String

        case name(String, NWInterface?)
        case ipv4(IPv4Address)
        case ipv6(IPv6Address)

        public init(stringLiteral value: String) {
            self.init(value)
        }

        public init(_ string: String) {
            if let v4 = IPv4Address(string) {
                self = .ipv4(v4)
            } else if let v6 = IPv6Address(string) {
                self = .ipv6(v6)
            } else {
                self = .name(string, nil)
            }
        }

        public var interface: NWInterface? {
            switch self {
            case .name(_, let iface): return iface
            case .ipv4(let addr): return addr.interface
            case .ipv6(let addr): return addr.interface
            }
        }

        public var debugDescription: String {
            switch self {
            case .name(let s, _): return s
            case .ipv4(let addr): return addr.debugDescription
            case .ipv6(let addr): return addr.debugDescription
            }
        }
    }

    public struct Port: Hashable, CustomDebugStringConvertible, ExpressibleByIntegerLiteral, RawRepresentable, Sendable {
        public typealias IntegerLiteralType = UInt16
        public typealias RawValue = UInt16

        public static let any = Port(rawValue: 0)!
        public static let ssh = Port(rawValue: 22)!
        public static let smtp = Port(rawValue: 25)!
        public static let http = Port(rawValue: 80)!
        public static let pop = Port(rawValue: 110)!
        public static let imap = Port(rawValue: 143)!
        public static let https = Port(rawValue: 443)!
        public static let imaps = Port(rawValue: 993)!
        public static let socks = Port(rawValue: 1080)!

        public let rawValue: UInt16

        public init?(rawValue: UInt16) {
            self.rawValue = rawValue
        }

        public init(integerLiteral value: UInt16) {
            self.rawValue = value
        }

        public init?(_ service: String) {
            if let num = UInt16(service) {
                self.rawValue = num
                return
            }
            guard let ent = service.withCString({ getservbyname($0, nil) }) else {
                return nil
            }
            let hostOrder = UInt16(bigEndian: UInt16(bitPattern: Int16(truncatingIfNeeded: ent.pointee.s_port)))
            self.rawValue = hostOrder
        }

        public var debugDescription: String {
            return String(rawValue)
        }
    }

    public var interface: NWInterface? {
        switch self {
        case .hostPort(let host, _): return host.interface
        case .service(_, _, _, let iface): return iface
        case .unix, .url: return nil
        }
    }

    public var debugDescription: String {
        switch self {
        case .hostPort(let host, let port):
            if case .ipv6 = host {
                return "[\(host.debugDescription)]:\(port.rawValue)"
            }
            return "\(host.debugDescription):\(port.rawValue)"
        case .service(let name, let type, let domain, _):
            return "\(name).\(type).\(domain)"
        case .unix(let path):
            return path
        case .url(let u):
            return u.absoluteString
        }
    }

    internal func createNWEndpoint() -> UnsafeMutableRawPointer? {
        switch self {
        case .hostPort(let host, let port):
            switch host {
            case .ipv4(let addr):
                var sin = sockaddr_in()
                sin.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
                sin.sin_family = sa_family_t(AF_INET)
                sin.sin_port = port.rawValue.bigEndian
                withUnsafeMutableBytes(of: &sin.sin_addr) { dst in
                    for i in 0..<4 { dst[i] = addr.rawValue[i] }
                }
                return withUnsafePointer(to: &sin) { ptr in
                    ptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                        _nw_endpoint_create_address(sa)
                    }
                }
            case .ipv6(let addr):
                var sin6 = sockaddr_in6()
                sin6.sin6_len = UInt8(MemoryLayout<sockaddr_in6>.size)
                sin6.sin6_family = sa_family_t(AF_INET6)
                sin6.sin6_port = port.rawValue.bigEndian
                withUnsafeMutableBytes(of: &sin6.sin6_addr) { dst in
                    for i in 0..<16 { dst[i] = addr.rawValue[i] }
                }
                return withUnsafePointer(to: &sin6) { ptr in
                    ptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                        _nw_endpoint_create_address(sa)
                    }
                }
            case .name(let hostname, _):
                let portStr = String(port.rawValue)
                return hostname.withCString { h in
                    portStr.withCString { p in
                        _nw_endpoint_create_host(h, p)
                    }
                }
            }
        case .service(let name, let type, let domain, _):
            return name.withCString { n in
                type.withCString { t in
                    domain.withCString { d in
                        _nw_endpoint_create_bonjour_service(n, t, d)
                    }
                }
            }
        case .url(let u):
            return u.absoluteString.withCString { _nw_endpoint_create_url($0) }
        case .unix(let path):
            var sun = sockaddr_un()
            sun.sun_len = UInt8(MemoryLayout<sockaddr_un>.size)
            sun.sun_family = sa_family_t(AF_UNIX)
            let bytes = Array(path.utf8)
            withUnsafeMutableBytes(of: &sun.sun_path) { dst in
                let n = min(bytes.count, dst.count - 1)
                for i in 0..<n { dst[i] = bytes[i] }
                dst[n] = 0
            }
            return withUnsafePointer(to: &sun) { ptr in
                ptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                    _nw_endpoint_create_address(sa)
                }
            }
        }
    }
}

// MARK: - NWError

public enum NWError: Error, CustomDebugStringConvertible, Equatable, Sendable {
    case posix(Darwin.POSIXErrorCode)
    case dns(Int32)
    case tls(Int32)

    public var debugDescription: String {
        switch self {
        case .posix(let code):
            let tag = withUnsafeBytes(of: code) { $0.first.map(Int.init) ?? 0 }
            return "POSIXErrorCode(\(tag))"
        case .dns(let code): return "DNSServiceError(\(code))"
        case .tls(let status): return "TLSError(\(status))"
        }
    }

    public static func == (lhs: NWError, rhs: NWError) -> Bool {
        switch (lhs, rhs) {
        case (.posix(let a), .posix(let b)):
            return withUnsafeBytes(of: a) { ba in
                withUnsafeBytes(of: b) { bb in
                    ba.count == bb.count && ba.elementsEqual(bb)
                }
            }
        case (.dns(let a), .dns(let b)):
            return a == b
        case (.tls(let a), .tls(let b)):
            return a == b
        default:
            return false
        }
    }

    internal static func from(nwError: UnsafeMutableRawPointer?) -> NWError? {
        guard let err = nwError else { return nil }
        let domain = _nw_error_get_error_domain(err)
        let code = _nw_error_get_error_code(err)
        switch domain {
        case 1: // nw_error_domain_posix
            if let posix = Darwin.POSIXErrorCode(rawValue: code) {
                return .posix(posix)
            }
            return .posix(.EIO)
        case 2: // nw_error_domain_dns
            return .dns(code)
        case 3: // nw_error_domain_tls
            return .tls(code)
        default:
            return .posix(.EIO)
        }
    }
}

// MARK: - Protocol Definitions, Options, Metadata & Parameters

public class NWProtocolDefinition: Equatable, CustomDebugStringConvertible, @unchecked Sendable {
    public let name: String

    internal init(name: String) {
        self.name = name
    }

    public static func == (lhs: NWProtocolDefinition, rhs: NWProtocolDefinition) -> Bool {
        lhs.name == rhs.name
    }

    public var debugDescription: String { name }
}

public class NWProtocolOptions: @unchecked Sendable {
    internal init() {}
}

public class NWProtocolMetadata: @unchecked Sendable {
    internal init() {}
}

public class NWProtocol: @unchecked Sendable {
    internal init() {}
}

public final class NWParameters: CustomDebugStringConvertible, @unchecked Sendable {
    public enum ServiceClass: Sendable {
        case bestEffort
        case background
        case interactiveVideo
        case interactiveVoice
        case responsiveData
        case signaling
    }

    public enum MultipathServiceType: Sendable {
        case disabled
        case handover
        case interactive
        case aggregate
    }

    public enum ExpiredDNSBehavior: Sendable {
        case systemDefault
        case allow
        case prohibit
    }

    internal let nw: UnsafeMutableRawPointer
    private let lock = _NWLock()

    private var _localEndpoint: NWEndpoint?
    private var _requiredInterfaceType: NWInterface.InterfaceType = .other
    private var _allowLocalEndpointReuse: Bool = false
    private var _includePeerToPeer: Bool = false

    public init() {
        self.nw = _nw_parameters_create()!
    }

    internal init(nw: UnsafeMutableRawPointer) {
        self.nw = nw
    }

    deinit {
        _nw_release(nw)
    }

    public func copy() -> NWParameters {
        let copied = _nw_parameters_copy(nw)!
        let p = NWParameters(nw: copied)
        lock.withLock {
            p._localEndpoint = _localEndpoint
            p._requiredInterfaceType = _requiredInterfaceType
            p._allowLocalEndpointReuse = _allowLocalEndpointReuse
            p._includePeerToPeer = _includePeerToPeer
        }
        return p
    }

    public var localEndpoint: NWEndpoint? {
        get { lock.withLock { _localEndpoint } }
        set {
            lock.withLock { _localEndpoint = newValue }
            if let ep = newValue, let nwEp = ep.createNWEndpoint() {
                _nw_parameters_set_local_endpoint(nw, nwEp)
                _nw_release(nwEp)
            } else {
                _nw_parameters_set_local_endpoint(nw, nil)
            }
        }
    }

    public var requiredInterfaceType: NWInterface.InterfaceType {
        get { lock.withLock { _requiredInterfaceType } }
        set {
            lock.withLock { _requiredInterfaceType = newValue }
            _nw_parameters_set_required_interface_type(nw, newValue.cValue)
        }
    }

    public var allowLocalEndpointReuse: Bool {
        get { lock.withLock { _allowLocalEndpointReuse } }
        set {
            lock.withLock { _allowLocalEndpointReuse = newValue }
            _nw_parameters_set_reuse_local_address(nw, newValue)
            _nw_parameters_set_allow_local_endpoint_reuse(nw, newValue)
        }
    }

    public var includePeerToPeer: Bool {
        get { lock.withLock { _includePeerToPeer } }
        set {
            lock.withLock { _includePeerToPeer = newValue }
            _nw_parameters_set_include_peer_to_peer(nw, newValue)
        }
    }

    public var debugDescription: String {
        "NWParameters(localEndpoint: \(String(describing: localEndpoint)), interfaceType: \(requiredInterfaceType))"
    }
}

// MARK: - Swift 6 Structured Network Protocols & Builders

public protocol NetworkMetadataProtocol {}

public protocol ConnectionStorage {
    init()
}

public struct DefaultProtocolStorage: ConnectionStorage, Sendable {
    public init() {}
}

public protocol NetworkProtocolOptions {
    associatedtype BelowProtocol
    associatedtype ProtocolStorage: ConnectionStorage = DefaultProtocolStorage
    associatedtype Metadata: NetworkMetadataProtocol
    typealias Message<T> = (content: T, metadata: Self.Metadata)
}

public protocol OneToOneProtocol: NetworkProtocolOptions {}
public protocol MultiplexProtocol: NetworkProtocolOptions {}
public protocol StreamProtocol: OneToOneProtocol {}

@resultBuilder
public struct ProtocolStackBuilder<ApplicationProtocol: NetworkProtocolOptions, each P: NetworkProtocolOptions> {
    public static func buildBlock(
        _ applicationProtocol: ApplicationProtocol,
        _ belowProtocols: repeat each P
    ) -> (ApplicationProtocol, repeat each P) {
        return (applicationProtocol, repeat each belowProtocols)
    }
}

@resultBuilder
public struct ProtocolMetadataBuilder {
    public static func buildBlock(_ metadata: NWProtocolMetadata...) -> [NWProtocolMetadata] {
        return metadata
    }
}

public protocol NWParametersProvider {
    var parameters: NWParameters { get }
    func requiredInterface(_ interface: NWInterface) -> Self
    func requiredInterfaceType(_ type: NWInterface.InterfaceType) -> Self
    func prohibitedInterfaces(_ interfaces: [NWInterface]) -> Self
    func prohibitedInterfaceTypes(_ types: [NWInterface.InterfaceType]) -> Self
    func expensivePathsProhibited(_ prohibited: Bool) -> Self
    func constrainedPathsProhibited(_ prohibited: Bool) -> Self
    func noProxiesPreferred(_ preferred: Bool) -> Self
    func localEndpoint(_ endpoint: NWEndpoint?) -> Self
    func localPort(_ port: NWEndpoint.Port) -> Self
    func localEndpointReuseAllowed(_ allowed: Bool) -> Self
    func localOnly(_ local: Bool) -> Self
    func peerToPeerIncluded(_ included: Bool) -> Self
    func dnssecValidationRequired(_ required: Bool) -> Self
    func serviceClass(_ serviceClass: NWParameters.ServiceClass) -> Self
    func multipathServiceType(_ type: NWParameters.MultipathServiceType) -> Self
    func fastOpenAllowed(_ allowed: Bool) -> Self
    func expiredDNSBehavior(_ behavior: NWParameters.ExpiredDNSBehavior) -> Self
    func ultraConstrainedPathsAllowed(_ allowed: Bool) -> Self
}

extension NWParametersProvider {
    public func requiredInterface(_ interface: NWInterface) -> Self {
        parameters.requiredInterfaceType = interface.type
        return self
    }

    public func requiredInterfaceType(_ type: NWInterface.InterfaceType) -> Self {
        parameters.requiredInterfaceType = type
        return self
    }

    public func prohibitedInterfaces(_ interfaces: [NWInterface]) -> Self { self }
    public func prohibitedInterfaceTypes(_ types: [NWInterface.InterfaceType]) -> Self { self }
    public func expensivePathsProhibited(_ prohibited: Bool) -> Self { self }
    public func constrainedPathsProhibited(_ prohibited: Bool) -> Self { self }
    public func noProxiesPreferred(_ noProxies: Bool) -> Self { self }

    public func localEndpoint(_ endpoint: NWEndpoint?) -> Self {
        parameters.localEndpoint = endpoint
        return self
    }

    public func localPort(_ port: NWEndpoint.Port) -> Self {
        parameters.localEndpoint = .hostPort(host: .ipv6(.any), port: port)
        return self
    }

    public func localEndpointReuseAllowed(_ allowed: Bool) -> Self {
        parameters.allowLocalEndpointReuse = allowed
        return self
    }

    public func localOnly(_ local: Bool) -> Self { self }

    public func peerToPeerIncluded(_ included: Bool) -> Self {
        parameters.includePeerToPeer = included
        return self
    }

    public func dnssecValidationRequired(_ required: Bool) -> Self { self }
    public func serviceClass(_ serviceClass: NWParameters.ServiceClass) -> Self { self }
    public func multipathServiceType(_ type: NWParameters.MultipathServiceType) -> Self { self }
    public func fastOpenAllowed(_ allowed: Bool) -> Self { self }
    public func expiredDNSBehavior(_ behavior: NWParameters.ExpiredDNSBehavior) -> Self { self }
    public func ultraConstrainedPathsAllowed(_ val: Bool) -> Self { self }
}

// MARK: - IP & TCP Protocol Options

public struct IP: NetworkProtocolOptions, Sendable {
    public typealias BelowProtocol = Never
    public typealias ProtocolStorage = DefaultProtocolStorage

    public struct Metadata: NetworkMetadataProtocol, Sendable {
        public init() {}
    }

    public init() {}
}

public struct TCP: StreamProtocol, Sendable {
    public typealias BelowProtocol = IP
    public typealias ProtocolStorage = DefaultProtocolStorage

    public struct Metadata: NetworkMetadataProtocol, Sendable {
        public let endOfStream: Bool
        public let other: [NWProtocolMetadata]

        internal init(endOfStream: Bool, other: [NWProtocolMetadata] = []) {
            self.endOfStream = endOfStream
            self.other = other
        }
    }

    internal var _noDelay: Bool = false
    internal var _enableKeepalive: Bool = false
    internal var _keepaliveIdle: UInt32 = 0
    internal var _keepaliveCount: UInt32 = 0
    internal var _keepaliveInterval: UInt32 = 0
    internal var _connectionTimeout: UInt32 = 0
    internal var _persistTimeout: UInt32 = 0
    internal var _retransmitDropTime: UInt32 = 0

    public init() {}

    public init(@ProtocolStackBuilder<IP> _ builder: () -> IP) {
        _ = builder()
    }

    public func noDelay(_ noDelay: Bool) -> TCP {
        var copy = self
        copy._noDelay = noDelay
        return copy
    }

    public func noPush(_ noPush: Bool) -> TCP { self }
    public func noOptions(_ noOptions: Bool) -> TCP { self }

    public func keepalive(
        idleTimeInSeconds: UInt32,
        count: UInt32,
        intervalInSeconds: UInt32
    ) -> TCP {
        var copy = self
        copy._enableKeepalive = true
        copy._keepaliveIdle = idleTimeInSeconds
        copy._keepaliveCount = count
        copy._keepaliveInterval = intervalInSeconds
        return copy
    }

    public func maximumSegmentSize(_ bytes: UInt32) -> TCP { self }

    public func connectionTimeout(_ timeout: UInt32) -> TCP {
        var copy = self
        copy._connectionTimeout = timeout
        return copy
    }

    public func persistTimeout(_ timeout: UInt32) -> TCP {
        var copy = self
        copy._persistTimeout = timeout
        return copy
    }

    public func retransmitConnectionDropTime(_ timeout: UInt32) -> TCP {
        var copy = self
        copy._retransmitDropTime = timeout
        return copy
    }

    public func retransmitFinDrop(_ drop: Bool) -> TCP { self }
    public func ackStretchingDisabled(_ disableAckStretching: Bool) -> TCP { self }
    public func ecnDisabled(_ disableECN: Bool) -> TCP { self }
    public func fastOpenAllowed(_ allowed: Bool) -> TCP { self }

    internal func apply(to parameters: NWParameters) {
        guard let stack = _nw_parameters_copy_default_protocol_stack(parameters.nw) else { return }
        defer { _nw_release(stack) }
        guard let tcpOpts = _nw_tcp_create_options() else { return }
        defer { _nw_release(tcpOpts) }
        if _noDelay { _nw_tcp_options_set_no_delay(tcpOpts, true) }
        if _enableKeepalive { _nw_tcp_options_set_enable_keepalive(tcpOpts, true) }
        if _connectionTimeout > 0 { _nw_tcp_options_set_connection_timeout(tcpOpts, _connectionTimeout) }
        _nw_protocol_stack_set_transport_protocol(stack, tcpOpts)
    }
}

private func _applyProtocolOptions<T: NetworkProtocolOptions>(_ proto: T, to parameters: NWParameters) {
    if let tcp = proto as? TCP {
        tcp.apply(to: parameters)
    }
}

public struct NWParametersBuilder<Top: NetworkProtocolOptions, each P: NetworkProtocolOptions>: NWParametersProvider {
    public var parameters: NWParameters

    public static func parameters(
        @ProtocolStackBuilder<Top, repeat each P> _ builder: () -> (Top, repeat each P)
    ) -> NWParametersBuilder<Top, repeat each P> {
        NWParametersBuilder(builder)
    }

    public static func parameters(
        initialParameters: NWParameters,
        @ProtocolStackBuilder<Top, repeat each P> _ builder: () -> (Top, repeat each P)
    ) -> NWParametersBuilder<Top, repeat each P> {
        let built = builder()
        let p = initialParameters.copy()
        _applyProtocolOptions(built.0, to: p)
        return NWParametersBuilder(existingParameters: p)
    }

    private init(existingParameters: NWParameters) {
        self.parameters = existingParameters
    }

    public init(auto: () -> (Top, repeat each P)) {
        let built = auto()
        let p = NWParameters()
        _applyProtocolOptions(built.0, to: p)
        self.parameters = p
    }

    public init(@ProtocolStackBuilder<Top, repeat each P> _ builder: () -> (Top, repeat each P)) {
        let built = builder()
        let p = NWParameters()
        _applyProtocolOptions(built.0, to: p)
        self.parameters = p
    }
}

// MARK: - NWListener.Service & ListenerProvider

public final class NWListener: CustomDebugStringConvertible, @unchecked Sendable {
    public struct Service: Equatable, CustomDebugStringConvertible, Sendable {
        public let name: String?
        public let type: String
        public let domain: String?
        public let txtRecord: Data?
        public var noAutoRename: Bool = false

        public init(name: String? = nil, type: String, domain: String? = nil, txtRecord: Data? = nil) {
            self.name = name
            self.type = type
            self.domain = domain
            self.txtRecord = txtRecord
        }

        public var debugDescription: String {
            "\(name ?? "").\(type).\(domain ?? "local.")"
        }
    }

    public var debugDescription: String { "NWListener" }
}

public protocol ListenerProvider {
    var service: NWListener.Service { get }
}

// MARK: - NetworkChannel & NetworkConnection

public class NetworkChannel<ApplicationProtocol: NetworkProtocolOptions>: CustomDebugStringConvertible, @unchecked Sendable {
    public enum State: Equatable, Sendable {
        case setup
        case waiting(NWError)
        case preparing
        case ready
        case failed(NWError)
        case cancelled
    }

    internal let nwConnection: UnsafeMutableRawPointer
    internal let _parameters: NWParameters
    private let lock = _NWLock()
    private var _state: State = .setup
    private let _id: String

    internal init(nwConnection: UnsafeMutableRawPointer, parameters: NWParameters) {
        self.nwConnection = nwConnection
        self._parameters = parameters
        self._id = String(UInt(bitPattern: nwConnection), radix: 16)
    }

    deinit {
        _nw_connection_cancel(nwConnection)
        _nw_release(nwConnection)
    }

    internal func updateState(_ newState: State) {
        lock.withLock { _state = newState }
    }

    public static func == (lhs: NetworkChannel<ApplicationProtocol>, rhs: NetworkChannel<ApplicationProtocol>) -> Bool {
        lhs === rhs
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(ObjectIdentifier(self))
    }

    public var id: String { _id }
    public var debugDescription: String { "NetworkChannel<\(ApplicationProtocol.self)>(\(_id), state: \(state))" }
    public var state: State { lock.withLock { _state } }
    public var maximumDatagramSize: Int { 65535 }
    public var parameters: NWParameters { _parameters }

    public func metadata(definition: NWProtocolDefinition) -> NWProtocolMetadata? {
        nil
    }
}

public final class NetworkConnection<ApplicationProtocol: NetworkProtocolOptions>: NetworkChannel<ApplicationProtocol>, @unchecked Sendable {
    private let _remoteEndpoint: NWEndpoint?

    internal init(acceptedConnection: UnsafeMutableRawPointer, parameters: NWParameters, remoteEndpoint: NWEndpoint? = nil) {
        self._remoteEndpoint = remoteEndpoint
        super.init(nwConnection: acceptedConnection, parameters: parameters)
        _nw_connection_set_queue(acceptedConnection, _nwSharedQueue)
        _nw_connection_set_state_changed_handler(acceptedConnection) { [weak self] rawState, rawErr in
            guard let self = self else { return }
            self.updateState(Self.mapState(rawState, rawErr))
        }
        _nw_connection_start(acceptedConnection)
    }

    internal init(endpoint: NWEndpoint, parameters: NWParameters) {
        self._remoteEndpoint = endpoint
        let nwEp = endpoint.createNWEndpoint()!
        let nwConn = _nw_connection_create(nwEp, parameters.nw)!
        _nw_release(nwEp)
        super.init(nwConnection: nwConn, parameters: parameters)
        _nw_connection_set_queue(nwConn, _nwSharedQueue)
        _nw_connection_set_state_changed_handler(nwConn) { [weak self] rawState, rawErr in
            guard let self = self else { return }
            self.updateState(Self.mapState(rawState, rawErr))
        }
        _nw_connection_start(nwConn)
    }

    private static func mapState(_ rawState: Int32, _ rawErr: UnsafeMutableRawPointer?) -> State {
        switch rawState {
        case 1: return .waiting(NWError.from(nwError: rawErr) ?? .posix(.ENETDOWN))
        case 2: return .preparing
        case 3: return .ready
        case 4: return .failed(NWError.from(nwError: rawErr) ?? .posix(.ECONNRESET))
        case 5: return .cancelled
        default: return .setup
        }
    }

    public var localEndpoint: NWEndpoint? { _parameters.localEndpoint }
    public var remoteEndpoint: NWEndpoint? { _remoteEndpoint }
}

extension NetworkConnection where ApplicationProtocol: OneToOneProtocol {
    public convenience init(
        to endpoint: NWEndpoint,
        @ProtocolStackBuilder<ApplicationProtocol> using builder: () -> ApplicationProtocol
    ) {
        let proto = builder()
        let params = NWParameters()
        if let tcp = proto as? TCP {
            tcp.apply(to: params)
        }
        self.init(endpoint: endpoint, parameters: params)
    }

    public convenience init(
        to endpoint: NWEndpoint,
        using builder: NWParametersBuilder<ApplicationProtocol>
    ) {
        self.init(endpoint: endpoint, parameters: builder.parameters.copy())
    }
}

extension NetworkChannel where ApplicationProtocol: StreamProtocol {
    public func send<Content: DataProtocol>(
        _ content: Content,
        endOfStream: Bool = false,
        @ProtocolMetadataBuilder metadata builder: () -> [NWProtocolMetadata] = { [] }
    ) async throws {
        _ = builder()
        let bytes = Array(content)
        let dd: UnsafeMutableRawPointer?
        if bytes.isEmpty {
            dd = nil
        } else {
            dd = bytes.withUnsafeBytes { rawBuf in
                _nw_dispatch_data_create(rawBuf.baseAddress, rawBuf.count, nil, nil)
            }
        }
        let ctx: UnsafeMutableRawPointer? = "swift_stream".withCString { _nw_content_context_create($0) }
        if let ctx = ctx {
            _nw_content_context_set_is_final(ctx, endOfStream)
        }
        defer {
            if let dd = dd { _nw_dispatch_release(dd) }
            if let ctx = ctx { _nw_release(ctx) }
        }

        try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, Error>) in
            _nw_connection_send(self.nwConnection, dd, ctx, endOfStream) { rawErr in
                if let err = NWError.from(nwError: rawErr) {
                    continuation.resume(throwing: err)
                } else {
                    continuation.resume(returning: ())
                }
            }
        }
    }

    public func receive(
        atLeast: Int = 1,
        atMost: Int
    ) async throws -> ApplicationProtocol.Message<Data> {
        let minLen = UInt32(max(0, atLeast))
        let maxLen = UInt32(max(1, atMost))

        let (data, isComplete): (Data, Bool) = try await withCheckedThrowingContinuation { continuation in
            _nw_connection_receive(self.nwConnection, minLen, maxLen) { rawData, _, isComplete, rawErr in
                if let err = NWError.from(nwError: rawErr) {
                    continuation.resume(throwing: err)
                    return
                }
                var outData = Data()
                if let rd = rawData {
                    let sz = _nw_dispatch_data_get_size(rd)
                    if sz > 0 {
                        var bufPtr: UnsafeRawPointer? = nil
                        var mappedSize: Int = 0
                        if let mapped = _nw_dispatch_data_create_map(rd, &bufPtr, &mappedSize) {
                            if let ptr = bufPtr, mappedSize > 0 {
                                outData = Data(bytes: ptr, count: mappedSize)
                            }
                            _nw_dispatch_release(mapped)
                        }
                    }
                }
                continuation.resume(returning: (outData, isComplete))
            }
        }

        if ApplicationProtocol.Metadata.self == TCP.Metadata.self {
            let meta = TCP.Metadata(endOfStream: isComplete, other: []) as! ApplicationProtocol.Metadata
            return (content: data, metadata: meta)
        }
        fatalError("Unsupported StreamProtocol metadata type: \(ApplicationProtocol.Metadata.self)")
    }
}

// MARK: - NetworkListener

public final class NetworkListener<ApplicationProtocol: NetworkProtocolOptions>: @unchecked Sendable, CustomDebugStringConvertible {
    public enum State: Equatable, Sendable {
        case setup
        case waiting(NWError)
        case ready
        case failed(NWError)
        case cancelled
    }

    public enum ServiceRegistrationChange: Sendable {
        case add(NWEndpoint)
        case remove(NWEndpoint)
    }

    public typealias StateUpdateHandler = @isolated(any) @Sendable (
        _ listener: NetworkListener<ApplicationProtocol>,
        _ state: NetworkListener<ApplicationProtocol>.State
    ) -> Void

    public typealias ServiceRegistrationUpdateHandler = @isolated(any) @Sendable (
        _ listener: NetworkListener<ApplicationProtocol>,
        _ change: NetworkListener<ApplicationProtocol>.ServiceRegistrationChange
    ) -> Void

    internal let nwListener: UnsafeMutableRawPointer
    internal let _parameters: NWParameters
    private let lock = _NWLock()
    private var _stateHandler: StateUpdateHandler?
    private var _serviceRegHandler: ServiceRegistrationUpdateHandler?
    private var _newConnectionLimit: Int = Int.max
    private var _service: NWListener.Service?

    internal init(provider: (any ListenerProvider)?, parameters: NWParameters) throws {
        guard let nl = _nw_listener_create(parameters.nw) else {
            throw NWError.posix(.ENOMEM)
        }
        self.nwListener = nl
        self._parameters = parameters
        if let svc = provider?.service {
            self._service = svc
            let adv = svc.type.withCString { typePtr -> UnsafeMutableRawPointer? in
                if let name = svc.name {
                    return name.withCString { namePtr in
                        if let domain = svc.domain {
                            return domain.withCString { domPtr in
                                _nw_advertise_descriptor_create_bonjour_service(namePtr, typePtr, domPtr)
                            }
                        }
                        return _nw_advertise_descriptor_create_bonjour_service(namePtr, typePtr, nil)
                    }
                }
                return _nw_advertise_descriptor_create_bonjour_service(nil, typePtr, nil)
            }
            if let adv = adv {
                _nw_listener_set_advertise_descriptor(nl, adv)
                _nw_release(adv)
            }
        }
        _nw_listener_set_queue(nl, _nwSharedQueue)
    }

    public convenience init(
        for provider: (any ListenerProvider)? = nil,
        @ProtocolStackBuilder<ApplicationProtocol> using builder: () -> ApplicationProtocol
    ) throws {
        let proto = builder()
        let params = NWParameters()
        if let tcp = proto as? TCP {
            tcp.apply(to: params)
        }
        try self.init(provider: provider, parameters: params)
    }

    public convenience init(
        for provider: (any ListenerProvider)? = nil,
        using builder: NWParametersBuilder<ApplicationProtocol>
    ) throws {
        try self.init(provider: provider, parameters: builder.parameters.copy())
    }

    deinit {
        _nw_listener_cancel(nwListener)
        _nw_release(nwListener)
    }

    public var debugDescription: String {
        "NetworkListener<\(ApplicationProtocol.self)>(port: \(String(describing: port)))"
    }

    @discardableResult
    public func onStateUpdate(
        @_inheritActorContext _ handler: @escaping @isolated(any) @Sendable (
            _ listener: NetworkListener<ApplicationProtocol>,
            _ state: NetworkListener<ApplicationProtocol>.State
        ) -> Void
    ) -> Self {
        lock.withLock { _stateHandler = handler }
        return self
    }

    @discardableResult
    public func onServiceRegistrationUpdate(
        @_inheritActorContext _ handler: @escaping @isolated(any) @Sendable (
            _ listener: NetworkListener<ApplicationProtocol>,
            _ change: NetworkListener<ApplicationProtocol>.ServiceRegistrationChange
        ) -> Void
    ) -> Self {
        lock.withLock { _serviceRegHandler = handler }
        return self
    }

    public func newConnectionLimit(_ limit: Int) -> Self {
        lock.withLock { _newConnectionLimit = limit }
        return self
    }

    public var newConnectionLimit: Int {
        get { lock.withLock { _newConnectionLimit } }
        set { lock.withLock { _newConnectionLimit = newValue } }
    }

    public var service: NWListener.Service? {
        get { lock.withLock { _service } }
        set { lock.withLock { _service = newValue } }
    }

    public var port: NWEndpoint.Port? {
        let p = _nw_listener_get_port(nwListener)
        return p > 0 ? NWEndpoint.Port(rawValue: p) : nil
    }

    internal func dispatchStateUpdate(_ state: State) {
        let handler = lock.withLock { _stateHandler }
        guard let handler = handler else { return }
        Task {
            await handler(self, state)
        }
    }
}

private final class _ListenerRunState: @unchecked Sendable {
    let lock = _NWLock()
    var finished = false
    var continuation: CheckedContinuation<Void, Error>?
    var pendingResult: Result<Void, Error>?

    func complete(_ result: Result<Void, Error>) {
        let cont: CheckedContinuation<Void, Error>? = lock.withLock {
            if finished { return nil }
            finished = true
            if let c = continuation {
                continuation = nil
                return c
            }
            pendingResult = result
            return nil
        }
        if let cont = cont {
            switch result {
            case .success: cont.resume(returning: ())
            case .failure(let err): cont.resume(throwing: err)
            }
        }
    }

    func attach(_ cont: CheckedContinuation<Void, Error>) {
        let immediate: Result<Void, Error>? = lock.withLock {
            if let r = pendingResult {
                pendingResult = nil
                return r
            }
            continuation = cont
            return nil
        }
        if let r = immediate {
            switch r {
            case .success: cont.resume(returning: ())
            case .failure(let err): cont.resume(throwing: err)
            }
        }
    }
}

extension NetworkListener where ApplicationProtocol: OneToOneProtocol {
    public func run(
        @_inheritActorContext _ handler: @escaping @isolated(any) @Sendable (NetworkConnection<ApplicationProtocol>) async throws -> Void
    ) async throws {
        let runState = _ListenerRunState()

        _nw_listener_set_state_changed_handler(self.nwListener) { rawState, rawErr in
            switch rawState {
            case 1: // waiting
                let err = NWError.from(nwError: rawErr) ?? .posix(.ENETDOWN)
                self.dispatchStateUpdate(.waiting(err))
            case 2: // ready
                self.dispatchStateUpdate(.ready)
            case 3: // failed
                let err = NWError.from(nwError: rawErr) ?? .posix(.EIO)
                self.dispatchStateUpdate(.failed(err))
                runState.complete(.failure(err))
            case 4: // cancelled
                self.dispatchStateUpdate(.cancelled)
                runState.complete(.success(()))
            default:
                break
            }
        }

        _nw_listener_set_new_connection_handler(self.nwListener) { rawConn in
            guard let retained = _nw_retain(rawConn) else { return }
            let conn = NetworkConnection<ApplicationProtocol>(
                acceptedConnection: retained,
                parameters: self._parameters.copy()
            )
            Task {
                do {
                    try await handler(conn)
                } catch {
                    // Connection handler errors are scoped to that connection.
                }
            }
        }

        try await withTaskCancellationHandler {
            try await withCheckedThrowingContinuation { (cont: CheckedContinuation<Void, Error>) in
                runState.attach(cont)
                _nw_listener_start(self.nwListener)
            }
        } onCancel: {
            _nw_listener_cancel(self.nwListener)
            runState.complete(.success(()))
        }
    }
}
