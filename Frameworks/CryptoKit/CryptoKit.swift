// SPDX-License-Identifier: MPL-2.0
// CryptoKit.swift — EdenOS CryptoKit.framework backed by OpenSSL 3 (libcrypto.3.dylib).

@_implementationOnly import CKOpenSSLBridge
import Foundation

// MARK: - Helpers

@inline(__always)
private func ckBytes<D: DataProtocol>(from data: D) -> [UInt8] {
    if let arr = data as? [UInt8] {
        return arr
    }
    return Array(data)
}

@inline(__always)
private func ckContiguousBytes<C: ContiguousBytes>(from bytes: C) -> [UInt8] {
    return bytes.withUnsafeBytes { Array($0) }
}

@inline(__always)
private func ckMapError(_ rc: Int32) -> CryptoKitError {
    switch rc {
    case CK_ERR_PARAM_SIZE:
        return .incorrectParameterSize
    case CK_ERR_KEY_SIZE:
        return .incorrectKeySize
    case CK_ERR_AUTH_FAIL:
        return .authenticationFailure
    default:
        return .underlyingCoreCryptoError(error: rc)
    }
}

private func ckHexString(_ bytes: [UInt8]) -> String {
    let hex: [Character] = ["0", "1", "2", "3", "4", "5", "6", "7",
                            "8", "9", "a", "b", "c", "d", "e", "f"]
    var out = ""
    out.reserveCapacity(bytes.count * 2)
    for b in bytes {
        out.append(hex[Int(b >> 4)])
        out.append(hex[Int(b & 0x0f)])
    }
    return out
}

// MARK: - CryptoKitError

public enum CryptoKitError: Error, Sendable {
    case incorrectKeySize
    case incorrectParameterSize
    case authenticationFailure
    case underlyingCoreCryptoError(error: Int32)
    case wrapFailure
    case unwrapFailure
    case invalidParameter
}

// MARK: - SymmetricKeySize & SymmetricKey

public struct SymmetricKeySize: Sendable {
    public let bitCount: Int

    public static var bits128: SymmetricKeySize {
        SymmetricKeySize(bitCount: 128)
    }

    public static var bits192: SymmetricKeySize {
        SymmetricKeySize(bitCount: 192)
    }

    public static var bits256: SymmetricKeySize {
        SymmetricKeySize(bitCount: 256)
    }

    public init(bitCount: Int) {
        precondition(bitCount > 0 && bitCount % 8 == 0, "SymmetricKeySize bitCount must be a positive multiple of 8")
        self.bitCount = bitCount
    }
}

private final class SecureBytesStorage: @unchecked Sendable {
    var bytes: [UInt8]

    init(_ bytes: [UInt8]) {
        self.bytes = bytes
    }

    deinit {
        if !bytes.isEmpty {
            bytes.withUnsafeMutableBytes { buf in
                if let base = buf.baseAddress {
                    ck_secure_zero(base, buf.count)
                }
            }
        }
    }
}

public struct SymmetricKey: ContiguousBytes, Equatable, Sendable {
    private let storage: SecureBytesStorage

    public var bitCount: Int {
        return storage.bytes.count * 8
    }

    public init<D: ContiguousBytes>(data: D) {
        self.storage = SecureBytesStorage(ckContiguousBytes(from: data))
    }

    public init(size: SymmetricKeySize) {
        let byteCount = size.bitCount / 8
        var buf = [UInt8](repeating: 0, count: byteCount)
        let rc = buf.withUnsafeMutableBytes { raw -> Int32 in
            guard let base = raw.baseAddress else { return CK_OK }
            return ck_random_bytes(base.assumingMemoryBound(to: UInt8.self), raw.count)
        }
        precondition(rc == CK_OK, "OpenSSL RAND_bytes failed")
        self.storage = SecureBytesStorage(buf)
    }

    public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
        return try storage.bytes.withUnsafeBytes(body)
    }

    public static func == (lhs: SymmetricKey, rhs: SymmetricKey) -> Bool {
        guard lhs.storage.bytes.count == rhs.storage.bytes.count else {
            return false
        }
        return lhs.storage.bytes.withUnsafeBytes { lb in
            rhs.storage.bytes.withUnsafeBytes { rb in
                let a = lb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                let b = rb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                return ck_consttime_equal(a, b, lb.count) == 1
            }
        }
    }
}

// MARK: - Digest & HashFunction

@preconcurrency
public protocol Digest: ContiguousBytes, CustomStringConvertible, Hashable, Sendable, Sequence where Self.Element == UInt8 {
    static var byteCount: Int { get }
}

extension Digest {
    public func makeIterator() -> Array<UInt8>.Iterator {
        return withUnsafeBytes { Array($0).makeIterator() }
    }

