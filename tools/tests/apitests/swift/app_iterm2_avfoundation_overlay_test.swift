// SPDX-License-Identifier: MPL-2.0
// app_iterm2_avfoundation_overlay_test.swift
// macOS-clean differential apitest for libswiftAVFoundation.dylib
// (AVAnyAsyncProperty, AVPartialAsyncProperty, AVAsyncProperty, Status,
// status(of:), load(_:), variadic load(_:_:_:)) for iTerm2 3.7.10 & CotEditor 7.2.1.

import AVFoundation
import CoreGraphics
import CoreMedia
import Darwin
import Foundation

private var gChecks = 0
private var gFails = 0

private func emitCheck(_ key: String, _ value: String, ok: Bool) {
  gChecks += 1
  if !ok {
    gFails += 1
  }
  print("CHECK \(key): \(value)")
}

private func writeTestWav(path: String) -> Bool {
  let sampleRate: UInt32 = 44100
  let numChannels: UInt16 = 1
  let bitsPerSample: UInt16 = 16
  let numSamples: UInt32 = sampleRate // 1.0 second
  let dataSize: UInt32 = numSamples * UInt32(numChannels) * UInt32(bitsPerSample / 8)
  let riffSize: UInt32 = 36 + dataSize
  let byteRate: UInt32 = sampleRate * UInt32(numChannels) * UInt32(bitsPerSample / 8)
  let blockAlign: UInt16 = numChannels * (bitsPerSample / 8)

  var bytes = [UInt8]()
  bytes.reserveCapacity(44 + Int(dataSize))

  func appendASCII(_ s: String) {
    bytes.append(contentsOf: s.utf8)
  }
  func appendU16(_ v: UInt16) {
    let le = v.littleEndian
    bytes.append(UInt8(le & 0xff))
    bytes.append(UInt8((le >> 8) & 0xff))
  }
  func appendU32(_ v: UInt32) {
    let le = v.littleEndian
    bytes.append(UInt8(le & 0xff))
    bytes.append(UInt8((le >> 8) & 0xff))
    bytes.append(UInt8((le >> 16) & 0xff))
    bytes.append(UInt8((le >> 24) & 0xff))
  }

  appendASCII("RIFF")
  appendU32(riffSize)
  appendASCII("WAVE")
  appendASCII("fmt ")
  appendU32(16)
  appendU16(1) // PCM
  appendU16(numChannels)
  appendU32(sampleRate)
  appendU32(byteRate)
  appendU16(blockAlign)
  appendU16(bitsPerSample)
  appendASCII("data")
  appendU32(dataSize)
  bytes.append(contentsOf: repeatElement(UInt8(0), count: Int(dataSize)))

  let data = Data(bytes)
  do {
    try data.write(to: URL(fileURLWithPath: path))
    return true
  } catch {
    return false
  }
}

@main
struct AppIterm2AVFoundationOverlayTest {
  static func main() async {
    testPropertyDescriptions()
    testStatusDescriptions()
    await testAssetAndTrackAsyncLoading()

    print("CHECKS=\(gChecks)")
    print("FAILS=\(gFails)")
    print("HB-APP-ITERM2-AVFOUNDATION-PROBE-DONE")
    if gFails != 0 {
      exit(1)
    }
  }

  static func testPropertyDescriptions() {
    let pDur: AVAsyncProperty<AVAsset, CMTime> = .duration
    let pSize: AVAsyncProperty<AVAssetTrack, CGSize> = .naturalSize
    let pTx: AVAsyncProperty<AVAssetTrack, CGAffineTransform> = .preferredTransform

    let anyDur: AVAnyAsyncProperty = pDur
    let anySize: AVAnyAsyncProperty = pSize
    let anyTx: AVAnyAsyncProperty = pTx

    emitCheck("prop_dur_desc", anyDur.description, ok: anyDur.description == "AVAsset.duration")
    emitCheck("prop_size_desc", anySize.description, ok: anySize.description == "AVAssetTrack.naturalSize")
    emitCheck("prop_tx_desc", anyTx.description, ok: anyTx.description == "AVAssetTrack.preferredTransform")
  }

