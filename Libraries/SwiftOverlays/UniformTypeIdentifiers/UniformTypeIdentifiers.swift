// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin UniformTypeIdentifiers Swift overlay for EdenOS (arm64 + x86_64).

@_exported import UniformTypeIdentifiers
import Foundation

public struct UTTagClass: RawRepresentable, Equatable, Hashable, Codable,
  CustomStringConvertible, CustomDebugStringConvertible, Sendable
{
  public let rawValue: String

  public init(rawValue: String) {
    self.rawValue = rawValue
  }

  public static var filenameExtension: UTTagClass {
    return UTTagClass(rawValue: __UTTagClassFilenameExtension)
  }

  public static var mimeType: UTTagClass {
    return UTTagClass(rawValue: __UTTagClassMIMEType)
  }

  public var description: String { return rawValue }
  public var debugDescription: String { return "UTTagClass(\(rawValue))" }
}

public struct UTType: Sendable {
  internal let _reference: UTTypeReference

  internal init(_reference: UTTypeReference) {
    self._reference = _reference
  }
}

extension UTType {
  public init?(_ identifier: String) {
    guard let ref = UTTypeReference(identifier) else { return nil }
    self._reference = ref
  }

  public init?(filenameExtension: String, conformingTo supertype: UTType = .data) {
    guard let ref = UTTypeReference(filenameExtension: filenameExtension, conformingTo: supertype) else {
      return nil
    }
    self._reference = ref
  }

  public init?(mimeType: String, conformingTo supertype: UTType = .data) {
    guard let ref = UTTypeReference(mimeType: mimeType, conformingTo: supertype) else {
      return nil
    }
    self._reference = ref
  }

  public init?(tag: String, tagClass: UTTagClass, conformingTo supertype: UTType?) {
    guard let ref = UTTypeReference(tag: tag, tagClass: tagClass.rawValue, conformingTo: supertype) else {
      return nil
    }
    self._reference = ref
  }

  public init(exportedAs identifier: String, conformingTo parentType: UTType? = nil) {
    if let parent = parentType {
      self._reference = UTTypeReference(exportedAs: identifier, conformingTo: parent)
    } else {
      self._reference = UTTypeReference(exportedAs: identifier)
    }
  }

  public init(importedAs identifier: String, conformingTo parentType: UTType? = nil) {
    if let parent = parentType {
      self._reference = UTTypeReference(importedAs: identifier, conformingTo: parent)
    } else {
      self._reference = UTTypeReference(importedAs: identifier)
    }
  }

  public static func types(
    tag: String,
    tagClass: UTTagClass,
    conformingTo supertype: UTType?
  ) -> [UTType] {
    return UTTypeReference.types(
      tag: tag,
      tagClass: tagClass.rawValue,
      conformingTo: supertype
    )
  }

  public var identifier: String { return _reference.identifier }
  public var preferredFilenameExtension: String? { return _reference.preferredFilenameExtension }
  public var preferredMIMEType: String? { return _reference.preferredMIMEType }
  public var localizedDescription: String? { return _reference.localizedDescription }
  public var version: Int? { return _reference.version?.intValue }
  public var referenceURL: URL? { return _reference.referenceURL }
  public var isDynamic: Bool { return _reference.isDynamic }
  public var isDeclared: Bool { return _reference.isDeclared }
  public var isPublic: Bool { return _reference.isPublic }

  public func conforms(to type: UTType) -> Bool {
    return _reference.conforms(to: type)
  }

  public func isSupertype(of type: UTType) -> Bool {
    return _reference.isSupertype(of: type)
  }

  public func isSubtype(of type: UTType) -> Bool {
    return _reference.isSubtype(of: type)
  }

  public var supertypes: Set<UTType> {
    var result = Set<UTType>()
    if let nsSet = (_reference as NSObject).value(forKey: "supertypes") as? NSSet {
      let arr = nsSet.allObjects as NSArray
      for i in 0..<arr.count {
        if let ref = arr.object(at: i) as? UTTypeReference {
          result.insert(UTType(_reference: ref))
        }
      }
    }
    return result
  }