    public static func == (lhs: Self, rhs: Self) -> Bool {
        return lhs.withUnsafeBytes { lb in
            rhs.withUnsafeBytes { rb in
                guard lb.count == rb.count else { return false }
                let a = lb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                let b = rb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                return ck_consttime_equal(a, b, lb.count) == 1
            }
        }
    }

    public static func == <D: DataProtocol>(lhs: Self, rhs: D) -> Bool {
        let rbytes = ckBytes(from: rhs)
        return lhs.withUnsafeBytes { lb in
            guard lb.count == rbytes.count else { return false }
            return rbytes.withUnsafeBytes { rb in
                let a = lb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                let b = rb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                return ck_consttime_equal(a, b, lb.count) == 1
            }
        }
    }

    public var description: String {
        let bytes = withUnsafeBytes { Array($0) }
        return "\(Self.self): \(ckHexString(bytes))"
    }
}

@preconcurrency
public protocol HashFunction: Sendable {
    static var blockByteCount: Int { get }
    associatedtype Digest: CryptoKit.Digest
    init()
    mutating func update(bufferPointer: UnsafeRawBufferPointer)
    func finalize() -> Self.Digest
}

extension HashFunction {
    @inlinable
    internal static func hash(bufferPointer: UnsafeRawBufferPointer) -> Self.Digest {
        var hasher = Self()
        hasher.update(bufferPointer: bufferPointer)
        return hasher.finalize()
    }

    @inlinable
    public static func hash<D: DataProtocol>(data: D) -> Self.Digest {
        var hasher = Self()
        hasher.update(data: data)
        return hasher.finalize()
    }

    @inlinable
    public mutating func update<D: DataProtocol>(data: D) {
        for region in data.regions {
            region.withUnsafeBytes { buf in
                self.update(bufferPointer: buf)
            }
        }
    }
}

private protocol OpenSSLHashAlgorithm: HashFunction {
    static var openSSLAlg: Int32 { get }
}

private final class DigestContextBox: @unchecked Sendable {
    let ctx: UnsafeMutableRawPointer

    init(alg: Int32) {
        guard let c = ck_digest_ctx_new(alg) else {
            fatalError("Failed to initialize OpenSSL digest context")
        }
        self.ctx = c
    }

    private init(copying other: DigestContextBox) {
        guard let c = ck_digest_ctx_copy(other.ctx) else {
            fatalError("Failed to copy OpenSSL digest context")
        }
        self.ctx = c
    }

    func copy() -> DigestContextBox {
        return DigestContextBox(copying: self)
    }

    func update(_ bufferPointer: UnsafeRawBufferPointer) {
        guard bufferPointer.count > 0, let base = bufferPointer.baseAddress else { return }
        let rc = ck_digest_ctx_update(ctx, base.assumingMemoryBound(to: UInt8.self), bufferPointer.count)
        precondition(rc == CK_OK, "OpenSSL EVP_DigestUpdate failed")
    }

    func finalize(byteCount: Int) -> [UInt8] {
        var out = [UInt8](repeating: 0, count: byteCount)
        var outLen = byteCount
        let rc = out.withUnsafeMutableBytes { raw -> Int32 in
            guard let base = raw.baseAddress else { return CK_ERR_CRYPTO }
            return ck_digest_ctx_finalize(ctx, base.assumingMemoryBound(to: UInt8.self), &outLen)
        }
        precondition(rc == CK_OK && outLen == byteCount, "OpenSSL EVP_DigestFinal_ex failed")
        return out
    }

    deinit {
        ck_digest_ctx_free(ctx)
    }
}

// MARK: - SHA256 / SHA384 / SHA512

public struct SHA256Digest: Digest, Sendable {
    public static var byteCount: Int { return 32 }
    public typealias Element = UInt8
    public typealias Iterator = Array<UInt8>.Iterator

    private let bytes: [UInt8]

    internal init(bytes: [UInt8]) {
        self.bytes = bytes
    }

    public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
        return try bytes.withUnsafeBytes(body)
    }

    public var description: String {
        return "SHA256 digest: \(ckHexString(bytes))"
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(bytes)
    }
}

public struct SHA256: HashFunction, OpenSSLHashAlgorithm, Sendable {
    public static let blockByteCount: Int = 64
    public static let byteCount: Int = 32
    public typealias Digest = SHA256Digest
    internal static var openSSLAlg: Int32 { return CK_HASH_SHA256 }

    private var box: DigestContextBox

    public init() {
        self.box = DigestContextBox(alg: CK_HASH_SHA256)
    }

    public mutating func update(bufferPointer: UnsafeRawBufferPointer) {
        if !isKnownUniquelyReferenced(&box) {
            box = box.copy()
        }
        box.update(bufferPointer)
    }

    public func finalize() -> SHA256Digest {
        return SHA256Digest(bytes: box.finalize(byteCount: SHA256Digest.byteCount))
    }
}

public struct SHA384Digest: Digest, Sendable {
    public static var byteCount: Int { return 48 }
    public typealias Element = UInt8
    public typealias Iterator = Array<UInt8>.Iterator

