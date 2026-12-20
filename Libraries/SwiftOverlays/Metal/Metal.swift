// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin Metal Swift overlay for EdenOS (arm64 + x86_64).

@_exported import Metal
import Foundation

public struct MTLLogContainer: Sequence {
  public struct Iterator: IteratorProtocol {
    private let _logs: [MTLFunctionLog]
    private var _index: Int = 0

    internal init(_ logs: [MTLFunctionLog]) {
      self._logs = logs
    }

    public mutating func next() -> MTLFunctionLog? {
      guard _index < _logs.count else { return nil }
      let item = _logs[_index]
      _index += 1
      return item
    }
  }

  private let _logs: [MTLFunctionLog]

  internal init(_ logs: [MTLFunctionLog] = []) {
    self._logs = logs
  }

  public func makeIterator() -> Iterator {
    return Iterator(_logs)
  }
}

extension MTLCommandBuffer {
  public var logs: MTLLogContainer {
    return MTLLogContainer()
  }
}

extension MTLBlitCommandEncoder {
  public func fill(buffer: MTLBuffer, range: Range<Int>, value: UInt8) {
    __fill(buffer, range: NSRange(location: range.lowerBound, length: range.count), value: value)
  }
}

extension MTLRenderCommandEncoder {
  public func setViewports(_ viewports: [MTLViewport]) {
    viewports.withUnsafeBufferPointer { buf in
      if let base = buf.baseAddress, !buf.isEmpty {
        __setViewports(base, count: buf.count)
      }
    }
  }

  public func setScissorRects(_ scissorRects: [MTLScissorRect]) {
    scissorRects.withUnsafeBufferPointer { buf in
      if let base = buf.baseAddress, !buf.isEmpty {
        __setScissorRects(base, count: buf.count)
      }
    }
  }

  public func setVertexBuffers(_ buffers: [MTLBuffer?], offsets: [Int], range: Range<Int>) {
    buffers.withUnsafeBufferPointer { bBuf in
      offsets.withUnsafeBufferPointer { oBuf in
        guard let bBase = bBuf.baseAddress, let oBase = oBuf.baseAddress, !range.isEmpty else { return }
        __setVertexBuffers(
          bBase,
          offsets: oBase,
          with: NSRange(location: range.lowerBound, length: range.count)
        )
      }
    }
  }

  public func setVertexTextures(_ textures: [MTLTexture?], range: Range<Int>) {
    textures.withUnsafeBufferPointer { tBuf in
      guard let tBase = tBuf.baseAddress, !range.isEmpty else { return }
      __setVertexTextures(
        tBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func setVertexSamplerStates(_ samplers: [MTLSamplerState?], range: Range<Int>) {
    samplers.withUnsafeBufferPointer { sBuf in
      guard let sBase = sBuf.baseAddress, !range.isEmpty else { return }
      __setVertexSamplerStates(
        sBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func setFragmentBuffers(_ buffers: [MTLBuffer?], offsets: [Int], range: Range<Int>) {
    buffers.withUnsafeBufferPointer { bBuf in
      offsets.withUnsafeBufferPointer { oBuf in
        guard let bBase = bBuf.baseAddress, let oBase = oBuf.baseAddress, !range.isEmpty else { return }
        __setFragmentBuffers(
          bBase,
          offsets: oBase,
          with: NSRange(location: range.lowerBound, length: range.count)
        )
      }
    }
  }

  public func setFragmentTextures(_ textures: [MTLTexture?], range: Range<Int>) {
    textures.withUnsafeBufferPointer { tBuf in
      guard let tBase = tBuf.baseAddress, !range.isEmpty else { return }
      __setFragmentTextures(
        tBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func setFragmentSamplerStates(_ samplers: [MTLSamplerState?], range: Range<Int>) {
    samplers.withUnsafeBufferPointer { sBuf in
      guard let sBase = sBuf.baseAddress, !range.isEmpty else { return }
      __setFragmentSamplerStates(
        sBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func useResources(_ resources: [MTLResource], usage: MTLResourceUsage) {
    resources.withUnsafeBufferPointer { rBuf in
      if let base = rBuf.baseAddress, !rBuf.isEmpty {
        __use(base, count: rBuf.count, usage: usage)
      }
    }
  }

  public func useHeaps(_ heaps: [MTLHeap]) {
    heaps.withUnsafeBufferPointer { hBuf in
      if let base = hBuf.baseAddress, !hBuf.isEmpty {
        __use(base, count: hBuf.count)
      }
    }
  }
}

extension MTLComputeCommandEncoder {
  public func setBuffers(_ buffers: [MTLBuffer?], offsets: [Int], range: Range<Int>) {
    buffers.withUnsafeBufferPointer { bBuf in
      offsets.withUnsafeBufferPointer { oBuf in
        guard let bBase = bBuf.baseAddress, let oBase = oBuf.baseAddress, !range.isEmpty else { return }
        __setBuffers(
          bBase,
          offsets: oBase,
          with: NSRange(location: range.lowerBound, length: range.count)
        )
      }
    }
  }

  public func setTextures(_ textures: [MTLTexture?], range: Range<Int>) {
    textures.withUnsafeBufferPointer { tBuf in
      guard let tBase = tBuf.baseAddress, !range.isEmpty else { return }
      __setTextures(
        tBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func setSamplerStates(_ samplers: [MTLSamplerState?], range: Range<Int>) {
    samplers.withUnsafeBufferPointer { sBuf in
      guard let sBase = sBuf.baseAddress, !range.isEmpty else { return }
      __setSamplerStates(
        sBase,
        with: NSRange(location: range.lowerBound, length: range.count)
      )
    }
  }

  public func useResources(_ resources: [MTLResource], usage: MTLResourceUsage) {
    resources.withUnsafeBufferPointer { rBuf in
      if let base = rBuf.baseAddress, !rBuf.isEmpty {
        __use(base, count: rBuf.count, usage: usage)
      }
    }
  }

  public func useHeaps(_ heaps: [MTLHeap]) {
    heaps.withUnsafeBufferPointer { hBuf in
      if let base = hBuf.baseAddress, !hBuf.isEmpty {
        __use(base, count: hBuf.count)
      }
    }
  }
}

extension MTLTexture {
  public func makeTextureView(
    pixelFormat: MTLPixelFormat,
    textureType: MTLTextureType,
    levels levelRange: Range<Int>,
    slices sliceRange: Range<Int>
  ) -> MTLTexture? {
    return __newTextureView(
      with: pixelFormat,
      textureType: textureType,
      levels: NSRange(location: levelRange.lowerBound, length: levelRange.count),
      slices: NSRange(location: sliceRange.lowerBound, length: sliceRange.count)
    )
  }

  public func makeTextureView(
    pixelFormat: MTLPixelFormat,
    textureType: MTLTextureType,
    levels levelRange: Range<Int>,
    slices sliceRange: Range<Int>,
    swizzle: MTLTextureSwizzleChannels
  ) -> MTLTexture? {
    return __newTextureView(
      with: pixelFormat,
      textureType: textureType,
      levels: NSRange(location: levelRange.lowerBound, length: levelRange.count),
      slices: NSRange(location: sliceRange.lowerBound, length: sliceRange.count),
      swizzle: swizzle
    )
  }
}
