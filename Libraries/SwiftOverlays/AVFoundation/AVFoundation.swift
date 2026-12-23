// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin AVFoundation Swift overlay for EdenOS (arm64 + x86_64).

@_exported import AVFoundation
import CoreGraphics
import CoreMedia
import Foundation

public class AVAnyAsyncProperty: CustomStringConvertible, @unchecked Sendable {
  internal init() {}

  public var description: String {
    return "AVAnyAsyncProperty"
  }
}

public class AVPartialAsyncProperty<Root>: AVAnyAsyncProperty, @unchecked Sendable {
  @usableFromInline
  final internal let key: String
  private let rootName: String

  internal init(rootName: String, key: String) {
    self.rootName = rootName
    self.key = key
    super.init()
  }

  @usableFromInline
  final internal var backDeployedKey: String {
    return key
  }

  override public var description: String {
    return "\(rootName).\(key)"
  }
}

public class AVAsyncProperty<Root, Value>: AVPartialAsyncProperty<Root>, @unchecked Sendable {
  private let getter: (Root) -> Value

  internal init(rootName: String, key: String, getter: @escaping (Root) -> Value) {
    self.getter = getter
    super.init(rootName: rootName, key: key)
  }

  internal func extractValue(from root: Root) -> Value {
    return getter(root)
  }
}

extension AVAsyncProperty {
  @frozen public enum Status {
    case notYetLoaded
    case loading
    case loaded(Value)
    case failed(NSError)
  }
}

extension AVAsyncProperty.Status: Equatable where Value: Equatable {
  public static func == (
    lhs: AVAsyncProperty<Root, Value>.Status,
    rhs: AVAsyncProperty<Root, Value>.Status
  ) -> Bool {
    switch (lhs, rhs) {
    case (.notYetLoaded, .notYetLoaded):
      return true
    case (.loading, .loading):
      return true
    case (.loaded(let a), .loaded(let b)):
      return a == b
    case (.failed(let a), .failed(let b)):
      return a == b
    default:
      return false
    }
  }
}

extension AVAsyncProperty.Status: Sendable where Value: Sendable {}

extension AVAsyncProperty.Status: CustomStringConvertible {
  public var description: String {
    switch self {
    case .notYetLoaded:
      return "Not yet loaded"
    case .loading:
      return "Loading"
    case .loaded(let value):
      return "Loaded (\(value))"
    case .failed(let error):
      return "Failed (\(error))"
    }
  }
}

extension AVPartialAsyncProperty where Root: AVAsset {
  public static var duration: AVAsyncProperty<Root, CMTime> {
    return AVAsyncProperty<Root, CMTime>(rootName: "AVAsset", key: "duration") {
      $0.duration
    }
  }

  public static var tracks: AVAsyncProperty<Root, [AVAssetTrack]> {
    return AVAsyncProperty<Root, [AVAssetTrack]>(rootName: "AVAsset", key: "tracks") {
      $0.tracks
    }
  }

  public static var isPlayable: AVAsyncProperty<Root, Bool> {
    return AVAsyncProperty<Root, Bool>(rootName: "AVAsset", key: "playable") {
      $0.isPlayable
    }
  }

  public static var isReadable: AVAsyncProperty<Root, Bool> {
    return AVAsyncProperty<Root, Bool>(rootName: "AVAsset", key: "readable") {
      $0.isReadable
    }
  }

  public static var hasProtectedContent: AVAsyncProperty<Root, Bool> {
    return AVAsyncProperty<Root, Bool>(rootName: "AVAsset", key: "hasProtectedContent") {
      $0.hasProtectedContent
    }
  }
}

extension AVPartialAsyncProperty where Root: AVURLAsset {
  public static var tracks: AVAsyncProperty<Root, [AVAssetTrack]> {
    return AVAsyncProperty<Root, [AVAssetTrack]>(rootName: "AVURLAsset", key: "tracks") {
      $0.tracks
    }
  }
}

extension AVPartialAsyncProperty where Root: AVAssetTrack {
  public static var naturalSize: AVAsyncProperty<Root, CGSize> {
    return AVAsyncProperty<Root, CGSize>(rootName: "AVAssetTrack", key: "naturalSize") {
      $0.naturalSize
    }
  }