    private let bytes: [UInt8]

    internal init(bytes: [UInt8]) {
        self.bytes = bytes
    }

    public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
        return try bytes.withUnsafeBytes(body)
    }

    public var description: String {
        return "SHA384 digest: \(ckHexString(bytes))"
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(bytes)
    }
}

public struct SHA384: HashFunction, OpenSSLHashAlgorithm, Sendable {
    public static let blockByteCount: Int = 128
    public static let byteCount: Int = 48
    public typealias Digest = SHA384Digest
    internal static var openSSLAlg: Int32 { return CK_HASH_SHA384 }

    private var box: DigestContextBox

    public init() {
        self.box = DigestContextBox(alg: CK_HASH_SHA384)
    }

    public mutating func update(bufferPointer: UnsafeRawBufferPointer) {
        if !isKnownUniquelyReferenced(&box) {
            box = box.copy()
        }
        box.update(bufferPointer)
    }

    public func finalize() -> SHA384Digest {
        return SHA384Digest(bytes: box.finalize(byteCount: SHA384Digest.byteCount))
    }
}

public struct SHA512Digest: Digest, Sendable {
    public static var byteCount: Int { return 64 }
    public typealias Element = UInt8
    public typealias Iterator = Array<UInt8>.Iterator

    private let bytes: [UInt8]

    internal init(bytes: [UInt8]) {
        self.bytes = bytes
    }

    public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
        return try bytes.withUnsafeBytes(body)
    }

    public var description: String {
        return "SHA512 digest: \(ckHexString(bytes))"
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(bytes)
    }
}

public struct SHA512: HashFunction, OpenSSLHashAlgorithm, Sendable {
    public static let blockByteCount: Int = 128
    public static let byteCount: Int = 64
    public typealias Digest = SHA512Digest
    internal static var openSSLAlg: Int32 { return CK_HASH_SHA512 }

    private var box: DigestContextBox

    public init() {
        self.box = DigestContextBox(alg: CK_HASH_SHA512)
    }

    public mutating func update(bufferPointer: UnsafeRawBufferPointer) {
        if !isKnownUniquelyReferenced(&box) {
            box = box.copy()
        }
        box.update(bufferPointer)
    }

    public func finalize() -> SHA512Digest {
        return SHA512Digest(bytes: box.finalize(byteCount: SHA512Digest.byteCount))
    }
}

// MARK: - MessageAuthenticationCode, HashedAuthenticationCode, HMAC

@preconcurrency
public protocol MessageAuthenticationCode: ContiguousBytes, CustomStringConvertible, Hashable, Sendable, Sequence where Self.Element == UInt8 {
    var byteCount: Int { get }
}

extension MessageAuthenticationCode {
    public static func == (lhs: Self, rhs: Self) -> Bool {
        return lhs.withUnsafeBytes { lb in
            rhs.withUnsafeBytes { rb in
                guard lb.count == rb.count else { return false }
                let a = lb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                let b = rb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                return ck_consttime_equal(a, b, lb.count) == 1
            }
        }
    }

    public static func == <D: DataProtocol>(lhs: Self, rhs: D) -> Bool {
        let rbytes = ckBytes(from: rhs)
        return lhs.withUnsafeBytes { lb in
            guard lb.count == rbytes.count else { return false }
            return rbytes.withUnsafeBytes { rb in
                let a = lb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                let b = rb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                return ck_consttime_equal(a, b, lb.count) == 1
            }
        }
    }

    public func makeIterator() -> Array<UInt8>.Iterator {
        return withUnsafeBytes { Array($0).makeIterator() }
    }

    public var description: String {
        let bytes = withUnsafeBytes { Array($0) }
        return "HMAC with \(Self.self): \(ckHexString(bytes))"
    }
}

public struct HashedAuthenticationCode<H: HashFunction>: MessageAuthenticationCode, Sendable {
    public typealias Element = UInt8
    public typealias Iterator = Array<UInt8>.Iterator

    private let bytes: [UInt8]

    internal init(bytes: [UInt8]) {
        self.bytes = bytes
    }

    public var byteCount: Int {
        return bytes.count
    }

    public var description: String {
        return "HMAC with \(H.self): \(ckHexString(bytes))"
    }

    public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
        return try bytes.withUnsafeBytes(body)
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(bytes)
    }
}

private final class HMACContextBox: @unchecked Sendable {
    let ctx: UnsafeMutableRawPointer

    init(alg: Int32, key: SymmetricKey) {
        let ptr: UnsafeMutableRawPointer? = key.withUnsafeBytes { kb in
            let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
            return ck_hmac_ctx_new(alg, kptr, kb.count)
        }
        guard let c = ptr else {
            fatalError("Failed to initialize OpenSSL HMAC context")
        }
        self.ctx = c
    }

