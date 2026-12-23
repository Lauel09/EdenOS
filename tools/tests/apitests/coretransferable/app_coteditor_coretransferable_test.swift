// SPDX-License-Identifier: MPL-2.0
// app_coteditor_coretransferable_test.swift — macOS-clean differential
// parity probe for CoreTransferable.framework
// (APP-COTEDITOR-CORETRANSFERABLE-1).

import Combine
import CoreTransferable
import Darwin
import Foundation
import UniformTypeIdentifiers

private var totalChecks = 0
private var totalFails = 0

private func check(_ key: String, _ ok: Bool, _ detail: String) {
    totalChecks += 1
    if ok {
        print("CHECK \(key): PASS \(detail)")
    } else {
        totalFails += 1
        print("CHECK \(key): FAIL \(detail)")
    }
}

private func isTransferableAndSendable<T: Transferable>(_ type: T.Type) -> Bool {
    let rep = T.transferRepresentation
    let sendable: any Sendable = rep
    _ = sendable
    return true
}

private struct ProbeJSONEncoder: TopLevelEncoder, @unchecked Sendable {
    private let inner = JSONEncoder()
    func encode<T: Encodable>(_ value: T) throws -> Data {
        try inner.encode(value)
    }
}

private struct ProbeJSONDecoder: TopLevelDecoder, @unchecked Sendable {
    private let inner = JSONDecoder()
    func decode<T: Decodable>(_ type: T.Type, from data: Data) throws -> T {
        try inner.decode(type, from: data)
    }
}

private struct PlainTextFileDoc: Transferable {
    let title: String
    let url: URL

    static var transferRepresentation: some TransferRepresentation {
        FileRepresentation(
            exportedContentType: .plainText,
            shouldAllowToOpenInPlace: true
        ) { doc in
            SentTransferredFile(doc.url, allowAccessingOriginalFile: true)
        }
        .suggestedFileName { doc in
            "\(doc.title).txt"
        }
    }
}

private struct TextSnippetProxy: Transferable {
    let text: String

    static var transferRepresentation: some TransferRepresentation {
        ProxyRepresentation(exporting: \.text)
    }
}

private struct URLBookmarkProxy: Transferable {
    let url: URL

    static var transferRepresentation: some TransferRepresentation {
        ProxyRepresentation(exporting: \.url)
    }
}

private struct EditorThemePayload: Codable, Equatable, Transferable {
    let name: String
    let fontSize: Int

    static var transferRepresentation: some TransferRepresentation {
        CodableRepresentation(
            for: EditorThemePayload.self,
            contentType: .json,
            encoder: ProbeJSONEncoder(),
            decoder: ProbeJSONDecoder()
        )
    }
}

private struct CotEditorDocumentBundle: Codable, Transferable {
    let title: String
    let content: String
    let fileURL: URL

    static var transferRepresentation: some TransferRepresentation {
        CodableRepresentation(
            for: CotEditorDocumentBundle.self,
            contentType: .json,
            encoder: ProbeJSONEncoder(),
            decoder: ProbeJSONDecoder()
        )
        FileRepresentation(
            exportedContentType: .plainText,
            shouldAllowToOpenInPlace: false
        ) { doc in
            SentTransferredFile(doc.fileURL, allowAccessingOriginalFile: false)
        }
        .suggestedFileName { doc in
            "\(doc.title).txt"
        }
        ProxyRepresentation(exporting: \.content)
            .visibility(.ownProcess)
            .exportingCondition { !$0.content.isEmpty }
    }
}

@main
struct AppCoteditorCoreTransferableTest {
    static func main() {
        // 1. SentTransferredFile initialization & properties
        let sampleURL = URL(fileURLWithPath: "/tmp/coteditor-sample.txt")
        let sentOrig = SentTransferredFile(sampleURL, allowAccessingOriginalFile: true)
        let sentCopy = SentTransferredFile(sampleURL)
        let sentOk = (sentOrig.file.path == "/tmp/coteditor-sample.txt")
            && (sentOrig.allowAccessingOriginalFile == true)
            && (sentCopy.file.path == "/tmp/coteditor-sample.txt")
            && (sentCopy.allowAccessingOriginalFile == false)
        check("sent_transferred_file", sentOk, "orig=true default=false")

        // 2. TransferRepresentationVisibility constants & equality
        let visOk = (TransferRepresentationVisibility.all == .all)
            && (TransferRepresentationVisibility.ownProcess == .ownProcess)
            && (TransferRepresentationVisibility.group == .group)
            && (TransferRepresentationVisibility.all != .ownProcess)
            && (TransferRepresentationVisibility.group != .ownProcess)
        check("transfer_representation_visibility", visOk, "all_group_ownProcess=true")

        // 3. Standard conformances: String, Foundation.URL, Foundation.Data
        let stdOk = isTransferableAndSendable(String.self)
            && isTransferableAndSendable(URL.self)
            && isTransferableAndSendable(Data.self)
        check("standard_conformances", stdOk, "string_url_data=true")

        // 4. FileRepresentation + suggestedFileName closure modifier
        let fileRepOk = isTransferableAndSendable(PlainTextFileDoc.self)
        check("file_representation_suggested_filename", fileRepOk, "conforms=true")

        // 5. ProxyRepresentation exporting String & URL
        let proxyOk = isTransferableAndSendable(TextSnippetProxy.self)
            && isTransferableAndSendable(URLBookmarkProxy.self)
        check("proxy_representation", proxyOk, "string_url_proxy=true")

        // 6. CodableRepresentation + TransferRepresentationBuilder.buildExpression + default JSON init dlsym
        let codableRep = CodableRepresentation(
            for: EditorThemePayload.self,
            contentType: .json,
            encoder: ProbeJSONEncoder(),
            decoder: ProbeJSONDecoder()
        )
        let builtCodable = TransferRepresentationBuilder<EditorThemePayload>.buildExpression(codableRep)
        let _ = builtCodable
        let defaultJsonInitSym = dlsym(
            dlopen(nil, RTLD_NOW),
            "$s16CoreTransferable21CodableRepresentationV3for11contentTypeACyx10Foundation11JSONEncoderCAF11JSONDecoderCGxm_07UniformG11Identifiers6UTTypeVtcAHRs_AJRs0_rlufC"
        )
        let codableOk = isTransferableAndSendable(EditorThemePayload.self) && (defaultJsonInitSym != nil)
        check("codable_representation_builder", codableOk, "build_expr_and_json_init_sym=true")

        // 7. TupleTransferRepresentation multi-representation composition + modifiers
        let tupleOk = isTransferableAndSendable(CotEditorDocumentBundle.self)
        let namedStatic = FileRepresentation<PlainTextFileDoc>(
            exportedContentType: .plainText,
            shouldAllowToOpenInPlace: false
        ) { doc in
            SentTransferredFile(doc.url, allowAccessingOriginalFile: false)
        }.suggestedFileName("untitled.txt")
        let _: any TransferRepresentation = namedStatic
        check("tuple_transfer_representation", tupleOk, "multi_rep_tuple=true")

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-COTEDITOR-CORETRANSFERABLE-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
