// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Dual-arch Foundation overlay implementation of ReferenceConvertible, IndexSet,
// IndexSet.Index, IndexSet.RangeView, and NSIndexSet Objective-C bridging
// (FND-SWIFT-FOUNDATION-4).
// Compiled with -module-name Foundation -import-underlying-module -enable-library-evolution.

@_exported import Foundation

// MARK: - C / ObjC Runtime Helpers (EdenFoundationBridgeP7ObjC.m)

@_silgen_name("eden_nsindexset_create_from_ranges")
private func _eden_nsindexset_create_from_ranges(
  _ locs: UnsafePointer<UInt>?,
  _ lens: UnsafePointer<UInt>?,
  _ count: Int
) -> NSIndexSet

@_silgen_name("eden_nsindexset_copy_ranges")
private func _eden_nsindexset_copy_ranges(
  _ nsIndexSet: AnyObject,
  _ outLocs: UnsafeMutablePointer<UInt>?,
  _ outLens: UnsafeMutablePointer<UInt>?,
  _ cap: Int
) -> Int

// MARK: - ReferenceConvertible

public protocol ReferenceConvertible : CustomStringConvertible, CustomDebugStringConvertible, Hashable {
  associatedtype ReferenceType : NSObject, NSCopying
}

// MARK: - IndexSet

public struct IndexSet : ReferenceConvertible, Equatable, BidirectionalCollection, SetAlgebra, Sendable {
  public typealias ReferenceType = NSIndexSet
  public typealias Element = Int
  public typealias ArrayLiteralElement = Int

  // Sorted, disjoint, non-empty, non-adjacent ranges in 0..<Int.max
  internal var _ranges: [Range<Int>]

  // MARK: - RangeView

  public struct RangeView : Equatable, BidirectionalCollection, Sendable {
    public typealias Index = Int
    public typealias Element = Range<IndexSet.Element>

    internal let _ranges: [Range<Int>]
    public let startIndex: RangeView.Index
    public let endIndex: RangeView.Index

    internal init(ranges: [Range<Int>]) {
      self._ranges = ranges
      self.startIndex = 0
      self.endIndex = ranges.count
    }

    public func makeIterator() -> IndexingIterator<IndexSet.RangeView> {
      return IndexingIterator(_elements: self)
    }

    public subscript(index: RangeView.Index) -> Range<IndexSet.Element> {
      return _ranges[index]
    }

    public subscript(bounds: Range<RangeView.Index>) -> Slice<IndexSet.RangeView> {
      return Slice(base: self, bounds: bounds)
    }

    public func index(after i: RangeView.Index) -> RangeView.Index {
      return i + 1
    }

    public func index(before i: RangeView.Index) -> RangeView.Index {
      return i - 1
    }

    public static func == (lhs: IndexSet.RangeView, rhs: IndexSet.RangeView) -> Bool {
      return lhs._ranges == rhs._ranges
    }
  }

  // MARK: - Index

  public struct Index : CustomStringConvertible, Equatable, Comparable, Sendable {
    internal let _value: Int
    internal let _rangeIndex: Int

    internal init(value: Int, rangeIndex: Int) {
      self._value = value
      self._rangeIndex = rangeIndex
    }

    public var description: String {
      return "Index(\(_value) in range \(_rangeIndex))"
    }

    public static func == (lhs: IndexSet.Index, rhs: IndexSet.Index) -> Bool {
      return lhs._value == rhs._value
    }

    public static func < (lhs: IndexSet.Index, rhs: IndexSet.Index) -> Bool {
      return lhs._value < rhs._value
    }

    public static func <= (lhs: IndexSet.Index, rhs: IndexSet.Index) -> Bool {
      return lhs._value <= rhs._value
    }

    public static func > (lhs: IndexSet.Index, rhs: IndexSet.Index) -> Bool {
      return lhs._value > rhs._value
    }

    public static func >= (lhs: IndexSet.Index, rhs: IndexSet.Index) -> Bool {
      return lhs._value >= rhs._value
    }
  }

  // MARK: - Initializers