    private init(copying other: HMACContextBox) {
        guard let c = ck_hmac_ctx_copy(other.ctx) else {
            fatalError("Failed to copy OpenSSL HMAC context")
        }
        self.ctx = c
    }

    func copy() -> HMACContextBox {
        return HMACContextBox(copying: self)
    }

    func update(_ bufferPointer: UnsafeRawBufferPointer) {
        guard bufferPointer.count > 0, let base = bufferPointer.baseAddress else { return }
        let rc = ck_hmac_ctx_update(ctx, base.assumingMemoryBound(to: UInt8.self), bufferPointer.count)
        precondition(rc == CK_OK, "OpenSSL EVP_MAC_update failed")
    }

    func finalize(byteCount: Int) -> [UInt8] {
        var out = [UInt8](repeating: 0, count: byteCount)
        var outLen = byteCount
        let rc = out.withUnsafeMutableBytes { raw -> Int32 in
            guard let base = raw.baseAddress else { return CK_ERR_CRYPTO }
            return ck_hmac_ctx_finalize(ctx, base.assumingMemoryBound(to: UInt8.self), &outLen)
        }
        precondition(rc == CK_OK, "OpenSSL EVP_MAC_final failed")
        if outLen < out.count {
            out.removeLast(out.count - outLen)
        }
        return out
    }

    deinit {
        ck_hmac_ctx_free(ctx)
    }
}

public struct HMAC<H: HashFunction>: Sendable {
    public typealias Key = SymmetricKey
    public typealias MAC = HashedAuthenticationCode<H>

    private var box: HMACContextBox

    public init(key: SymmetricKey) {
        guard let algType = H.self as? any OpenSSLHashAlgorithm.Type else {
            fatalError("Unsupported HashFunction for OpenSSL-backed HMAC: \(H.self)")
        }
        self.box = HMACContextBox(alg: algType.openSSLAlg, key: key)
    }

    public mutating func update<D: DataProtocol>(data: D) {
        if !isKnownUniquelyReferenced(&box) {
            box = box.copy()
        }
        for region in data.regions {
            region.withUnsafeBytes { buf in
                self.box.update(buf)
            }
        }
    }

    public func finalize() -> HashedAuthenticationCode<H> {
        return HashedAuthenticationCode<H>(bytes: box.finalize(byteCount: H.Digest.byteCount))
    }

    public static func authenticationCode<D: DataProtocol>(for data: D, using key: SymmetricKey) -> HashedAuthenticationCode<H> {
        guard let algType = H.self as? any OpenSSLHashAlgorithm.Type else {
            fatalError("Unsupported HashFunction for OpenSSL-backed HMAC: \(H.self)")
        }
        let dbytes = ckBytes(from: data)
        var out = [UInt8](repeating: 0, count: H.Digest.byteCount)
        var outLen = out.count
        let rc: Int32 = key.withUnsafeBytes { kb in
            dbytes.withUnsafeBytes { db in
                out.withUnsafeMutableBytes { ob in
                    let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let dptr = db.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let optr = ob.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    return ck_hmac_oneshot(algType.openSSLAlg, kptr, kb.count, dptr, db.count, optr, &outLen)
                }
            }
        }
        precondition(rc == CK_OK, "OpenSSL HMAC failed")
        if outLen < out.count {
            out.removeLast(out.count - outLen)
        }
        return HashedAuthenticationCode<H>(bytes: out)
    }

    public static func isValidAuthenticationCode(_ mac: HashedAuthenticationCode<H>, authenticating bufferPointer: UnsafeRawBufferPointer, using key: SymmetricKey) -> Bool {
        let computed = authenticationCode(for: Data(bufferPointer), using: key)
        return computed == mac
    }

    public static func isValidAuthenticationCode<D: DataProtocol>(_ authenticationCode: HashedAuthenticationCode<H>, authenticating authenticatedData: D, using key: SymmetricKey) -> Bool {
        let computed = Self.authenticationCode(for: authenticatedData, using: key)
        return computed == authenticationCode
    }

    public static func isValidAuthenticationCode<C: ContiguousBytes, D: DataProtocol>(_ authenticationCode: C, authenticating authenticatedData: D, using key: SymmetricKey) -> Bool {
        let computed = Self.authenticationCode(for: authenticatedData, using: key)
        let given = ckContiguousBytes(from: authenticationCode)
        return computed == given
    }

    @usableFromInline
    internal static func isValidAuthenticationCode<D: DataProtocol>(_ authenticationCode: any ContiguousBytes, authenticating authenticatedData: D, using key: SymmetricKey) -> Bool {
        let computed = Self.authenticationCode(for: authenticatedData, using: key)
        let given = authenticationCode.withUnsafeBytes { Array($0) }
        return computed == given
    }
}

// MARK: - HKDF

