// SPDX-License-Identifier: MPL-2.0
// app_iterm2_cryptokit_test.swift — Differential parity test for EdenOS CryptoKit.framework
// Compiles cleanly against both host macOS Apple CryptoKit and EdenOS CryptoKit.

import CryptoKit
import Foundation

private var checks = 0
private var fails = 0

private let hexDigits: [Character] = ["0", "1", "2", "3", "4", "5", "6", "7",
                                      "8", "9", "a", "b", "c", "d", "e", "f"]

private func hex(_ data: Data) -> String {
    var out = ""
    out.reserveCapacity(data.count * 2)
    for b in data {
        out.append(hexDigits[Int(b >> 4)])
        out.append(hexDigits[Int(b & 0x0f)])
    }
    return out
}

private func hex<S: Sequence>(_ seq: S) -> String where S.Element == UInt8 {
    var out = ""
    for b in seq {
        out.append(hexDigits[Int(b >> 4)])
        out.append(hexDigits[Int(b & 0x0f)])
    }
    return out
}

private func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    checks += 1
    if cond {
        print("CHECK \(name): PASS\(detail.isEmpty ? "" : " \(detail)")")
    } else {
        fails += 1
        print("CHECK \(name): FAIL\(detail.isEmpty ? "" : " \(detail)")")
    }
}

private func hashViaGeneric<H: HashFunction>(_ type: H.Type, chunks: [Data]) -> [UInt8] {
    var hasher = H()
    for chunk in chunks {
        chunk.withUnsafeBytes { buf in
            hasher.update(bufferPointer: buf)
        }
    }
    let digest = hasher.finalize()
    return digest.withUnsafeBytes { Array($0) }
}