  public init() {
    self._ranges = []
  }

  public init(integer: IndexSet.Element) {
    precondition(integer >= 0 && integer < Int.max, "Index out of range")
    self._ranges = [integer..<(integer + 1)]
  }

  public init(integersIn range: Range<IndexSet.Element>) {
    if range.isEmpty {
      self._ranges = []
    } else {
      precondition(range.lowerBound >= 0 && range.upperBound <= Int.max, "Range out of bounds")
      self._ranges = [range]
    }
  }

  public init<R: RangeExpression>(integersIn range: R) where R.Bound == Int {
    let resolved = range.relative(to: 0..<Int.max)
    self.init(integersIn: resolved)
  }

  internal init(_normalizedRanges ranges: [Range<Int>]) {
    self._ranges = ranges
  }

  // MARK: - Normalization Helper

  private static func _coalesce(_ input: [Range<Int>]) -> [Range<Int>] {
    if input.count <= 1 {
      return input.filter { !$0.isEmpty }
    }
    var sorted = input.filter { !$0.isEmpty }
    if sorted.count <= 1 {
      return sorted
    }
    sorted.sort { lhs, rhs in
      if lhs.lowerBound != rhs.lowerBound {
        return lhs.lowerBound < rhs.lowerBound
      }
      return lhs.upperBound < rhs.upperBound
    }
    var result: [Range<Int>] = []
    result.reserveCapacity(sorted.count)
    var cur = sorted[0]
    for i in 1..<sorted.count {
      let next = sorted[i]
      if next.lowerBound <= cur.upperBound {
        if next.upperBound > cur.upperBound {
          cur = cur.lowerBound..<next.upperBound
        }
      } else {
        result.append(cur)
        cur = next
      }
    }
    result.append(cur)
    return result
  }

  // Binary search: first index `i` where `_ranges[i].upperBound > value`
  private func _firstRangeEndingAfter(_ value: Int) -> Int {
    var lo = 0
    var hi = _ranges.count
    while lo < hi {
      let mid = lo + ((hi - lo) >> 1)
      if _ranges[mid].upperBound <= value {
        lo = mid + 1
      } else {
        hi = mid
      }
    }
    return lo
  }

  // MARK: - Collection / BidirectionalCollection

  public var count: Int {
    var total = 0
    for r in _ranges {
      total += r.count
    }
    return total
  }

  public var isEmpty: Bool {
    return _ranges.isEmpty
  }

  public var startIndex: IndexSet.Index {
    if let firstRange = _ranges.first {
      return Index(value: firstRange.lowerBound, rangeIndex: 0)
    }
    return Index(value: Int.max, rangeIndex: 0)
  }

  public var endIndex: IndexSet.Index {
    return Index(value: Int.max, rangeIndex: _ranges.count)
  }

  public func makeIterator() -> IndexingIterator<IndexSet> {
    return IndexingIterator(_elements: self)
  }

  public subscript(index: IndexSet.Index) -> IndexSet.Element {
    return index._value
  }

  public subscript(bounds: Range<IndexSet.Index>) -> Slice<IndexSet> {
    return Slice(base: self, bounds: bounds)
  }

  public func index(after i: IndexSet.Index) -> IndexSet.Index {
    let r = _ranges[i._rangeIndex]
    let nextVal = i._value + 1
    if nextVal < r.upperBound {
      return Index(value: nextVal, rangeIndex: i._rangeIndex)
    }
    let nextRange = i._rangeIndex + 1
    if nextRange < _ranges.count {
      return Index(value: _ranges[nextRange].lowerBound, rangeIndex: nextRange)
    }
    return endIndex
  }

  public func formIndex(after i: inout IndexSet.Index) {
    i = index(after: i)
  }

  public func index(before i: IndexSet.Index) -> IndexSet.Index {
    if i._rangeIndex == _ranges.count {
      let lastIdx = _ranges.count - 1
      return Index(value: _ranges[lastIdx].upperBound - 1, rangeIndex: lastIdx)
    }
    let r = _ranges[i._rangeIndex]
    if i._value > r.lowerBound {
      return Index(value: i._value - 1, rangeIndex: i._rangeIndex)
    }
    let prevIdx = i._rangeIndex - 1
    return Index(value: _ranges[prevIdx].upperBound - 1, rangeIndex: prevIdx)
  }