public struct HKDF<H: HashFunction>: Sendable {
    private static func deriveImpl(ikm: SymmetricKey, salt: [UInt8]?, info: [UInt8]?, outputByteCount: Int) -> SymmetricKey {
        guard let algType = H.self as? any OpenSSLHashAlgorithm.Type else {
            fatalError("Unsupported HashFunction for OpenSSL-backed HKDF: \(H.self)")
        }
        precondition(outputByteCount >= 0 && outputByteCount <= 255 * H.Digest.byteCount, "HKDF outputByteCount out of range")
        var out = [UInt8](repeating: 0, count: outputByteCount)
        let saltBytes = salt ?? []
        let infoBytes = info ?? []
        let rc: Int32 = ikm.withUnsafeBytes { ikmBuf in
            saltBytes.withUnsafeBytes { saltBuf in
                infoBytes.withUnsafeBytes { infoBuf in
                    out.withUnsafeMutableBytes { outBuf in
                        let ikmPtr = ikmBuf.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        let saltPtr = saltBytes.isEmpty ? nil : saltBuf.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        let infoPtr = infoBytes.isEmpty ? nil : infoBuf.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        let outPtr = outBuf.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        return ck_hkdf_derive(algType.openSSLAlg,
                                              ikmPtr, ikmBuf.count,
                                              saltPtr, saltBytes.count,
                                              infoPtr, infoBytes.count,
                                              outPtr, outputByteCount)
                    }
                }
            }
        }
        precondition(rc == CK_OK, "OpenSSL HKDF derive failed")
        return SymmetricKey(data: out)
    }

    public static func deriveKey<Salt: DataProtocol, Info: DataProtocol>(inputKeyMaterial: SymmetricKey, salt: Salt, info: Info, outputByteCount: Int) -> SymmetricKey {
        return deriveImpl(ikm: inputKeyMaterial, salt: ckBytes(from: salt), info: ckBytes(from: info), outputByteCount: outputByteCount)
    }

    public static func deriveKey<Info: DataProtocol>(inputKeyMaterial: SymmetricKey, info: Info, outputByteCount: Int) -> SymmetricKey {
        return deriveImpl(ikm: inputKeyMaterial, salt: nil, info: ckBytes(from: info), outputByteCount: outputByteCount)
    }

    public static func deriveKey<Salt: DataProtocol>(inputKeyMaterial: SymmetricKey, salt: Salt, outputByteCount: Int) -> SymmetricKey {
        return deriveImpl(ikm: inputKeyMaterial, salt: ckBytes(from: salt), info: nil, outputByteCount: outputByteCount)
    }

    public static func deriveKey(inputKeyMaterial: SymmetricKey, outputByteCount: Int) -> SymmetricKey {
        return deriveImpl(ikm: inputKeyMaterial, salt: nil, info: nil, outputByteCount: outputByteCount)
    }
}

// MARK: - AES.GCM

public enum AES: Sendable {
    public enum GCM: Sendable {
        public static func seal<Plaintext: DataProtocol, AuthenticatedData: DataProtocol>(
            _ message: Plaintext,
            using key: SymmetricKey,
            nonce: AES.GCM.Nonce? = nil,
            authenticating authenticatedData: AuthenticatedData
        ) throws -> AES.GCM.SealedBox {
            let actualNonce = nonce ?? AES.GCM.Nonce()
            let pt = ckBytes(from: message)
            let aad = ckBytes(from: authenticatedData)
            var ct = [UInt8](repeating: 0, count: pt.count)
            var tag = [UInt8](repeating: 0, count: 16)

            let rc: Int32 = key.withUnsafeBytes { kb in
                actualNonce.withUnsafeBytes { nb in
                    aad.withUnsafeBytes { ab in
                        pt.withUnsafeBytes { pb in
                            ct.withUnsafeMutableBytes { cb in
                                tag.withUnsafeMutableBytes { tb in
                                    let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let nptr = nb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let aptr = aad.isEmpty ? nil : ab.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let pptr = pt.isEmpty ? nil : pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let cptr = cb.isEmpty ? nil : cb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let tptr = tb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    return ck_aes_gcm_seal(kptr, kb.count, nptr, nb.count,
                                                           aptr, aad.count, pptr, pt.count,
                                                           cptr, tptr)
                                }
                            }
                        }
                    }
                }
            }
            if rc != CK_OK {
                throw ckMapError(rc)
            }
            return try AES.GCM.SealedBox(nonce: actualNonce, ciphertext: Data(ct), tag: Data(tag))
        }

        public static func seal<Plaintext: DataProtocol>(
            _ message: Plaintext,
            using key: SymmetricKey,
            nonce: AES.GCM.Nonce? = nil
        ) throws -> AES.GCM.SealedBox {
            return try seal(message, using: key, nonce: nonce, authenticating: Data())
        }

