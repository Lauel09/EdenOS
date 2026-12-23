// SPDX-License-Identifier: MPL-2.0
// CoreTransferable.swift — Clean-room dual-arch Swift ABI implementation
// of CoreTransferable.framework for EdenOS (APP-COTEDITOR-CORETRANSFERABLE-1).

import Combine
import Foundation
import UniformTypeIdentifiers

// MARK: - Core Protocols

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
@preconcurrency public protocol Transferable: Sendable {
    associatedtype Representation: TransferRepresentation
    @TransferRepresentationBuilder<Self> static var transferRepresentation: Self.Representation { get }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public protocol TransferRepresentation<Item>: Sendable {
    associatedtype Item: Transferable
    associatedtype Body: TransferRepresentation
    @TransferRepresentationBuilder<Self.Item> var body: Self.Body { get }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension TransferRepresentation where Body == Never {
    public var body: Never {
        return fatalError("Primitive TransferRepresentation does not have a body")
    }
}

// MARK: - Never Conformances

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension Never: TransferRepresentation {
    public typealias Item = Never
    public typealias Body = Never
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension Never: Transferable {
    public typealias Representation = Never

    public static var transferRepresentation: Never {
        return fatalError("Never does not have a Transferable representation")
    }
}

// MARK: - Visibility

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct TransferRepresentationVisibility: Sendable, Equatable {
    private enum Storage: Equatable, Sendable {
        case all
        case group
        case ownProcess
    }

    private let storage: Storage

    private init(_ storage: Storage) {
        self.storage = storage
    }

    public static let all = TransferRepresentationVisibility(.all)

    @available(iOS, unavailable)
    @available(tvOS, unavailable)
    @available(watchOS, unavailable)
    public static let group = TransferRepresentationVisibility(.group)

    public static let ownProcess = TransferRepresentationVisibility(.ownProcess)

    public static func == (a: TransferRepresentationVisibility, b: TransferRepresentationVisibility) -> Bool {
        return a.storage == b.storage
    }
}

// MARK: - Transferred File Descriptors

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct SentTransferredFile: Sendable {
    public let file: URL
    public let allowAccessingOriginalFile: Bool

    public init(_ file: URL, allowAccessingOriginalFile: Bool = false) {
        self.file = file
        self.allowAccessingOriginalFile = allowAccessingOriginalFile
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct ReceivedTransferredFile: Sendable {
    public let file: URL
    public let isOriginalFile: Bool

    internal init(_ file: URL, isOriginalFile: Bool = false) {
        self.file = file
        self.isOriginalFile = isOriginalFile
    }
}

// MARK: - Built-in Representations

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct DataRepresentation<Item: Transferable>: TransferRepresentation {
    public typealias Body = Never

    internal let contentType: UTType
    internal let exporting: (@Sendable (Item) async throws -> Data)?
    internal let importing: (@Sendable (Data) async throws -> Item)?

    public init(
        contentType: UTType,
        exporting: @escaping @Sendable (Item) async throws -> Data,
        importing: @escaping @Sendable (Data) async throws -> Item
    ) {
        self.contentType = contentType
        self.exporting = exporting
        self.importing = importing
    }

    public init(
        exportedContentType: UTType,
        exporting: @escaping @Sendable (Item) async throws -> Data
    ) {
        self.contentType = exportedContentType
        self.exporting = exporting
        self.importing = nil
    }

    public init(
        importedContentType: UTType,
        importing: @escaping @Sendable (Data) async throws -> Item
    ) {
        self.contentType = importedContentType
        self.exporting = nil
        self.importing = importing
    }

}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct FileRepresentation<Item: Transferable>: TransferRepresentation {
    public typealias Body = Never

    internal let contentType: UTType
    internal let shouldAllowOrAttemptInPlace: Bool
    internal let exporting: (@Sendable (Item) async throws -> SentTransferredFile)?
    internal let importing: (@Sendable (ReceivedTransferredFile) async throws -> Item)?

    public init(
        contentType: UTType,
        shouldAttemptToOpenInPlace: Bool = false,
        exporting: @escaping @Sendable (Item) async throws -> SentTransferredFile,
        importing: @escaping @Sendable (ReceivedTransferredFile) async throws -> Item
    ) {
        self.contentType = contentType
        self.shouldAllowOrAttemptInPlace = shouldAttemptToOpenInPlace
        self.exporting = exporting
        self.importing = importing
    }

    public init(
        exportedContentType: UTType,
        shouldAllowToOpenInPlace: Bool = false,
        exporting: @escaping @Sendable (Item) async throws -> SentTransferredFile
    ) {
        self.contentType = exportedContentType
        self.shouldAllowOrAttemptInPlace = shouldAllowToOpenInPlace
        self.exporting = exporting
        self.importing = nil
    }

    public init(
        importedContentType: UTType,
        shouldAttemptToOpenInPlace: Bool = false,
        importing: @escaping @Sendable (ReceivedTransferredFile) async throws -> Item
    ) {
        self.contentType = importedContentType
        self.shouldAllowOrAttemptInPlace = shouldAttemptToOpenInPlace
        self.exporting = nil
        self.importing = importing
    }

}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct ProxyRepresentation<Item: Transferable, ProxyRepresentation: Transferable>: TransferRepresentation {
    public typealias Body = Never

    internal let syncExporting: (@Sendable (Item) throws -> ProxyRepresentation)?
    internal let asyncExporting: (@Sendable (Item) async throws -> ProxyRepresentation)?
    internal let syncImporting: (@Sendable (ProxyRepresentation) throws -> Item)?
    internal let asyncImporting: (@Sendable (ProxyRepresentation) async throws -> Item)?

    public init(importing: @escaping @Sendable (ProxyRepresentation) throws -> Item) {
        self.syncExporting = nil
        self.asyncExporting = nil
        self.syncImporting = importing
        self.asyncImporting = nil
    }

    @available(iOS 16.1, macOS 13.0, tvOS 16.1, watchOS 9.1, *)
    public init(importing: @escaping @Sendable (ProxyRepresentation) async throws -> Item) {
        self.syncExporting = nil
        self.asyncExporting = nil
        self.syncImporting = nil
        self.asyncImporting = importing
    }

    public init(exporting: @escaping @Sendable (Item) throws -> ProxyRepresentation) {
        self.syncExporting = exporting
        self.asyncExporting = nil
        self.syncImporting = nil
        self.asyncImporting = nil
    }

    @available(iOS, introduced: 16.1, deprecated: 17.0, message: "A synchronous exporter should be used instead.")
    @available(macOS, introduced: 13.0, deprecated: 14.0, message: "A synchronous exporter should be used instead.")
    @available(tvOS, introduced: 16.1, deprecated: 17.0, message: "A synchronous exporter should be used instead.")
    @available(watchOS, introduced: 9.1, deprecated: 10.0, message: "A synchronous exporter should be used instead.")
    public init(exporting: @escaping @Sendable (Item) async throws -> ProxyRepresentation) {
        self.syncExporting = nil
        self.asyncExporting = exporting
        self.syncImporting = nil
        self.asyncImporting = nil
    }

    public init(
        exporting: @escaping @Sendable (Item) throws -> ProxyRepresentation,
        importing: @escaping @Sendable (ProxyRepresentation) throws -> Item
    ) {
        self.syncExporting = exporting
        self.asyncExporting = nil
        self.syncImporting = importing
        self.asyncImporting = nil
    }

    @available(iOS, introduced: 16.1, deprecated: 17.0, message: "A synchronous exporter should be used instead.")
    @available(macOS, introduced: 13.0, deprecated: 14.0, message: "A synchronous exporter should be used instead.")
    @available(tvOS, introduced: 16.1, deprecated: 17.0, message: "A synchronous exporter should be used instead.")
    @available(watchOS, introduced: 9.1, deprecated: 10.0, message: "A synchronous exporter should be used instead.")
    public init(
        exporting: @escaping @Sendable (Item) async throws -> ProxyRepresentation,
        importing: @escaping @Sendable (ProxyRepresentation) async throws -> Item
    ) {
        self.syncExporting = nil
        self.asyncExporting = exporting
        self.syncImporting = nil
        self.asyncImporting = importing
    }

    @available(iOS 17.2, macOS 14.2, tvOS 17.2, watchOS 10.2, *)
    public init(
        exporting: @escaping @Sendable (Item) throws -> ProxyRepresentation,
        importing: @escaping @Sendable (ProxyRepresentation) async throws -> Item
    ) {
        self.syncExporting = exporting
        self.asyncExporting = nil
        self.syncImporting = nil
        self.asyncImporting = importing
    }

}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
internal final class _CodableRepresentationBox: @unchecked Sendable {
    internal let contentType: UTType
    internal let encode: (Any) throws -> Data
    internal let decode: (Data) throws -> Any

    internal init(
        contentType: UTType,
        encode: @escaping (Any) throws -> Data,
        decode: @escaping (Data) throws -> Any
    ) {
        self.contentType = contentType
        self.encode = encode
        self.decode = decode
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
@preconcurrency public struct CodableRepresentation<Item, Encoder, Decoder>: TransferRepresentation, @unchecked Sendable
where Item: Transferable,
      Item: Decodable,
      Item: Encodable,
      Encoder: TopLevelEncoder,
      Encoder: Sendable,
      Decoder: TopLevelDecoder,
      Decoder: Sendable,
      Encoder.Output == Data,
      Decoder.Input == Data
{
    public typealias Body = Never

    internal let _box: _CodableRepresentationBox

    public init(for itemType: Item.Type = Item.self, contentType: UTType)
    where Encoder == JSONEncoder, Decoder == JSONDecoder {
        let enc = JSONEncoder()
        let dec = JSONDecoder()
        self._box = _CodableRepresentationBox(
            contentType: contentType,
            encode: { value in try enc.encode(value as! Item) },
            decode: { data in try dec.decode(Item.self, from: data) }
        )
    }

    public init(for itemType: Item.Type = Item.self, contentType: UTType, encoder: Encoder, decoder: Decoder) {
        self._box = _CodableRepresentationBox(
            contentType: contentType,
            encode: { value in try encoder.encode(value as! Item) },
            decode: { data in try decoder.decode(Item.self, from: data) }
        )
    }
}

// MARK: - Tuple & Modifier Representations

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct TupleTransferRepresentation<Item: Transferable, Value: Sendable>: TransferRepresentation {
    @usableFromInline
    internal var value: Value

    @usableFromInline
    internal init(_ value: Value) {
        self.value = value
    }

    public var body: some TransferRepresentation {
        _EmptyTransferRepresentation<Item>()
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
internal struct _EmptyTransferRepresentation<Item: Transferable>: TransferRepresentation {
    internal typealias Body = Never
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
public struct _ConditionalTransferRepresentation<Base: TransferRepresentation>: TransferRepresentation {
    public typealias Item = Base.Item
    public typealias Body = Never

    internal let base: Base
    internal let condition: @Sendable (Base.Item) -> Bool

    internal init(base: Base, condition: @escaping @Sendable (Base.Item) -> Bool) {
        self.base = base
        self.condition = condition
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
internal struct _VisibilityTransferRepresentation<Base: TransferRepresentation>: TransferRepresentation {
    internal typealias Item = Base.Item
    internal typealias Body = Never

    internal let base: Base
    internal let visibility: TransferRepresentationVisibility
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
internal struct _SuggestedFileNameTransferRepresentation<Base: TransferRepresentation>: TransferRepresentation {
    internal typealias Item = Base.Item
    internal typealias Body = Never

    internal let base: Base
    internal let fileNameProvider: @Sendable (Base.Item) -> String?
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension TransferRepresentation {
    public func visibility(_ visibility: TransferRepresentationVisibility) -> some TransferRepresentation<Self.Item> {
        return _VisibilityTransferRepresentation(base: self, visibility: visibility)
    }

    public func exportingCondition(_ condition: @escaping @Sendable (Self.Item) -> Bool) -> _ConditionalTransferRepresentation<Self> {
        return _ConditionalTransferRepresentation(base: self, condition: condition)
    }

    public func suggestedFileName(_ fileName: String) -> some TransferRepresentation<Self.Item> {
        return _SuggestedFileNameTransferRepresentation(base: self, fileNameProvider: { _ in fileName })
    }

    @available(iOS 17.0, macOS 14.0, tvOS 17.0, watchOS 10.0, *)
    public func suggestedFileName(_ fileName: @escaping @Sendable (Self.Item) -> String?) -> some TransferRepresentation<Self.Item> {
        return _SuggestedFileNameTransferRepresentation(base: self, fileNameProvider: fileName)
    }
}

// MARK: - Result Builder

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
@resultBuilder public struct TransferRepresentationBuilder<Item: Transferable> {
    public static func buildExpression<Encoder, Decoder>(
        _ content: CodableRepresentation<Item, Encoder, Decoder>
    ) -> CodableRepresentation<Item, Encoder, Decoder>
    where Item: Decodable,
          Item: Encodable,
          Encoder: TopLevelEncoder,
          Decoder: TopLevelDecoder,
          Encoder.Output == Data,
          Decoder.Input == Data
    {
        return content
    }

    @_alwaysEmitIntoClient
    public static func buildExpression<R>(_ content: R) -> R
    where Item == R.Item, R: TransferRepresentation {
        content
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<Content>(_ content: Content) -> Content
    where Item == Content.Item, Content: TransferRepresentation {
        (content)
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2>(
        _ content1: C1, _ content2: C2
    ) -> TupleTransferRepresentation<Item, (C1, C2)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation,
          C1.Item == C2.Item {
        TupleTransferRepresentation<Item, (C1, C2)>((content1, content2))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3>(
        _ content1: C1, _ content2: C2, _ content3: C3
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3)>((content1, content2, content3))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4)>((content1, content2, content3, content4))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5)>((content1, content2, content3, content4, content5))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5, C6>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5, _ content6: C6
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation, C6: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item, C5.Item == C6.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6)>((content1, content2, content3, content4, content5, content6))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5, C6, C7>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5, _ content6: C6, _ content7: C7
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation, C6: TransferRepresentation, C7: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item, C5.Item == C6.Item, C6.Item == C7.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7)>((content1, content2, content3, content4, content5, content6, content7))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5, C6, C7, C8>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5, _ content6: C6, _ content7: C7, _ content8: C8
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation, C6: TransferRepresentation, C7: TransferRepresentation, C8: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item, C5.Item == C6.Item, C6.Item == C7.Item, C7.Item == C8.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8)>((content1, content2, content3, content4, content5, content6, content7, content8))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5, C6, C7, C8, C9>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5, _ content6: C6, _ content7: C7, _ content8: C8, _ content9: C9
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8, C9)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation, C6: TransferRepresentation, C7: TransferRepresentation, C8: TransferRepresentation, C9: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item, C5.Item == C6.Item, C6.Item == C7.Item, C7.Item == C8.Item, C8.Item == C9.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8, C9)>((content1, content2, content3, content4, content5, content6, content7, content8, content9))
    }

    @_alwaysEmitIntoClient
    public static func buildBlock<C1, C2, C3, C4, C5, C6, C7, C8, C9, C10>(
        _ content1: C1, _ content2: C2, _ content3: C3, _ content4: C4, _ content5: C5, _ content6: C6, _ content7: C7, _ content8: C8, _ content9: C9, _ content10: C10
    ) -> TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8, C9, C10)>
    where Item == C1.Item,
          C1: TransferRepresentation, C2: TransferRepresentation, C3: TransferRepresentation, C4: TransferRepresentation, C5: TransferRepresentation, C6: TransferRepresentation, C7: TransferRepresentation, C8: TransferRepresentation, C9: TransferRepresentation, C10: TransferRepresentation,
          C1.Item == C2.Item, C2.Item == C3.Item, C3.Item == C4.Item, C4.Item == C5.Item, C5.Item == C6.Item, C6.Item == C7.Item, C7.Item == C8.Item, C8.Item == C9.Item, C9.Item == C10.Item {
        TupleTransferRepresentation<Item, (C1, C2, C3, C4, C5, C6, C7, C8, C9, C10)>((content1, content2, content3, content4, content5, content6, content7, content8, content9, content10))
    }
}

// MARK: - Standard Conformances

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension Data: Transferable {
    public static var transferRepresentation: some TransferRepresentation {
        DataRepresentation(contentType: .data) { data in
            data
        } importing: { data in
            data
        }
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension String: Transferable {
    public static var transferRepresentation: some TransferRepresentation {
        DataRepresentation(contentType: .utf8PlainText) { string in
            Data(string.utf8)
        } importing: { data in
            guard let string = String(data: data, encoding: .utf8) else {
                throw CocoaError(.fileReadInapplicableStringEncoding)
            }
            return string
        }
    }
}

@available(iOS 16.0, macOS 13.0, tvOS 16.0, watchOS 9.0, *)
extension URL: Transferable {
    public static var transferRepresentation: some TransferRepresentation {
        DataRepresentation(contentType: .url) { url in
            Data(url.absoluteString.utf8)
        } importing: { data in
            guard let str = String(data: data, encoding: .utf8),
                  let url = URL(string: str) else {
                throw CocoaError(.fileReadCorruptFile)
            }
            return url
        }
    }
}