  public func formIndex(before i: inout IndexSet.Index) {
    i = index(before: i)
  }

  public var first: IndexSet.Element? {
    return _ranges.first?.lowerBound
  }

  public var last: IndexSet.Element? {
    guard let lastRange = _ranges.last else { return nil }
    return lastRange.upperBound - 1
  }

  // MARK: - RangeView Accessors

  public var rangeView: IndexSet.RangeView {
    return RangeView(ranges: _ranges)
  }

  public func rangeView(of range: Range<IndexSet.Element>) -> IndexSet.RangeView {
    if range.isEmpty || _ranges.isEmpty {
      return RangeView(ranges: [])
    }
    var clipped: [Range<Int>] = []
    var i = _firstRangeEndingAfter(range.lowerBound)
    while i < _ranges.count {
      let r = _ranges[i]
      if r.lowerBound >= range.upperBound {
        break
      }
      let lo = Swift.max(r.lowerBound, range.lowerBound)
      let hi = Swift.min(r.upperBound, range.upperBound)
      if lo < hi {
        clipped.append(lo..<hi)
      }
      i += 1
    }
    return RangeView(ranges: clipped)
  }

  public func rangeView<R: RangeExpression>(of range: R) -> IndexSet.RangeView where R.Bound == Int {
    return rangeView(of: range.relative(to: 0..<Int.max))
  }

  // MARK: - Queries

  public func integerGreaterThan(_ integer: IndexSet.Element) -> IndexSet.Element? {
    if integer == Int.max || _ranges.isEmpty {
      return nil
    }
    let target = integer < 0 ? 0 : integer + 1
    let idx = _firstRangeEndingAfter(target)
    if idx >= _ranges.count {
      return nil
    }
    let r = _ranges[idx]
    return Swift.max(r.lowerBound, target)
  }

  public func integerLessThan(_ integer: IndexSet.Element) -> IndexSet.Element? {
    if integer <= 0 || _ranges.isEmpty {
      return nil
    }
    let target = integer - 1
    let idx = _firstRangeEndingAfter(target)
    if idx < _ranges.count && _ranges[idx].lowerBound <= target {
      return target
    }
    if idx > 0 {
      return _ranges[idx - 1].upperBound - 1
    }
    return nil
  }

  public func integerGreaterThanOrEqualTo(_ integer: IndexSet.Element) -> IndexSet.Element? {
    if _ranges.isEmpty {
      return nil
    }
    let target = Swift.max(0, integer)
    let idx = _firstRangeEndingAfter(target)
    if idx >= _ranges.count {
      return nil
    }
    return Swift.max(_ranges[idx].lowerBound, target)
  }

  public func integerLessThanOrEqualTo(_ integer: IndexSet.Element) -> IndexSet.Element? {
    if integer < 0 || _ranges.isEmpty {
      return nil
    }
    let idx = _firstRangeEndingAfter(integer)
    if idx < _ranges.count && _ranges[idx].lowerBound <= integer {
      return integer
    }
    if idx > 0 {
      return _ranges[idx - 1].upperBound - 1
    }
    return nil
  }

  public func indexRange(in range: Range<IndexSet.Element>) -> Range<IndexSet.Index> {
    if range.isEmpty || _ranges.isEmpty {
      return endIndex..<endIndex
    }
    let startIdx = _firstRangeEndingAfter(range.lowerBound)
    if startIdx >= _ranges.count || _ranges[startIdx].lowerBound >= range.upperBound {
      return endIndex..<endIndex
    }
    let lowerVal = Swift.max(_ranges[startIdx].lowerBound, range.lowerBound)
    let lower = Index(value: lowerVal, rangeIndex: startIdx)

    var endIdx = _firstRangeEndingAfter(range.upperBound - 1)
    if endIdx < _ranges.count {
      if _ranges[endIdx].lowerBound < range.upperBound {
        if range.upperBound < _ranges[endIdx].upperBound {
          return lower..<Index(value: range.upperBound, rangeIndex: endIdx)
        }
        endIdx += 1
        if endIdx < _ranges.count {
          return lower..<Index(value: _ranges[endIdx].lowerBound, rangeIndex: endIdx)
        }
        return lower..<endIndex
      } else {
        return lower..<Index(value: _ranges[endIdx].lowerBound, rangeIndex: endIdx)
      }
    }
    return lower..<endIndex
  }