        public static func open<AuthenticatedData: DataProtocol>(
            _ sealedBox: AES.GCM.SealedBox,
            using key: SymmetricKey,
            authenticating authenticatedData: AuthenticatedData
        ) throws -> Data {
            let ct = ckBytes(from: sealedBox.ciphertext)
            let tag = ckBytes(from: sealedBox.tag)
            guard tag.count == 16 else {
                throw CryptoKitError.incorrectParameterSize
            }
            let aad = ckBytes(from: authenticatedData)
            var pt = [UInt8](repeating: 0, count: ct.count)

            let rc: Int32 = key.withUnsafeBytes { kb in
                sealedBox.nonce.withUnsafeBytes { nb in
                    aad.withUnsafeBytes { ab in
                        ct.withUnsafeBytes { cb in
                            tag.withUnsafeBytes { tb in
                                pt.withUnsafeMutableBytes { pb in
                                    let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let nptr = nb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let aptr = aad.isEmpty ? nil : ab.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let cptr = ct.isEmpty ? nil : cb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let tptr = tb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    let pptr = pb.isEmpty ? nil : pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                    return ck_aes_gcm_open(kptr, kb.count, nptr, nb.count,
                                                           aptr, aad.count, cptr, ct.count,
                                                           tptr, pptr)
                                }
                            }
                        }
                    }
                }
            }
            if rc != CK_OK {
                throw ckMapError(rc)
            }
            return Data(pt)
        }

        public static func open(_ sealedBox: AES.GCM.SealedBox, using key: SymmetricKey) throws -> Data {
            return try open(sealedBox, using: key, authenticating: Data())
        }
    }
}

extension AES.GCM {
    public struct Nonce: ContiguousBytes, Sequence, Sendable {
        public typealias Element = UInt8
        public typealias Iterator = Array<UInt8>.Iterator

        internal let bytes: [UInt8]

        public init() {
            var buf = [UInt8](repeating: 0, count: 12)
            let rc = buf.withUnsafeMutableBytes { raw -> Int32 in
                guard let base = raw.baseAddress else { return CK_ERR_CRYPTO }
                return ck_random_bytes(base.assumingMemoryBound(to: UInt8.self), raw.count)
            }
            precondition(rc == CK_OK, "OpenSSL RAND_bytes failed")
            self.bytes = buf
        }

        public init<D: DataProtocol>(data: D) throws {
            let b = ckBytes(from: data)
            guard b.count >= 12 else {
                throw CryptoKitError.incorrectParameterSize
            }
            self.bytes = b
        }

        internal init(uncheckedBytes: [UInt8]) {
            self.bytes = uncheckedBytes
        }

        public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
            return try bytes.withUnsafeBytes(body)
        }

        public func makeIterator() -> Array<UInt8>.Iterator {
            return bytes.makeIterator()
        }
    }

    public struct SealedBox: Sendable {
        private let _nonce: AES.GCM.Nonce
        private let _ciphertext: Data
        private let _tag: Data

        public var nonce: AES.GCM.Nonce {
            return _nonce
        }

        public var ciphertext: Data {
            return _ciphertext
        }

        public var tag: Data {
            return _tag
        }

        public var combined: Data? {
            guard _nonce.bytes.count == 12 else {
                return nil
            }
            var out = Data()
            out.reserveCapacity(12 + _ciphertext.count + 16)
            out.append(contentsOf: _nonce.bytes)
            out.append(_ciphertext)
            out.append(_tag)
            return out
        }

        @usableFromInline
        internal init(combined: Data) {
            let bytes = Array(combined)
            let nonceBytes = Array(bytes[0..<12])
            let ctBytes = Array(bytes[12..<(bytes.count - 16)])
            let tagBytes = Array(bytes[(bytes.count - 16)..<bytes.count])
            self._nonce = AES.GCM.Nonce(uncheckedBytes: nonceBytes)
            self._ciphertext = Data(ctBytes)
            self._tag = Data(tagBytes)
        }

        @inlinable
        public init<D: DataProtocol>(combined: D) throws {
            let aesGCMOverhead = 12 + 16
            if combined.count < aesGCMOverhead {
                throw CryptoKitError.incorrectParameterSize
            }
            self.init(combined: Data(combined))
        }

        public init<C: DataProtocol, T: DataProtocol>(nonce: AES.GCM.Nonce, ciphertext: C, tag: T) throws {
            let tagData = Data(tag)
            guard tagData.count == 16 else {
                throw CryptoKitError.incorrectParameterSize
            }
            self._nonce = nonce
            self._ciphertext = Data(ciphertext)
            self._tag = tagData
        }
    }
}

// MARK: - ChaChaPoly