@main
struct AppIterm2CryptoKitTest {
    static func main() {
        // 1. SHA256 (one-shot, streaming via HashFunction generic, empty, RFC vector)
        let msg = Data("hello world".utf8)
        let d1 = SHA256.hash(data: msg)
        let d1Hex = hex(d1)
        check("sha256_oneshot", d1Hex == "b94d27b9934d3e08a52e52d7da7dabfac484efe37a5380ee9088f7ace2efcde9", d1Hex)

        let dEmpty = SHA256.hash(data: Data())
        let dEmptyHex = hex(dEmpty)
        check("sha256_empty", dEmptyHex == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", dEmptyHex)

        let streamed = hashViaGeneric(SHA256.self, chunks: [Data("hello ".utf8), Data("world".utf8)])
        check("sha256_streaming_generic", hex(streamed) == d1Hex, hex(streamed))

        let d1Contig = d1.withUnsafeBytes { Array($0) }
        let d1Seq = Array(d1)
        check("sha256_digest_conformances", d1Contig == d1Seq && d1Contig.count == 32, "len=\(d1Contig.count)")

        // 2. SymmetricKey
        let rawKey16 = Data([0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                             0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f])
        let sym16 = SymmetricKey(data: rawKey16)
        let sym16Bytes = sym16.withUnsafeBytes { Data($0) }
        check("symkey_init_data", sym16.bitCount == 128 && sym16Bytes == rawKey16, "bits=\(sym16.bitCount)")

        let symRand = SymmetricKey(size: .bits256)
        let symRandLen = symRand.withUnsafeBytes { $0.count }
        check("symkey_init_size", symRand.bitCount == 256 && symRandLen == 32, "bits=\(symRand.bitCount)")

        // 3. HMAC<SHA256> (RFC 4231 Test Case 2: key = "Jefe", data = "what do ya want for nothing?")
        let hmacKey = SymmetricKey(data: Data("Jefe".utf8))
        let hmacData = Data("what do ya want for nothing?".utf8)
        let mac = HMAC<SHA256>.authenticationCode(for: hmacData, using: hmacKey)
        let macHex = hex(mac)
        let macContig = mac.withUnsafeBytes { Array($0) }
        let macSeq = Array(mac)
        check("hmac_sha256_rfc4231", macHex == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", macHex)
        check("hmac_conformances", macContig == macSeq && macContig.count == 32, "len=\(macContig.count)")

        // 4. HKDF<SHA256> (RFC 5869 Test Case 1 with salt+info, and info-only variant)
        let ikm = SymmetricKey(data: Data(repeating: 0x0b, count: 22))
        let salt = Data([0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                         0x08, 0x09, 0x0a, 0x0b, 0x0c])
        let info = Data([0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9])
        let okm1 = HKDF<SHA256>.deriveKey(inputKeyMaterial: ikm, salt: salt, info: info, outputByteCount: 42)
        let okm1Hex = hex(okm1.withUnsafeBytes { Data($0) })
        check("hkdf_sha256_salt_info", okm1Hex == "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865", okm1Hex)

        let okm2 = HKDF<SHA256>.deriveKey(inputKeyMaterial: ikm, info: info, outputByteCount: 32)
        let okm2Hex = hex(okm2.withUnsafeBytes { Data($0) })
        check("hkdf_sha256_info_only", okm2Hex.count == 64, okm2Hex)

        // 5. AES.GCM (128-bit & 256-bit, fixed nonce, AAD, combined round-trip, tamper detection)
        do {
            let key128 = SymmetricKey(data: rawKey16)
            let nonce12 = try AES.GCM.Nonce(data: Data([0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
                                                        0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b]))
            let pt = Data("EdenOS AES-GCM-128 payload".utf8)
            let aad = Data("associated-header-v1".utf8)
            let sealed = try AES.GCM.seal(pt, using: key128, nonce: nonce12, authenticating: aad)
            let combined = sealed.combined
            check("aes_gcm_128_seal", combined != nil && sealed.ciphertext.count == pt.count && sealed.tag.count == 16,
                  "ct=\(hex(sealed.ciphertext)) tag=\(hex(sealed.tag))")

            let reopenedBox = try AES.GCM.SealedBox(combined: combined!)
            let opened = try AES.GCM.open(reopenedBox, using: key128, authenticating: aad)
            check("aes_gcm_128_open", opened == pt, "len=\(opened.count)")

            // Tamper AAD
            var aadTamperCaught = false
            do {
                _ = try AES.GCM.open(reopenedBox, using: key128, authenticating: Data("wrong-aad".utf8))
            } catch CryptoKitError.authenticationFailure {
                aadTamperCaught = true
            } catch {
                aadTamperCaught = false
            }
            check("aes_gcm_128_tamper_aad", aadTamperCaught)

            // Tamper ciphertext
            var tamperedBytes = combined!
            tamperedBytes[15] ^= 0x01
            let tamperedBox = try AES.GCM.SealedBox(combined: tamperedBytes)
            var ctTamperCaught = false
            do {
                _ = try AES.GCM.open(tamperedBox, using: key128, authenticating: aad)
            } catch CryptoKitError.authenticationFailure {
                ctTamperCaught = true
            } catch {
                ctTamperCaught = false
            }
            check("aes_gcm_128_tamper_ct", ctTamperCaught)
        } catch {
            check("aes_gcm_128_suite", false, "err=\(error)")
        }

        do {
            let key256 = SymmetricKey(data: Data((0..<32).map { UInt8($0) }))
            let nonce12 = try AES.GCM.Nonce(data: Data((0xa0..<0xac).map { UInt8($0) }))
            let pt = Data("EdenOS AES-GCM-256 payload!".utf8)
            let aad = Data("aad-256".utf8)
            let sealed = try AES.GCM.seal(pt, using: key256, nonce: nonce12, authenticating: aad)
            let opened = try AES.GCM.open(sealed, using: key256, authenticating: aad)
            check("aes_gcm_256_roundtrip", opened == pt, "ct=\(hex(sealed.ciphertext)) tag=\(hex(sealed.tag))")

            // Short combined throws incorrectParameterSize
            var shortCaught = false
            do {
                _ = try AES.GCM.SealedBox(combined: Data([1, 2, 3]))
            } catch CryptoKitError.incorrectParameterSize {
                shortCaught = true
            } catch {
                shortCaught = false
            }
            check("aes_gcm_short_combined", shortCaught)
        } catch {
            check("aes_gcm_256_suite", false, "err=\(error)")
        }

        // 6. ChaChaPoly (seal + open + combined + tamper)
        do {
            let key = SymmetricKey(data: Data((0x20..<0x40).map { UInt8($0) }))
            let nonce = try ChaChaPoly.Nonce(data: Data((0x50..<0x5c).map { UInt8($0) }))
            let pt = Data("EdenOS ChaCha20-Poly1305 message".utf8)
            let sealed = try ChaChaPoly.seal(pt, using: key, nonce: nonce)
            check("chachapoly_seal", sealed.ciphertext.count == pt.count && sealed.tag.count == 16 && sealed.combined.count == 12 + pt.count + 16,
                  "ct=\(hex(sealed.ciphertext)) tag=\(hex(sealed.tag))")

            let reopenedBox = try ChaChaPoly.SealedBox(combined: sealed.combined)
            let opened = try ChaChaPoly.open(reopenedBox, using: key)
            check("chachapoly_open", opened == pt, "len=\(opened.count)")

            var tampered = sealed.combined
            tampered[tampered.count - 1] ^= 0xff
            let tamperedBox = try ChaChaPoly.SealedBox(combined: tampered)
            var tamperCaught = false
            do {
                _ = try ChaChaPoly.open(tamperedBox, using: key)
            } catch CryptoKitError.authenticationFailure {
                tamperCaught = true
            } catch {
                tamperCaught = false
            }
            check("chachapoly_tamper", tamperCaught)
        } catch {
            check("chachapoly_suite", false, "err=\(error)")
        }

        // 7. Curve25519.Signing (RFC 8032 Test Vector 1: deterministic Ed25519 sign + verify + invalid)
        do {
            let seedHex = "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"
            let expectedPubHex = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"
            let expectedSigHex = "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"

            func fromHex(_ s: String) -> Data {
                var out = Data()
                var idx = s.startIndex
                while idx < s.endIndex {
                    let next = s.index(idx, offsetBy: 2)
                    out.append(UInt8(s[idx..<next], radix: 16)!)
                    idx = next
                }
                return out
            }

            let priv = try Curve25519.Signing.PrivateKey(rawRepresentation: fromHex(seedHex))
            let pub = priv.publicKey
            let pubHex = hex(pub.rawRepresentation)
            check("ed25519_pubkey_rfc8032", pubHex == expectedPubHex, pubHex)

            let pubParsed = try Curve25519.Signing.PublicKey(rawRepresentation: pub.rawRepresentation)
            let rfc8032Sig = fromHex(expectedSigHex)
            check("ed25519_verify_rfc8032_vec", pubParsed.isValidSignature(rfc8032Sig, for: Data()), "len=\(rfc8032Sig.count)")

            let sigEmpty = try priv.signature(for: Data())
            check("ed25519_sign_empty", sigEmpty.count == 64 && pubParsed.isValidSignature(sigEmpty, for: Data()), "len=\(sigEmpty.count)")

            var badSig = sigEmpty
            badSig[0] ^= 0x01
            check("ed25519_verify_tampered_sig", !pubParsed.isValidSignature(badSig, for: Data()))
            check("ed25519_verify_tampered_msg", !pubParsed.isValidSignature(sigEmpty, for: Data([0x01])))

            let msg2 = Data("iTerm2 Ed25519 verification payload".utf8)
            let sig2 = try priv.signature(for: msg2)
            check("ed25519_sign_verify_msg", sig2.count == 64 && pubParsed.isValidSignature(sig2, for: msg2), "len=\(sig2.count)")
        } catch {
            check("ed25519_suite", false, "err=\(error)")
        }

        print("CHECKS=\(checks)")
        print("FAILS=\(fails)")
        print("HB-APP-ITERM2-CRYPTOKIT-PROBE-DONE")
        exit(fails == 0 ? 0 : 1)
    }
}