  public static var preferredTransform: AVAsyncProperty<Root, CGAffineTransform> {
    return AVAsyncProperty<Root, CGAffineTransform>(
      rootName: "AVAssetTrack",
      key: "preferredTransform"
    ) {
      $0.preferredTransform
    }
  }

  public static var timeRange: AVAsyncProperty<Root, CMTimeRange> {
    return AVAsyncProperty<Root, CMTimeRange>(rootName: "AVAssetTrack", key: "timeRange") {
      $0.timeRange
    }
  }

  public static var naturalTimeScale: AVAsyncProperty<Root, CMTimeScale> {
    return AVAsyncProperty<Root, CMTimeScale>(rootName: "AVAssetTrack", key: "naturalTimeScale") {
      $0.naturalTimeScale
    }
  }

  public static var isPlayable: AVAsyncProperty<Root, Bool> {
    return AVAsyncProperty<Root, Bool>(rootName: "AVAssetTrack", key: "playable") {
      $0.isPlayable
    }
  }

  public static var isEnabled: AVAsyncProperty<Root, Bool> {
    return AVAsyncProperty<Root, Bool>(rootName: "AVAssetTrack", key: "enabled") {
      $0.isEnabled
    }
  }

  public static var estimatedDataRate: AVAsyncProperty<Root, Float> {
    return AVAsyncProperty<Root, Float>(rootName: "AVAssetTrack", key: "estimatedDataRate") {
      $0.estimatedDataRate
    }
  }
}

extension AVAsynchronousKeyValueLoading {
  public func status<T>(of property: AVAsyncProperty<Self, T>) -> AVAsyncProperty<Self, T>.Status {
    var err: NSError? = nil
    let raw = statusOfValue(forKey: property.key, error: &err)
    switch raw {
    case .unknown:
      return .notYetLoaded
    case .loading:
      return .loading
    case .loaded:
      return .loaded(property.extractValue(from: self))
    case .failed:
      let nsErr = err ?? NSError(
        domain: AVFoundationErrorDomain,
        code: -11800,
        userInfo: [NSLocalizedDescriptionKey: "Failed to load property \(property.key)"]
      )
      return .failed(nsErr)
    case .cancelled:
      let nsErr = err ?? NSError(
        domain: NSCocoaErrorDomain,
        code: NSUserCancelledError,
        userInfo: nil
      )
      return .failed(nsErr)
    @unknown default:
      return .notYetLoaded
    }
  }

  @usableFromInline
  internal func value<T>(of loadedProperty: AVAsyncProperty<Self, T>) throws -> T {
    let st = status(of: loadedProperty)
    switch st {
    case .loaded(let value):
      return value
    case .failed(let error):
      throw error
    default:
      throw NSError(
        domain: AVFoundationErrorDomain,
        code: -11800,
        userInfo: [NSLocalizedDescriptionKey: "Unexpected status (\(st))"]
      )
    }
  }

  private func _awaitKeys(_ keys: [String]) async {
    await withCheckedContinuation { (continuation: CheckedContinuation<Void, Never>) in
      self.loadValuesAsynchronously(forKeys: keys) {
        continuation.resume()
      }
    }
  }

  public func load<T>(
    _ property: AVAsyncProperty<Self, T>,
    isolation: isolated (any Actor)? = #isolation
  ) async throws -> T {
    await _awaitKeys([property.key])
    return try value(of: property)
  }

  public func load<A, B, each C>(
    _ firstProperty: AVAsyncProperty<Self, A>,
    _ secondProperty: AVAsyncProperty<Self, B>,
    _ properties: repeat AVAsyncProperty<Self, each C>,
    isolation: isolated (any Actor)? = #isolation
  ) async throws -> (A, B, repeat each C) {
    var keys: [String] = [firstProperty.key, secondProperty.key]
    for p in repeat each properties {
      keys.append(p.key)
    }
    await _awaitKeys(keys)
    let a = try value(of: firstProperty)
    let b = try value(of: secondProperty)
    return (a, b, repeat try value(of: each properties))
  }
}