  public func indexRange<R: RangeExpression>(in range: R) -> Range<IndexSet.Index> where R.Bound == Int {
    return indexRange(in: range.relative(to: 0..<Int.max))
  }

  public func count(in range: Range<IndexSet.Element>) -> Int {
    if range.isEmpty || _ranges.isEmpty {
      return 0
    }
    var total = 0
    var i = _firstRangeEndingAfter(range.lowerBound)
    while i < _ranges.count {
      let r = _ranges[i]
      if r.lowerBound >= range.upperBound {
        break
      }
      let lo = Swift.max(r.lowerBound, range.lowerBound)
      let hi = Swift.min(r.upperBound, range.upperBound)
      if lo < hi {
        total += hi - lo
      }
      i += 1
    }
    return total
  }

  public func count<R: RangeExpression>(in range: R) -> Int where R.Bound == Int {
    return count(in: range.relative(to: 0..<Int.max))
  }

  public func contains(_ integer: IndexSet.Element) -> Bool {
    if integer < 0 || _ranges.isEmpty {
      return false
    }
    let idx = _firstRangeEndingAfter(integer)
    return idx < _ranges.count && _ranges[idx].lowerBound <= integer
  }

  public func contains(integersIn range: Range<IndexSet.Element>) -> Bool {
    if range.isEmpty {
      return false
    }
    if _ranges.isEmpty {
      return false
    }
    let idx = _firstRangeEndingAfter(range.lowerBound)
    if idx >= _ranges.count {
      return false
    }
    let r = _ranges[idx]
    return r.lowerBound <= range.lowerBound && r.upperBound >= range.upperBound
  }

  public func contains<R: RangeExpression>(integersIn range: R) -> Bool where R.Bound == Int {
    return contains(integersIn: range.relative(to: 0..<Int.max))
  }

  public func contains(integersIn indexSet: IndexSet) -> Bool {
    for r in indexSet._ranges {
      if !contains(integersIn: r) {
        return false
      }
    }
    return true
  }

  public func intersects(integersIn range: Range<IndexSet.Element>) -> Bool {
    if range.isEmpty || _ranges.isEmpty {
      return false
    }
    let idx = _firstRangeEndingAfter(range.lowerBound)
    return idx < _ranges.count && _ranges[idx].lowerBound < range.upperBound
  }

  public func intersects<R: RangeExpression>(integersIn range: R) -> Bool where R.Bound == Int {
    return intersects(integersIn: range.relative(to: 0..<Int.max))
  }

  // MARK: - SetAlgebra Operations

  public func union(_ other: IndexSet) -> IndexSet {
    if _ranges.isEmpty { return other }
    if other._ranges.isEmpty { return self }
    var merged: [Range<Int>] = []
    merged.reserveCapacity(_ranges.count + other._ranges.count)
    var i = 0
    var j = 0
    while i < _ranges.count || j < other._ranges.count {
      let next: Range<Int>
      if j >= other._ranges.count || (i < _ranges.count && _ranges[i].lowerBound <= other._ranges[j].lowerBound) {
        next = _ranges[i]
        i += 1
      } else {
        next = other._ranges[j]
        j += 1
      }
      if let last = merged.last, next.lowerBound <= last.upperBound {
        if next.upperBound > last.upperBound {
          merged[merged.count - 1] = last.lowerBound..<next.upperBound
        }
      } else {
        merged.append(next)
      }
    }
    return IndexSet(_normalizedRanges: merged)
  }

  public mutating func formUnion(_ other: IndexSet) {
    self = union(other)
  }

