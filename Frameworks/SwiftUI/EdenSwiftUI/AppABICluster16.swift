// SPDX-License-Identifier: MPL-2.0
// AppABICluster16.swift — SwiftUI ABI Cluster 16 (APP-COTEDITOR-SWIFTUI-ABI-16):
// CoreTransferable-backed drag/drop/copy/fileExporter modifiers,
// DeveloperToolsSupport.ImageResource Image initializer, and ForEach.create ABI.

import SwiftUICore
import CoreTransferable
import DeveloperToolsSupport
import UniformTypeIdentifiers
import Foundation
import AppKit

// MARK: - TableRowContent / DynamicTableRowContent Transferable Modifiers

extension TableRowContent {
    public func draggable<T: Transferable>(
        _ payload: @autoclosure @escaping () -> T
    ) -> some TableRowContent<Self.TableRowValue> {
        _ = payload
        return self
    }
}

extension DynamicTableRowContent {
    public func dropDestination<T: Transferable>(
        for payloadType: T.Type = T.self,
        action: @escaping (Int, [T]) -> Void
    ) -> ModifiedContent<Self, OnInsertTableRowModifier> {
        _ = payloadType
        _ = action
        return ModifiedContent(content: self, modifier: OnInsertTableRowModifier())
    }
}

// MARK: - View Transferable Modifiers (fileExporter, dragContainer, dropDestination, copyable, draggable)

extension View {
    public func fileExporter<T: Transferable>(
        isPresented: Binding<Bool>,
        item: T?,
        contentTypes: [UTType] = [],
        defaultFilename: String? = nil,
        onCompletion: @escaping (Result<URL, any Error>) -> Void,
        onCancellation: @escaping () -> Void = {}
    ) -> some View {
        _ = isPresented
        _ = item
        _ = contentTypes
        _ = defaultFilename
        _ = onCompletion
        _ = onCancellation
        return self
    }

    public func dragContainer<Item: Transferable & Identifiable, Data: Collection>(
        for itemType: Item.Type = Item.self,
        in namespace: Namespace.ID? = nil,
        _ payload: @escaping ([Item.ID]) -> Data
    ) -> some View where Item == Data.Element, Item.ID: Sendable {
        _ = itemType
        _ = namespace
        _ = payload
        return self
    }

    public func dropDestination<T: Transferable>(
        for type: T.Type = T.self,
        isEnabled: Bool = true,
        action: @escaping ([T], DropSession) -> Void
    ) -> some View {
        _ = type
        _ = isEnabled
        _ = action
        return self
    }

    public func copyable<T: Transferable>(
        _ payload: @autoclosure @escaping () -> [T]
    ) -> some View {
        _ = payload
        return self
    }

    public func draggable<T: Transferable & Identifiable>(
        _ payloadType: T.Type = T.self,
        containerNamespace: Namespace.ID? = nil,
        _ payload: @escaping () -> T?
    ) -> some View where T.ID: Sendable {
        _ = payloadType
        _ = containerNamespace
        _ = payload
        return self
    }

    public func draggable<T: Transferable & Identifiable>(
        _ payloadType: T.Type = T.self,
        item: @autoclosure @escaping () -> T?,
        containerNamespace: Namespace.ID? = nil
    ) -> some View where T.ID: Sendable {
        _ = payloadType
        _ = item
        _ = containerNamespace
        return self
    }
}

// MARK: - Image(ImageResource) Bridge

extension Image {
    public init(_ resource: ImageResource) {
        let image = NSImage(resource: resource)
        if image.size.width > 0 && image.size.height > 0 {
            self.init(nsImage: image)
        } else {
            self.init(systemName: "photo")
        }
    }
}

// MARK: - ForEach.create Extension-Mangled ABI Alias

extension ForEach {
    @_silgen_name("$s7SwiftUI7ForEachVAAE6create_2id7contentACyxq_q0_Gx_s7KeyPathCy7ElementQzq_Gq0_AKctFZ")
    public static func _abi_create(
        _ data: Data,
        id: KeyPath<Data.Element, ID>,
        @ViewBuilder content: @escaping (Data.Element) -> Content
    ) -> ForEach<Data, ID, Content> {
        ForEach(_data: data, id: id, content: content)
    }
}