  static func testStatusDescriptions() {
    let sNotYet: AVAsyncProperty<AVAsset, CMTime>.Status = .notYetLoaded
    let sLoading: AVAsyncProperty<AVAsset, CMTime>.Status = .loading
    let sLoaded: AVAsyncProperty<AVAsset, CMTime>.Status = .loaded(CMTime.zero)
    let sFailed: AVAsyncProperty<AVAsset, CMTime>.Status = .failed(NSError(domain: "TestDomain", code: 42))

    emitCheck("status_not_yet", sNotYet.description, ok: sNotYet.description == "Not yet loaded")
    emitCheck("status_loading", sLoading.description, ok: sLoading.description == "Loading")
    emitCheck(
      "status_loaded_prefix",
      "\(sLoaded.description.hasPrefix("Loaded ("))",
      ok: sLoaded.description.hasPrefix("Loaded (")
    )
    emitCheck(
      "status_failed_prefix",
      "\(sFailed.description.hasPrefix("Failed ("))",
      ok: sFailed.description.hasPrefix("Failed (")
    )
  }

  static func testAssetAndTrackAsyncLoading() async {
    let wavPath = "/tmp/hb-avf-overlay-test-\(getpid()).wav"
    defer { unlink(wavPath) }

    let wrote = writeTestWav(path: wavPath)
    emitCheck("wav_created", "\(wrote)", ok: wrote)
    guard wrote else { return }

    let asset = AVURLAsset(url: URL(fileURLWithPath: wavPath))

    do {
      let dur = try await asset.load(.duration)
      let ms = Int64((dur.seconds * 1000.0).rounded())
      emitCheck("asset_load_duration_ms", "\(ms)", ok: abs(ms - 1000) <= 10)
    } catch {
      emitCheck("asset_load_duration_ms", "err", ok: false)
    }

    let durStatus = asset.status(of: .duration)
    var statusLoadedOk = false
    if case .loaded(let d) = durStatus {
      statusLoadedOk = abs(d.seconds - 1.0) <= 0.01
    }
    emitCheck("asset_status_duration", "\(statusLoadedOk)", ok: statusLoadedOk)
    emitCheck(
      "asset_status_desc",
      "\(durStatus.description.hasPrefix("Loaded ("))",
      ok: durStatus.description.hasPrefix("Loaded (")
    )

    do {
      let tracks = try await asset.load(.tracks)
      emitCheck("asset_load_tracks_count", "\(tracks.count)", ok: tracks.count == 1)

      if let track = tracks.first {
        let (ns, pt) = try await track.load(.naturalSize, .preferredTransform)
        let nsOk = (ns.width == 0 && ns.height == 0)
        let ptOk = (pt == CGAffineTransform.identity)
        emitCheck("track_load2_natural_size", "\(Int(ns.width))x\(Int(ns.height))", ok: nsOk)
        emitCheck("track_load2_pref_transform", "\(ptOk)", ok: ptOk)

        let (ns3, pt3, playable3) = try await track.load(.naturalSize, .preferredTransform, .isPlayable)
        let load3Ok = (ns3 == ns && pt3 == pt && playable3)
        emitCheck("track_load3_variadic", "\(load3Ok)", ok: load3Ok)

        let stSize = track.status(of: .naturalSize)
        var sizeStatusOk = false
        if case .loaded(let sz) = stSize {
          sizeStatusOk = (sz.width == 0 && sz.height == 0)
        }
        emitCheck("track_status_natural_size", "\(sizeStatusOk)", ok: sizeStatusOk)

        let stTx = track.status(of: .preferredTransform)
        var txStatusOk = false
        if case .loaded(let tr) = stTx {
          txStatusOk = (tr == CGAffineTransform.identity)
        }
        emitCheck("track_status_pref_transform", "\(txStatusOk)", ok: txStatusOk)
      } else {
        emitCheck("track_load2_natural_size", "missing", ok: false)
        emitCheck("track_load2_pref_transform", "missing", ok: false)
        emitCheck("track_load3_variadic", "missing", ok: false)
        emitCheck("track_status_natural_size", "missing", ok: false)
        emitCheck("track_status_pref_transform", "missing", ok: false)
      }
    } catch {
      emitCheck("asset_load_tracks_count", "err", ok: false)
    }

    // Verify failed load throws on nonexistent file
    let missingAsset = AVURLAsset(url: URL(fileURLWithPath: "/tmp/hb-avf-nonexistent-\(getpid()).wav"))
    var didThrow = false
    do {
      _ = try await missingAsset.load(.duration)
    } catch {
      didThrow = true
    }
    emitCheck("missing_asset_load_throws", "\(didThrow)", ok: didThrow)
  }
}