  public func intersection(_ other: IndexSet) -> IndexSet {
    if _ranges.isEmpty || other._ranges.isEmpty {
      return IndexSet()
    }
    var result: [Range<Int>] = []
    var i = 0
    var j = 0
    while i < _ranges.count && j < other._ranges.count {
      let a = _ranges[i]
      let b = other._ranges[j]
      let lo = Swift.max(a.lowerBound, b.lowerBound)
      let hi = Swift.min(a.upperBound, b.upperBound)
      if lo < hi {
        result.append(lo..<hi)
      }
      if a.upperBound < b.upperBound {
        i += 1
      } else {
        j += 1
      }
    }
    return IndexSet(_normalizedRanges: result)
  }

  public mutating func formIntersection(_ other: IndexSet) {
    self = intersection(other)
  }

  public func symmetricDifference(_ other: IndexSet) -> IndexSet {
    var result = union(other)
    let inter = intersection(other)
    for r in inter._ranges {
      result.remove(integersIn: r)
    }
    return result
  }

  public mutating func formSymmetricDifference(_ other: IndexSet) {
    self = symmetricDifference(other)
  }

  // MARK: - Mutations

  @discardableResult
  public mutating func insert(_ integer: IndexSet.Element) -> (inserted: Bool, memberAfterInsert: IndexSet.Element) {
    insert(integersIn: integer..<(integer + 1))
    return (true, integer)
  }

  @discardableResult
  public mutating func update(with integer: IndexSet.Element) -> IndexSet.Element? {
    if contains(integer) {
      return integer
    }
    insert(integersIn: integer..<(integer + 1))
    return nil
  }

  @discardableResult
  public mutating func remove(_ integer: IndexSet.Element) -> IndexSet.Element? {
    if !contains(integer) {
      return nil
    }
    remove(integersIn: integer..<(integer + 1))
    return integer
  }

  public mutating func removeAll() {
    _ranges.removeAll()
  }

  public mutating func insert(integersIn range: Range<IndexSet.Element>) {
    if range.isEmpty {
      return
    }
    precondition(range.lowerBound >= 0 && range.upperBound <= Int.max, "Range out of bounds")
    if _ranges.isEmpty {
      _ranges = [range]
      return
    }
    var newLo = range.lowerBound
    var newHi = range.upperBound
    var result: [Range<Int>] = []
    result.reserveCapacity(_ranges.count + 1)
    var inserted = false
    for r in _ranges {
      if r.upperBound < newLo {
        result.append(r)
      } else if r.lowerBound > newHi {
        if !inserted {
          result.append(newLo..<newHi)
          inserted = true
        }
        result.append(r)
      } else {
        newLo = Swift.min(newLo, r.lowerBound)
        newHi = Swift.max(newHi, r.upperBound)
      }
    }
    if !inserted {
      result.append(newLo..<newHi)
    }
    _ranges = result
  }

  public mutating func insert<R: RangeExpression>(integersIn range: R) where R.Bound == Int {
    insert(integersIn: range.relative(to: 0..<Int.max))
  }

  public mutating func remove(integersIn range: Range<IndexSet.Element>) {
    if range.isEmpty || _ranges.isEmpty {
      return
    }
    var result: [Range<Int>] = []
    result.reserveCapacity(_ranges.count + 1)
    for r in _ranges {
      if r.upperBound <= range.lowerBound || r.lowerBound >= range.upperBound {
        result.append(r)
      } else {
        if r.lowerBound < range.lowerBound {
          result.append(r.lowerBound..<range.lowerBound)
        }
        if r.upperBound > range.upperBound {
          result.append(range.upperBound..<r.upperBound)
        }
      }
    }
    _ranges = result
  }

  public mutating func remove(integersIn range: ClosedRange<IndexSet.Element>) {
    precondition(range.upperBound < Int.max, "Range upperBound out of bounds")
    remove(integersIn: range.lowerBound..<(range.upperBound + 1))
  }

  // MARK: - Filtering & Shifting