public enum ChaChaPoly: Sendable {
    public static func seal<Plaintext: DataProtocol, AuthenticatedData: DataProtocol>(
        _ message: Plaintext,
        using key: SymmetricKey,
        nonce: ChaChaPoly.Nonce? = nil,
        authenticating authenticatedData: AuthenticatedData
    ) throws -> ChaChaPoly.SealedBox {
        let actualNonce = nonce ?? ChaChaPoly.Nonce()
        let pt = ckBytes(from: message)
        let aad = ckBytes(from: authenticatedData)
        var ct = [UInt8](repeating: 0, count: pt.count)
        var tag = [UInt8](repeating: 0, count: 16)

        let rc: Int32 = key.withUnsafeBytes { kb in
            actualNonce.withUnsafeBytes { nb in
                aad.withUnsafeBytes { ab in
                    pt.withUnsafeBytes { pb in
                        ct.withUnsafeMutableBytes { cb in
                            tag.withUnsafeMutableBytes { tb in
                                let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let nptr = nb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let aptr = aad.isEmpty ? nil : ab.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let pptr = pt.isEmpty ? nil : pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let cptr = cb.isEmpty ? nil : cb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let tptr = tb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                return ck_chachapoly_seal(kptr, kb.count, nptr, nb.count,
                                                          aptr, aad.count, pptr, pt.count,
                                                          cptr, tptr)
                            }
                        }
                    }
                }
            }
        }
        if rc != CK_OK {
            throw ckMapError(rc)
        }
        return try ChaChaPoly.SealedBox(nonce: actualNonce, ciphertext: Data(ct), tag: Data(tag))
    }

    public static func seal<Plaintext: DataProtocol>(
        _ message: Plaintext,
        using key: SymmetricKey,
        nonce: ChaChaPoly.Nonce? = nil
    ) throws -> ChaChaPoly.SealedBox {
        return try seal(message, using: key, nonce: nonce, authenticating: Data())
    }

    public static func open<AuthenticatedData: DataProtocol>(
        _ sealedBox: ChaChaPoly.SealedBox,
        using key: SymmetricKey,
        authenticating authenticatedData: AuthenticatedData
    ) throws -> Data {
        let ct = ckBytes(from: sealedBox.ciphertext)
        let tag = ckBytes(from: sealedBox.tag)
        guard tag.count == 16 else {
            throw CryptoKitError.incorrectParameterSize
        }
        let aad = ckBytes(from: authenticatedData)
        var pt = [UInt8](repeating: 0, count: ct.count)

        let rc: Int32 = key.withUnsafeBytes { kb in
            sealedBox.nonce.withUnsafeBytes { nb in
                aad.withUnsafeBytes { ab in
                    ct.withUnsafeBytes { cb in
                        tag.withUnsafeBytes { tb in
                            pt.withUnsafeMutableBytes { pb in
                                let kptr = kb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let nptr = nb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let aptr = aad.isEmpty ? nil : ab.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let cptr = ct.isEmpty ? nil : cb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let tptr = tb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                let pptr = pb.isEmpty ? nil : pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                                return ck_chachapoly_open(kptr, kb.count, nptr, nb.count,
                                                          aptr, aad.count, cptr, ct.count,
                                                          tptr, pptr)
                            }
                        }
                    }
                }
            }
        }
        if rc != CK_OK {
            throw ckMapError(rc)
        }
        return Data(pt)
    }

    public static func open(_ sealedBox: ChaChaPoly.SealedBox, using key: SymmetricKey) throws -> Data {
        return try open(sealedBox, using: key, authenticating: Data())
    }
}

extension ChaChaPoly {
    public struct Nonce: ContiguousBytes, Sequence, Sendable {
        public typealias Element = UInt8
        public typealias Iterator = Array<UInt8>.Iterator

        internal let bytes: [UInt8]

        public init() {
            var buf = [UInt8](repeating: 0, count: 12)
            let rc = buf.withUnsafeMutableBytes { raw -> Int32 in
                guard let base = raw.baseAddress else { return CK_ERR_CRYPTO }
                return ck_random_bytes(base.assumingMemoryBound(to: UInt8.self), raw.count)
            }
            precondition(rc == CK_OK, "OpenSSL RAND_bytes failed")
            self.bytes = buf
        }

        public init<D: DataProtocol>(data: D) throws {
            let b = ckBytes(from: data)
            guard b.count == 12 else {
                throw CryptoKitError.incorrectParameterSize
            }
            self.bytes = b
        }

        internal init(uncheckedBytes: [UInt8]) {
            self.bytes = uncheckedBytes
        }

        public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
            return try bytes.withUnsafeBytes(body)
        }

