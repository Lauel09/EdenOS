// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin CoreMedia Swift overlay for EdenOS (arm64 + x86_64).

@_exported import CoreMedia

extension CMTime {
  public init(seconds: Double, preferredTimescale: CMTimeScale) {
    self = CMTimeMakeWithSeconds(seconds, preferredTimescale: preferredTimescale)
  }

  public init(value: CMTimeValue, timescale: CMTimeScale) {
    self = CMTimeMake(value: value, timescale: timescale)
  }
}

extension CMTime {
  public var isValid: Bool {
    return flags.contains(.valid)
  }

  public var isPositiveInfinity: Bool {
    return isValid && flags.contains(.positiveInfinity)
  }

  public var isNegativeInfinity: Bool {
    return isValid && flags.contains(.negativeInfinity)
  }

  public var isIndefinite: Bool {
    return isValid && flags.contains(.indefinite)
  }

  public var isNumeric: Bool {
    return flags.intersection([.valid, .impliedValueFlagsMask]) == .valid
  }

  public var hasBeenRounded: Bool {
    return isNumeric && flags.contains(.hasBeenRounded)
  }

  public var seconds: Double {
    return CMTimeGetSeconds(self)
  }

  public func convertScale(
    _ newTimescale: Int32,
    method: CMTimeRoundingMethod
  ) -> CMTime {
    return CMTimeConvertScale(self, timescale: newTimescale, method: method)
  }
}

public func CMTIME_IS_VALID(_ time: CMTime) -> Bool {
  return time.isValid
}

public func CMTIME_IS_INVALID(_ time: CMTime) -> Bool {
  return !time.isValid
}

public func CMTIME_IS_POSITIVEINFINITY(_ time: CMTime) -> Bool {
  return time.isPositiveInfinity
}

public func CMTIME_IS_NEGATIVEINFINITY(_ time: CMTime) -> Bool {
  return time.isNegativeInfinity
}

public func CMTIME_IS_INDEFINITE(_ time: CMTime) -> Bool {
  return time.isIndefinite
}

public func CMTIME_IS_NUMERIC(_ time: CMTime) -> Bool {
  return time.isNumeric
}

public func CMTIME_HAS_BEEN_ROUNDED(_ time: CMTime) -> Bool {
  return time.hasBeenRounded
}

extension CMTime {
  public static func + (addend1: CMTime, addend2: CMTime) -> CMTime {
    return CMTimeAdd(addend1, addend2)
  }

  public static func - (minuend: CMTime, subtrahend: CMTime) -> CMTime {
    return CMTimeSubtract(minuend, subtrahend)
  }
}

extension CMTime: Equatable, Comparable {
  public static func < (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) < 0
  }

  public static func <= (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) <= 0
  }

  public static func > (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) > 0
  }

  public static func >= (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) >= 0
  }

  public static func == (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) == 0
  }

  public static func != (time1: CMTime, time2: CMTime) -> Bool {
    return CMTimeCompare(time1, time2) != 0
  }
}

extension CMTime: Hashable {
  public func hash(into hasher: inout Hasher) {
    if isNumeric {
      let s = seconds
      hasher.combine(s == 0.0 ? 0.0 : s)
      hasher.combine(epoch)
    } else {
      hasher.combine(flags.rawValue)
    }
  }
}