  public func filteredIndexSet(
    in range: Range<IndexSet.Element>,
    includeInteger: (IndexSet.Element) throws -> Bool
  ) rethrows -> IndexSet {
    if range.isEmpty || _ranges.isEmpty {
      return IndexSet()
    }
    var resultRanges: [Range<Int>] = []
    var currentStart: Int? = nil
    var currentEnd: Int = 0
    for r in rangeView(of: range) {
      for v in r {
        if try includeInteger(v) {
          if let start = currentStart {
            if v == currentEnd {
              currentEnd = v + 1
            } else {
              resultRanges.append(start..<currentEnd)
              currentStart = v
              currentEnd = v + 1
            }
          } else {
            currentStart = v
            currentEnd = v + 1
          }
        }
      }
    }
    if let start = currentStart {
      resultRanges.append(start..<currentEnd)
    }
    return IndexSet(_normalizedRanges: resultRanges)
  }

  public func filteredIndexSet(
    in range: ClosedRange<IndexSet.Element>,
    includeInteger: (IndexSet.Element) throws -> Bool
  ) rethrows -> IndexSet {
    return try filteredIndexSet(
      in: range.lowerBound..<(range.upperBound + 1),
      includeInteger: includeInteger
    )
  }

  public func filteredIndexSet(
    includeInteger: (IndexSet.Element) throws -> Bool
  ) rethrows -> IndexSet {
    return try filteredIndexSet(in: 0..<Int.max, includeInteger: includeInteger)
  }

  public mutating func shift(startingAt integer: IndexSet.Element, by delta: Int) {
    if delta == 0 || _ranges.isEmpty {
      return
    }
    var updated: [Range<Int>] = []
    updated.reserveCapacity(_ranges.count + 1)
    if delta > 0 {
      for r in _ranges {
        if r.upperBound <= integer {
          updated.append(r)
        } else if r.lowerBound >= integer {
          let newLo = r.lowerBound <= Int.max - delta ? r.lowerBound + delta : Int.max
          let newHi = r.upperBound <= Int.max - delta ? r.upperBound + delta : Int.max
          if newLo < newHi {
            updated.append(newLo..<newHi)
          }
        } else {
          // Straddles `integer`
          updated.append(r.lowerBound..<integer)
          let newLo = integer <= Int.max - delta ? integer + delta : Int.max
          let newHi = r.upperBound <= Int.max - delta ? r.upperBound + delta : Int.max
          if newLo < newHi {
            updated.append(newLo..<newHi)
          }
        }
      }
      _ranges = updated
    } else {
      // Negative shift: delete [max(0, integer + delta) ..< integer),
      // shift elements >= integer down by delta, and drop anything shifted < 0.
      let absDelta = (delta == Int.min) ? Int.max : -delta
      let deleteStart = integer > absDelta ? (integer - absDelta) : 0
      for r in _ranges {
        // Keep portion strictly below deleteStart
        if r.lowerBound < deleteStart {
          let keepHi = Swift.min(r.upperBound, deleteStart)
          if r.lowerBound < keepHi {
            updated.append(r.lowerBound..<keepHi)
          }
        }
        // Shift portion at or above integer
        if r.upperBound > integer {
          let shiftLo = Swift.max(r.lowerBound, integer)
          let shiftedLo = shiftLo > absDelta ? (shiftLo - absDelta) : 0
          let shiftedHi = r.upperBound > absDelta ? (r.upperBound - absDelta) : 0
          if shiftedLo < shiftedHi {
            updated.append(shiftedLo..<shiftedHi)
          }
        }
      }
      _ranges = IndexSet._coalesce(updated)
    }
  }

  // MARK: - Equatable & Hashable

  public static func == (lhs: IndexSet, rhs: IndexSet) -> Bool {
    return lhs._ranges == rhs._ranges
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(_ranges.count)
    for r in _ranges {
      hasher.combine(r.lowerBound)
      hasher.combine(r.upperBound)
    }
  }
}

// MARK: - CustomStringConvertible / CustomDebugStringConvertible / CustomReflectable

extension IndexSet : CustomStringConvertible, CustomDebugStringConvertible, CustomReflectable {
  public var description: String {
    return "\(count) indexes"
  }