        public func makeIterator() -> Array<UInt8>.Iterator {
            return bytes.makeIterator()
        }
    }

    @frozen
    public struct SealedBox: Sendable {
        public let combined: Data

        public var nonce: ChaChaPoly.Nonce {
            return ChaChaPoly.Nonce(uncheckedBytes: Array(combined.prefix(12)))
        }

        public var ciphertext: Data {
            let end = combined.index(combined.endIndex, offsetBy: -16)
            let start = combined.index(combined.startIndex, offsetBy: 12)
            return Data(combined[start..<end])
        }

        public var tag: Data {
            return Data(combined.suffix(16))
        }

        @inlinable
        public init<D: DataProtocol>(combined: D) throws {
            let chachaPolyOverhead = 12 + 16
            if combined.count < chachaPolyOverhead {
                throw CryptoKitError.incorrectParameterSize
            }
            self.combined = Data(combined)
        }

        public init<C: DataProtocol, T: DataProtocol>(nonce: ChaChaPoly.Nonce, ciphertext: C, tag: T) throws {
            let tagData = Data(tag)
            guard tagData.count == 16 else {
                throw CryptoKitError.incorrectParameterSize
            }
            var out = Data()
            out.reserveCapacity(12 + ciphertext.count + 16)
            out.append(contentsOf: nonce.bytes)
            out.append(contentsOf: ciphertext)
            out.append(tagData)
            self.combined = out
        }
    }
}

// MARK: - Curve25519.Signing (Ed25519)

public enum Curve25519: Sendable {
    public enum Signing: Sendable {
        public struct PrivateKey: Sendable {
            private let privStorage: SecureBytesStorage
            private let pubBytes: [UInt8]

            public init() {
                var priv = [UInt8](repeating: 0, count: 32)
                var pub = [UInt8](repeating: 0, count: 32)
                let rc = priv.withUnsafeMutableBytes { pb in
                    pub.withUnsafeMutableBytes { qb in
                        let pptr = pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        let qptr = qb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        return ck_ed25519_keygen(pptr, qptr)
                    }
                }
                precondition(rc == CK_OK, "OpenSSL Ed25519 keygen failed")
                self.privStorage = SecureBytesStorage(priv)
                self.pubBytes = pub
            }

            public init<D: ContiguousBytes>(rawRepresentation data: D) throws {
                let priv = ckContiguousBytes(from: data)
                guard priv.count == 32 else {
                    throw CryptoKitError.incorrectKeySize
                }
                var pub = [UInt8](repeating: 0, count: 32)
                let rc = priv.withUnsafeBytes { pb in
                    pub.withUnsafeMutableBytes { qb in
                        let pptr = pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        let qptr = qb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                        return ck_ed25519_pub_from_priv(pptr, pb.count, qptr)
                    }
                }
                if rc != CK_OK {
                    throw ckMapError(rc)
                }
                self.privStorage = SecureBytesStorage(priv)
                self.pubBytes = pub
            }

            public var publicKey: Curve25519.Signing.PublicKey {
                return Curve25519.Signing.PublicKey(uncheckedBytes: pubBytes)
            }

            public var rawRepresentation: Data {
                return Data(privStorage.bytes)
            }
        }

        public struct PublicKey: Sendable {
            internal let bytes: [UInt8]

            public init<D: ContiguousBytes>(rawRepresentation: D) throws {
                let b = ckContiguousBytes(from: rawRepresentation)
                guard b.count == 32 else {
                    throw CryptoKitError.incorrectKeySize
                }
                let rc = b.withUnsafeBytes { pb -> Int32 in
                    let pptr = pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    return ck_ed25519_validate_pub(pptr, pb.count)
                }
                if rc != CK_OK {
                    throw ckMapError(rc)
                }
                self.bytes = b
            }

            internal init(uncheckedBytes: [UInt8]) {
                self.bytes = uncheckedBytes
            }

            public var rawRepresentation: Data {
                return Data(bytes)
            }
        }
    }
}

extension Curve25519.Signing.PrivateKey {
    public func signature<D: DataProtocol>(for data: D) throws -> Data {
        let msg = ckBytes(from: data)
        var sig = [UInt8](repeating: 0, count: 64)
        let rc = rawRepresentation.withUnsafeBytes { pb in
            msg.withUnsafeBytes { mb in
                sig.withUnsafeMutableBytes { sb in
                    let pptr = pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let mptr = msg.isEmpty ? nil : mb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let sptr = sb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    return ck_ed25519_sign(pptr, pb.count, mptr, msg.count, sptr)
                }
            }
        }
        if rc != CK_OK {
            throw ckMapError(rc)
        }
        return Data(sig)
    }
}

extension Curve25519.Signing.PublicKey {
    public func isValidSignature<S: DataProtocol, D: DataProtocol>(_ signature: S, for data: D) -> Bool {
        let sig = ckBytes(from: signature)
        guard sig.count == 64 else {
            return false
        }
        let msg = ckBytes(from: data)
        let ok = bytes.withUnsafeBytes { pb in
            msg.withUnsafeBytes { mb in
                sig.withUnsafeBytes { sb in
                    let pptr = pb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let mptr = msg.isEmpty ? nil : mb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    let sptr = sb.baseAddress?.assumingMemoryBound(to: UInt8.self)
                    return ck_ed25519_verify(pptr, pb.count, mptr, msg.count, sptr, sig.count)
                }
            }
        }
        return ok == 1
    }
}