  public var tags: [UTTagClass: [String]] {
    var result: [UTTagClass: [String]] = [:]
    if let nsDict = (_reference as NSObject).value(forKey: "tags") as? NSDictionary {
      let keys = nsDict.allKeys as NSArray
      for i in 0..<keys.count {
        let keyObj = keys.object(at: i)
        if let keyStr = keyObj as? NSString,
          let arr = nsDict.object(forKey: keyObj) as? NSArray
        {
          var vals: [String] = []
          vals.reserveCapacity(arr.count)
          for j in 0..<arr.count {
            if let s = arr.object(at: j) as? NSString {
              vals.append(s as String)
            }
          }
          result[UTTagClass(rawValue: keyStr as String)] = vals
        }
      }
    }
    return result
  }
}

extension UTType: Equatable, Hashable {
  public static func == (lhs: UTType, rhs: UTType) -> Bool {
    return lhs._reference.isEqual(rhs._reference)
  }

  public var hashValue: Int {
    return _reference.hash
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(_reference.hash)
  }
}

extension UTType: CustomStringConvertible, CustomDebugStringConvertible {
  public var description: String { return _reference.description }
  public var debugDescription: String { return _reference.debugDescription }
}

extension UTType: Codable {
  private enum CodingKeys: String, CodingKey {
    case identifier
  }

  public init(from decoder: Decoder) throws {
    let container = try decoder.container(keyedBy: CodingKeys.self)
    let id = try container.decode(String.self, forKey: .identifier)
    guard let ref = UTTypeReference(id) else {
      throw DecodingError.dataCorruptedError(
        forKey: .identifier,
        in: container,
        debugDescription: "Unknown UTType identifier: \(id)"
      )
    }
    self._reference = ref
  }

  public func encode(to encoder: Encoder) throws {
    var container = encoder.container(keyedBy: CodingKeys.self)
    try container.encode(identifier, forKey: .identifier)
  }
}

extension UTType: _ObjectiveCBridgeable {
  public typealias _ObjectiveCType = UTTypeReference

  public func _bridgeToObjectiveC() -> UTTypeReference {
    return _reference
  }

  public static func _forceBridgeFromObjectiveC(_ source: UTTypeReference, result: inout UTType?) {
    result = UTType(_reference: source)
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ source: UTTypeReference,
    result: inout UTType?
  ) -> Bool {
    result = UTType(_reference: source)
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: UTTypeReference?) -> UTType {
    if let src = source {
      return UTType(_reference: src)
    }
    return .item
  }
}