  public var debugDescription: String {
    if _ranges.isEmpty {
      return "[]"
    }
    let parts = _ranges.map { r -> String in
      if r.count == 1 {
        return "\(r.lowerBound)"
      }
      return "\(r.lowerBound)..\(r.upperBound - 1)"
    }
    return "[\(parts.joined(separator: ", "))]"
  }

  public var customMirror: Mirror {
    let children: [(label: String?, value: Any)] = _ranges.map { (nil, $0) }
    return Mirror(self, children: children, displayStyle: .set)
  }
}

// MARK: - _ObjectiveCBridgeable

extension IndexSet : _ObjectiveCBridgeable {
  public typealias _ObjectiveCType = NSIndexSet

  public static func _getObjectiveCType() -> Any.Type {
    return NSIndexSet.self
  }

  @_semantics("convertToObjectiveC")
  public func _bridgeToObjectiveC() -> NSIndexSet {
    if _ranges.isEmpty {
      return _eden_nsindexset_create_from_ranges(nil, nil, 0)
    }
    var locs: [UInt] = []
    var lens: [UInt] = []
    locs.reserveCapacity(_ranges.count)
    lens.reserveCapacity(_ranges.count)
    for r in _ranges {
      locs.append(UInt(r.lowerBound))
      lens.append(UInt(r.count))
    }
    return locs.withUnsafeBufferPointer { locBuf in
      lens.withUnsafeBufferPointer { lenBuf in
        _eden_nsindexset_create_from_ranges(locBuf.baseAddress, lenBuf.baseAddress, _ranges.count)
      }
    }
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSIndexSet, result: inout IndexSet?) {
    result = _unconditionallyBridgeFromObjectiveC(x)
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSIndexSet, result: inout IndexSet?) -> Bool {
    result = _unconditionallyBridgeFromObjectiveC(x)
    return true
  }

  @_effects(readonly)
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSIndexSet?) -> IndexSet {
    guard let src = source else {
      return IndexSet()
    }
    let count = _eden_nsindexset_copy_ranges(src, nil, nil, 0)
    if count <= 0 {
      return IndexSet()
    }
    var locs = Array<UInt>(repeating: 0, count: count)
    var lens = Array<UInt>(repeating: 0, count: count)
    let copied = locs.withUnsafeMutableBufferPointer { locBuf in
      lens.withUnsafeMutableBufferPointer { lenBuf in
        _eden_nsindexset_copy_ranges(src, locBuf.baseAddress, lenBuf.baseAddress, count)
      }
    }
    let n = Swift.min(copied, count)
    var ranges: [Range<Int>] = []
    ranges.reserveCapacity(n)
    for i in 0..<n {
      let lo = Int(locs[i])
      let len = Int(lens[i])
      if len > 0 && lo >= 0 && lo <= Int.max - len {
        ranges.append(lo..<(lo + len))
      }
    }
    return IndexSet(_normalizedRanges: IndexSet._coalesce(ranges))
  }
}

// MARK: - Codable

extension IndexSet : Codable {
  private enum CodingKeys : String, CodingKey {
    case indexes
  }

  private struct RangeCoding : Codable {
    let location: Int
    let length: Int
  }

  public init(from decoder: Decoder) throws {
    let container = try decoder.container(keyedBy: CodingKeys.self)
    let decoded = try container.decode([RangeCoding].self, forKey: .indexes)
    var ranges: [Range<Int>] = []
    ranges.reserveCapacity(decoded.count)
    for rc in decoded {
      if rc.length > 0 && rc.location >= 0 && rc.location <= Int.max - rc.length {
        ranges.append(rc.location..<(rc.location + rc.length))
      }
    }
    self._ranges = IndexSet._coalesce(ranges)
  }

  public func encode(to encoder: Encoder) throws {
    var container = encoder.container(keyedBy: CodingKeys.self)
    let encoded = _ranges.map { RangeCoding(location: $0.lowerBound, length: $0.count) }
    try container.encode(encoded, forKey: .indexes)
  }
}
