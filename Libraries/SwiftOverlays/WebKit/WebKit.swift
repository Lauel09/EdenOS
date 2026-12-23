// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift overlay for WebKit on EdenOS.
// Re-exports WebKit.framework and provides Swift concurrency and Result-based
// JavaScript evaluation overlays on WKWebView matching the macOS Darwin ABI.

@_exported import WebKit

@available(macOS 11.0, *)
extension WKWebView {
    @preconcurrency @MainActor
    public func evaluateJavaScript(
        _ javaScript: String,
        in frame: WKFrameInfo? = nil,
        in contentWorld: WKContentWorld,
        completionHandler: (@MainActor @Sendable (Result<Any, any Error>) -> Void)? = nil
    ) {
        self.__evaluateJavaScript(
            javaScript,
            inFrame: frame,
            in: contentWorld,
            completionHandler: { result, error in
                guard let completionHandler = completionHandler else {
                    return
                }
                if let error = error {
                    completionHandler(.failure(error))
                } else if let result = result {
                    completionHandler(.success(result))
                } else {
                    completionHandler(.success(() as Any))
                }
            }
        )
    }

    @preconcurrency @MainActor
    public func callAsyncJavaScript(
        _ functionBody: String,
        arguments: [String: Any] = [:],
        in frame: WKFrameInfo? = nil,
        in contentWorld: WKContentWorld,
        completionHandler: (@MainActor @Sendable (Result<Any, any Error>) -> Void)? = nil
    ) {
        let objcArgs: [String: Any]? = arguments.isEmpty ? nil : arguments
        self.__callAsyncJavaScript(
            functionBody,
            arguments: objcArgs,
            inFrame: frame,
            in: contentWorld,
            completionHandler: { result, error in
                guard let completionHandler = completionHandler else {
                    return
                }
                if let error = error {
                    completionHandler(.failure(error))
                } else if let result = result {
                    completionHandler(.success(result))
                } else {
                    completionHandler(.success(() as Any))
                }
            }
        )
    }
}

@available(macOS 12.0, *)
extension WKWebView {
    @MainActor @preconcurrency
    public func evaluateJavaScript(
        _ javaScript: String,
        in frame: WKFrameInfo? = nil,
        contentWorld: WKContentWorld
    ) async throws -> Any? {
        try await withCheckedThrowingContinuation { continuation in
            self.__evaluateJavaScript(
                javaScript,
                inFrame: frame,
                in: contentWorld,
                completionHandler: { result, error in
                    if let error = error {
                        continuation.resume(throwing: error)
                    } else {
                        continuation.resume(returning: result)
                    }
                }
            )
        }
    }

    @MainActor @preconcurrency
    public func callAsyncJavaScript(
        _ functionBody: String,
        arguments: [String: Any] = [:],
        in frame: WKFrameInfo? = nil,
        contentWorld: WKContentWorld
    ) async throws -> Any? {
        let objcArgs: [String: Any]? = arguments.isEmpty ? nil : arguments
        return try await withCheckedThrowingContinuation { continuation in
            self.__callAsyncJavaScript(
                functionBody,
                arguments: objcArgs,
                inFrame: frame,
                in: contentWorld,
                completionHandler: { result, error in
                    if let error = error {
                        continuation.resume(throwing: error)
                    } else {
                        continuation.resume(returning: result)
                    }
                }
            )
        }
    }
}