// Standard UTType static constants (matching EdenOS UTCoreTypes.h)
extension UTType {
  public static var item: UTType { UTType(_reference: __UTTypeItem) }
  public static var content: UTType { UTType(_reference: __UTTypeContent) }
  public static var compositeContent: UTType { UTType(_reference: __UTTypeCompositeContent) }
  public static var diskImage: UTType { UTType(_reference: __UTTypeDiskImage) }
  public static var data: UTType { UTType(_reference: __UTTypeData) }
  public static var directory: UTType { UTType(_reference: __UTTypeDirectory) }
  public static var resolvable: UTType { UTType(_reference: __UTTypeResolvable) }
  public static var symbolicLink: UTType { UTType(_reference: __UTTypeSymbolicLink) }
  public static var executable: UTType { UTType(_reference: __UTTypeExecutable) }
  public static var mountPoint: UTType { UTType(_reference: __UTTypeMountPoint) }
  public static var aliasFile: UTType { UTType(_reference: __UTTypeAliasFile) }
  public static var urlBookmarkData: UTType { UTType(_reference: __UTTypeURLBookmarkData) }
  public static var url: UTType { UTType(_reference: __UTTypeURL) }
  public static var fileURL: UTType { UTType(_reference: __UTTypeFileURL) }
  public static var text: UTType { UTType(_reference: __UTTypeText) }
  public static var plainText: UTType { UTType(_reference: __UTTypePlainText) }
  public static var utf8PlainText: UTType { UTType(_reference: __UTTypeUTF8PlainText) }
  public static var utf16ExternalPlainText: UTType { UTType(_reference: __UTTypeUTF16ExternalPlainText) }
  public static var utf16PlainText: UTType { UTType(_reference: __UTTypeUTF16PlainText) }
  public static var delimitedText: UTType { UTType(_reference: __UTTypeDelimitedText) }
  public static var commaSeparatedText: UTType { UTType(_reference: __UTTypeCommaSeparatedText) }
  public static var tabSeparatedText: UTType { UTType(_reference: __UTTypeTabSeparatedText) }
  public static var utf8TabSeparatedText: UTType { UTType(_reference: __UTTypeUTF8TabSeparatedText) }
  public static var rtf: UTType { UTType(_reference: __UTTypeRTF) }
  public static var html: UTType { UTType(_reference: __UTTypeHTML) }
  public static var xml: UTType { UTType(_reference: __UTTypeXML) }
  public static var yaml: UTType { UTType(_reference: __UTTypeYAML) }
  public static var css: UTType { UTType(_reference: __UTTypeCSS) }
  public static var sourceCode: UTType { UTType(_reference: __UTTypeSourceCode) }
  public static var assemblyLanguageSource: UTType { UTType(_reference: __UTTypeAssemblyLanguageSource) }
  public static var cSource: UTType { UTType(_reference: __UTTypeCSource) }
  public static var objectiveCSource: UTType { UTType(_reference: __UTTypeObjectiveCSource) }
  public static var swiftSource: UTType { UTType(_reference: __UTTypeSwiftSource) }
  public static var cPlusPlusSource: UTType { UTType(_reference: __UTTypeCPlusPlusSource) }
  public static var objectiveCPlusPlusSource: UTType { UTType(_reference: __UTTypeObjectiveCPlusPlusSource) }
  public static var cHeader: UTType { UTType(_reference: __UTTypeCHeader) }
  public static var cPlusPlusHeader: UTType { UTType(_reference: __UTTypeCPlusPlusHeader) }
  public static var script: UTType { UTType(_reference: __UTTypeScript) }
  public static var appleScript: UTType { UTType(_reference: __UTTypeAppleScript) }
  public static var osaScript: UTType { UTType(_reference: __UTTypeOSAScript) }
  public static var osaScriptBundle: UTType { UTType(_reference: __UTTypeOSAScriptBundle) }
  public static var javaScript: UTType { UTType(_reference: __UTTypeJavaScript) }
  public static var shellScript: UTType { UTType(_reference: __UTTypeShellScript) }
  public static var perlScript: UTType { UTType(_reference: __UTTypePerlScript) }
  public static var pythonScript: UTType { UTType(_reference: __UTTypePythonScript) }
  public static var rubyScript: UTType { UTType(_reference: __UTTypeRubyScript) }
  public static var phpScript: UTType { UTType(_reference: __UTTypePHPScript) }
  public static var makefile: UTType { UTType(_reference: __UTTypeMakefile) }
  public static var json: UTType { UTType(_reference: __UTTypeJSON) }
  public static var propertyList: UTType { UTType(_reference: __UTTypePropertyList) }
  public static var xmlPropertyList: UTType { UTType(_reference: __UTTypeXMLPropertyList) }
  public static var binaryPropertyList: UTType { UTType(_reference: __UTTypeBinaryPropertyList) }
  public static var pdf: UTType { UTType(_reference: __UTTypePDF) }
  public static var rtfd: UTType { UTType(_reference: __UTTypeRTFD) }
  public static var flatRTFD: UTType { UTType(_reference: __UTTypeFlatRTFD) }
  public static var webArchive: UTType { UTType(_reference: __UTTypeWebArchive) }
  public static var image: UTType { UTType(_reference: __UTTypeImage) }
  public static var jpeg: UTType { UTType(_reference: __UTTypeJPEG) }
  public static var tiff: UTType { UTType(_reference: __UTTypeTIFF) }
  public static var gif: UTType { UTType(_reference: __UTTypeGIF) }
  public static var png: UTType { UTType(_reference: __UTTypePNG) }
  public static var icns: UTType { UTType(_reference: __UTTypeICNS) }
  public static var bmp: UTType { UTType(_reference: __UTTypeBMP) }
  public static var ico: UTType { UTType(_reference: __UTTypeICO) }
  public static var rawImage: UTType { UTType(_reference: __UTTypeRAWImage) }
  public static var svg: UTType { UTType(_reference: __UTTypeSVG) }
  public static var livePhoto: UTType { UTType(_reference: __UTTypeLivePhoto) }
  public static var heif: UTType { UTType(_reference: __UTTypeHEIF) }
  public static var heic: UTType { UTType(_reference: __UTTypeHEIC) }
  public static var heics: UTType { UTType(_reference: __UTTypeHEICS) }
  public static var webP: UTType { UTType(_reference: __UTTypeWebP) }
  public static var exr: UTType { UTType(_reference: __UTTypeEXR) }
  public static var dng: UTType { UTType(_reference: __UTTypeDNG) }
  @available(macOS 15.2, *)
  public static var jpegXL: UTType { UTType(_reference: __UTTypeJPEGXL) }
  public static var threeDContent: UTType { UTType(_reference: __UTType3DContent) }
  public static var usd: UTType { UTType(_reference: __UTTypeUSD) }
  public static var usdz: UTType { UTType(_reference: __UTTypeUSDZ) }
  public static var realityFile: UTType { UTType(_reference: __UTTypeRealityFile) }
  public static var sceneKitScene: UTType { UTType(_reference: __UTTypeSceneKitScene) }
  public static var arReferenceObject: UTType { UTType(_reference: __UTTypeARReferenceObject) }
  public static var audiovisualContent: UTType { UTType(_reference: __UTTypeAudiovisualContent) }
  public static var movie: UTType { UTType(_reference: __UTTypeMovie) }
  public static var video: UTType { UTType(_reference: __UTTypeVideo) }
  public static var audio: UTType { UTType(_reference: __UTTypeAudio) }
  public static var quickTimeMovie: UTType { UTType(_reference: __UTTypeQuickTimeMovie) }
  public static var mpeg: UTType { UTType(_reference: __UTTypeMPEG) }
  public static var mpeg2Video: UTType { UTType(_reference: __UTTypeMPEG2Video) }
  public static var mpeg2TransportStream: UTType { UTType(_reference: __UTTypeMPEG2TransportStream) }
  public static var mp3: UTType { UTType(_reference: __UTTypeMP3) }
  public static var mpeg4Movie: UTType { UTType(_reference: __UTTypeMPEG4Movie) }
  public static var mpeg4Audio: UTType { UTType(_reference: __UTTypeMPEG4Audio) }
  public static var appleProtectedMPEG4Audio: UTType { UTType(_reference: __UTTypeAppleProtectedMPEG4Audio) }
  public static var appleProtectedMPEG4Video: UTType { UTType(_reference: __UTTypeAppleProtectedMPEG4Video) }
  public static var avi: UTType { UTType(_reference: __UTTypeAVI) }
  public static var aiff: UTType { UTType(_reference: __UTTypeAIFF) }
  public static var wav: UTType { UTType(_reference: __UTTypeWAV) }
  public static var midi: UTType { UTType(_reference: __UTTypeMIDI) }
  public static var playlist: UTType { UTType(_reference: __UTTypePlaylist) }
  public static var m3uPlaylist: UTType { UTType(_reference: __UTTypeM3UPlaylist) }
  public static var folder: UTType { UTType(_reference: __UTTypeFolder) }
  public static var volume: UTType { UTType(_reference: __UTTypeVolume) }
  public static var package: UTType { UTType(_reference: __UTTypePackage) }
  public static var bundle: UTType { UTType(_reference: __UTTypeBundle) }
  public static var pluginBundle: UTType { UTType(_reference: __UTTypePluginBundle) }
  public static var spotlightImporter: UTType { UTType(_reference: __UTTypeSpotlightImporter) }
  public static var quickLookGenerator: UTType { UTType(_reference: __UTTypeQuickLookGenerator) }
  public static var xpcService: UTType { UTType(_reference: __UTTypeXPCService) }
  public static var framework: UTType { UTType(_reference: __UTTypeFramework) }
  public static var application: UTType { UTType(_reference: __UTTypeApplication) }
  public static var applicationBundle: UTType { UTType(_reference: __UTTypeApplicationBundle) }
  public static var applicationExtension: UTType { UTType(_reference: __UTTypeApplicationExtension) }
  public static var unixExecutable: UTType { UTType(_reference: __UTTypeUnixExecutable) }
  public static var exe: UTType { UTType(_reference: __UTTypeEXE) }
  public static var systemPreferencesPane: UTType { UTType(_reference: __UTTypeSystemPreferencesPane) }
  public static var archive: UTType { UTType(_reference: __UTTypeArchive) }
  public static var gzip: UTType { UTType(_reference: __UTTypeGZIP) }
  public static var bz2: UTType { UTType(_reference: __UTTypeBZ2) }
  public static var zip: UTType { UTType(_reference: __UTTypeZIP) }
  public static var appleArchive: UTType { UTType(_reference: __UTTypeAppleArchive) }
  public static var tarArchive: UTType { UTType(_reference: __UTTypeTarArchive) }
  public static var spreadsheet: UTType { UTType(_reference: __UTTypeSpreadsheet) }
  public static var presentation: UTType { UTType(_reference: __UTTypePresentation) }
  public static var database: UTType { UTType(_reference: __UTTypeDatabase) }
  public static var message: UTType { UTType(_reference: __UTTypeMessage) }
  public static var contact: UTType { UTType(_reference: __UTTypeContact) }
  public static var vCard: UTType { UTType(_reference: __UTTypeVCard) }
  public static var toDoItem: UTType { UTType(_reference: __UTTypeToDoItem) }
  public static var calendarEvent: UTType { UTType(_reference: __UTTypeCalendarEvent) }
  public static var emailMessage: UTType { UTType(_reference: __UTTypeEmailMessage) }
  public static var internetLocation: UTType { UTType(_reference: __UTTypeInternetLocation) }
  public static var internetShortcut: UTType { UTType(_reference: __UTTypeInternetShortcut) }
  public static var font: UTType { UTType(_reference: __UTTypeFont) }
  public static var bookmark: UTType { UTType(_reference: __UTTypeBookmark) }
  public static var pkcs12: UTType { UTType(_reference: __UTTypePKCS12) }
  public static var x509Certificate: UTType { UTType(_reference: __UTTypeX509Certificate) }
  public static var epub: UTType { UTType(_reference: __UTTypeEPUB) }
  public static var log: UTType { UTType(_reference: __UTTypeLog) }
  public static var ahap: UTType { UTType(_reference: __UTTypeAHAP) }
  public static var geoJSON: UTType { UTType(_reference: __UTTypeGeoJSON) }
  public static var linkPresentationMetadata: UTType { UTType(_reference: __UTTypeLinkPresentationMetadata) }
}

extension URL {
  public func appendingPathComponent(_ partialName: String, conformingTo contentType: UTType) -> URL {
    let base = self.appendingPathComponent(partialName)
    if let ext = contentType.preferredFilenameExtension, !ext.isEmpty {
      return base.appendingPathExtension(ext)
    }
    return base
  }

  public mutating func appendPathComponent(_ partialName: String, conformingTo contentType: UTType) {
    self = self.appendingPathComponent(partialName, conformingTo: contentType)
  }

  public func appendingPathExtension(for contentType: UTType) -> URL {
    if let ext = contentType.preferredFilenameExtension, !ext.isEmpty {
      return self.appendingPathExtension(ext)
    }
    return self
  }

  public mutating func appendPathExtension(for contentType: UTType) {
    self = self.appendingPathExtension(for: contentType)
  }
}

extension URLResourceValues {
  public var contentType: UTType? {
    return nil
  }
}
