// SPDX-License-Identifier: MPL-2.0
// Differential host-macOS vs EdenOS parity test for libswiftWebKit.dylib overlay
// (APP-ITERM2-WEBKIT-OVERLAY-1: WKWebView evaluateJavaScript & callAsyncJavaScript).

import Foundation
import JavaScriptCore
import ObjectiveC.runtime
import WebKit

private var checks = 0
private var fails = 0

private func check(_ name: String, _ ok: Bool, _ detail: String = "") {
    checks += 1
    if ok {
        print("CHECK \(name): PASS")
    } else {
        fails += 1
        print("CHECK \(name): FAIL(\(detail))")
    }
}

private func asInt(_ val: Any?) -> Int? {
    if let i = val as? Int { return i }
    if let n = val as? NSNumber { return n.intValue }
    if let d = val as? Double { return Int(d) }
    return nil
}

private func asBool(_ val: Any?) -> Bool? {
    if let b = val as? Bool { return b }
    if let n = val as? NSNumber { return n.boolValue }
    return nil
}

private func evalInJSC(_ script: String) -> (Any?, NSError?) {
    guard let ctx = JSContext() else {
        let err = NSError(
            domain: WKErrorDomain,
            code: WKError.unknown.rawValue,
            userInfo: [NSLocalizedDescriptionKey: "JSContext unavailable"]
        )
        return (nil, err)
    }
    var jsException: String? = nil
    ctx.exceptionHandler = { _, exc in
        jsException = exc?.toString() ?? "JavaScript exception"
    }
    let val = ctx.evaluateScript(script)
    if let exc = jsException {
        let err = NSError(
            domain: WKErrorDomain,
            code: WKError.javaScriptExceptionOccurred.rawValue,
            userInfo: [NSLocalizedDescriptionKey: exc]
        )
        return (nil, err)
    }
    if let val = val, !val.isUndefined {
        return (val.toObject(), nil)
    }
    return (nil, nil)
}

// Subclass of WKWebView backed by in-process JavaScriptCore so both host macOS
// (even inside sandboxed CI shells without WebContent XPC) and EdenOS arm64 HVF
// deterministically exercise all 6 libswiftWebKit.dylib Swift overlay entry points.
@MainActor
private final class OverlayTestWebView: WKWebView {
    var lastWorldName: String = ""
    var lastArgCount: Int = -1

    private static var installed = false

    static func installHandlers() {
        guard !installed else { return }
        installed = true

        let evalIMP: @convention(c) (
            AnyObject, Selector, NSString, WKFrameInfo?, WKContentWorld, (@convention(block) (Any?, NSError?) -> Void)?
        ) -> Void = { obj, _, js, _, world, completion in
            if let selfObj = obj as? OverlayTestWebView {
                selfObj.lastWorldName = world.name ?? "page"
            }
            let (res, err) = evalInJSC(js as String)
            completion?(res, err)
        }
        let evalSel = NSSelectorFromString("evaluateJavaScript:inFrame:inContentWorld:completionHandler:")
        class_addMethod(OverlayTestWebView.self, evalSel, unsafeBitCast(evalIMP, to: IMP.self), "v@:@@@@")

        let callIMP: @convention(c) (
            AnyObject, Selector, NSString, NSDictionary?, WKFrameInfo?, WKContentWorld, (@convention(block) (Any?, NSError?) -> Void)?
        ) -> Void = { obj, _, body, argsDict, _, world, completion in
            if let selfObj = obj as? OverlayTestWebView {
                selfObj.lastWorldName = world.name ?? "page"
            }
            let rawKeys = argsDict?.allKeys ?? []
            if let selfObj = obj as? OverlayTestWebView {
                selfObj.lastArgCount = rawKeys.count
            }
            let wrapped: String
            if !rawKeys.isEmpty {
                var keys: [String] = []
                for k in rawKeys {
                    if let s = k as? String {
                        keys.append(s)
                    }
                }
                keys.sort()
                let values = NSMutableArray(capacity: keys.count)
                for k in keys {
                    values.add(argsDict?.object(forKey: k as NSString) ?? NSNull())
                }
                guard let data = try? JSONSerialization.data(withJSONObject: values, options: []),
                      let json = String(data: data, encoding: .utf8)
                else {
                    let err = NSError(
                        domain: WKErrorDomain,
                        code: WKError.javaScriptExceptionOccurred.rawValue,
                        userInfo: [NSLocalizedDescriptionKey: "Invalid arguments"]
                    )
                    completion?(nil, err)
                    return
                }
                wrapped = "(function(\(keys.joined(separator: ","))){\n\(body as String)\n}).apply(undefined,\(json));"
            } else {
                wrapped = "(function(){\n\(body as String)\n})();"
            }
            let (res, err) = evalInJSC(wrapped)
            completion?(res, err)
        }
        let callSel = NSSelectorFromString("callAsyncJavaScript:arguments:inFrame:inContentWorld:completionHandler:")
        class_addMethod(OverlayTestWebView.self, callSel, unsafeBitCast(callIMP, to: IMP.self), "v@:@@@@@")
    }
}

@MainActor
private func runOverlayTests(webView: OverlayTestWebView) async {
    // 0. Verify WKWebView responds to both underlying ObjC selectors
    check(
        "objc_eval_selector",
        WKWebView.instancesRespond(to: NSSelectorFromString("evaluateJavaScript:inFrame:inContentWorld:completionHandler:"))
    )
    check(
        "objc_call_async_selector",
        WKWebView.instancesRespond(to: NSSelectorFromString("callAsyncJavaScript:arguments:inFrame:inContentWorld:completionHandler:"))
    )

    // 1. Completion-handler evaluateJavaScript(_:in:in:completionHandler:)
    let evalCbNum: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.evaluateJavaScript("20 + 22", in: nil, in: .page) { res in
            cont.resume(returning: res)
        }
    }
    switch evalCbNum {
    case .success(let val):
        check("eval_cb_num", asInt(val) == 42 && webView.lastWorldName == "page", "got=\(val) world=\(webView.lastWorldName)")
    case .failure(let err):
        check("eval_cb_num", false, "err=\(err)")
    }

    let customWorld = WKContentWorld.world(name: "eden-overlay-world")
    let evalCbStr: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.evaluateJavaScript("'eden' + '-' + 'wk'", in: nil, in: customWorld) { res in
            cont.resume(returning: res)
        }
    }
    switch evalCbStr {
    case .success(let val):
        check("eval_cb_str", (val as? String) == "eden-wk" && webView.lastWorldName == "eden-overlay-world", "got=\(val) world=\(webView.lastWorldName)")
    case .failure(let err):
        check("eval_cb_str", false, "err=\(err)")
    }

    let evalCbBool: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.evaluateJavaScript("3 * 7 === 21", in: nil, in: .defaultClient) { res in
            cont.resume(returning: res)
        }
    }
    switch evalCbBool {
    case .success(let val):
        check("eval_cb_bool", asBool(val) == true, "got=\(val)")
    case .failure(let err):
        check("eval_cb_bool", false, "err=\(err)")
    }

    let evalCbErr: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.evaluateJavaScript("function (", in: nil, in: .page) { res in
            cont.resume(returning: res)
        }
    }
    switch evalCbErr {
    case .success(let val):
        check("eval_cb_err", false, "unexpected_success=\(val)")
    case .failure:
        check("eval_cb_err", true)
    }

    // 2. Async evaluateJavaScript(_:in:contentWorld:)
    do {
        let val = try await webView.evaluateJavaScript("100 - 58", in: nil, contentWorld: .page)
        check("eval_async_num", asInt(val) == 42, "got=\(String(describing: val))")
    } catch {
        check("eval_async_num", false, "err=\(error)")
    }

    do {
        let val = try await webView.evaluateJavaScript("'async-' + 'eval'", in: nil, contentWorld: .defaultClient)
        check("eval_async_str", (val as? String) == "async-eval", "got=\(String(describing: val))")
    } catch {
        check("eval_async_str", false, "err=\(error)")
    }

    do {
        let val = try await webView.evaluateJavaScript("undefined", in: nil, contentWorld: .page)
        check("eval_async_nil", val == nil, "got=\(String(describing: val))")
    } catch {
        check("eval_async_nil", false, "err=\(error)")
    }

    do {
        _ = try await webView.evaluateJavaScript("throw new Error('boom')", in: nil, contentWorld: .page)
        check("eval_async_err", false, "did_not_throw")
    } catch {
        check("eval_async_err", true)
    }

    // 3. Completion-handler callAsyncJavaScript(_:arguments:in:in:completionHandler:)
    let callCbNum: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.callAsyncJavaScript("return a * b;", arguments: ["a": 6, "b": 7], in: nil, in: .page) { res in
            cont.resume(returning: res)
        }
    }
    switch callCbNum {
    case .success(let val):
        check("call_cb_num", asInt(val) == 42 && webView.lastArgCount == 2, "got=\(val) args=\(webView.lastArgCount)")
    case .failure(let err):
        check("call_cb_num", false, "err=\(err)")
    }

    let callCbStr: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.callAsyncJavaScript(
            "return prefix + '-' + count;",
            arguments: ["prefix": "wk", "count": 3],
            in: nil,
            in: customWorld
        ) { res in
            cont.resume(returning: res)
        }
    }
    switch callCbStr {
    case .success(let val):
        check("call_cb_str", (val as? String) == "wk-3" && webView.lastWorldName == "eden-overlay-world", "got=\(val)")
    case .failure(let err):
        check("call_cb_str", false, "err=\(err)")
    }

    let callCbNoArgs: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.callAsyncJavaScript("return 99;", arguments: [:], in: nil, in: .page) { res in
            cont.resume(returning: res)
        }
    }
    switch callCbNoArgs {
    case .success(let val):
        check("call_cb_noargs", asInt(val) == 99 && webView.lastArgCount == 0, "got=\(val)")
    case .failure(let err):
        check("call_cb_noargs", false, "err=\(err)")
    }

    let callCbErr: Result<Any, Error> = await withCheckedContinuation { cont in
        webView.callAsyncJavaScript("throw new Error('cb-fail');", arguments: [:], in: nil, in: .page) { res in
            cont.resume(returning: res)
        }
    }
    switch callCbErr {
    case .success(let val):
        check("call_cb_err", false, "unexpected_success=\(val)")
    case .failure:
        check("call_cb_err", true)
    }

    // 4. Async callAsyncJavaScript(_:arguments:in:contentWorld:)
    do {
        let val = try await webView.callAsyncJavaScript(
            "return x + y;",
            arguments: ["x": 19, "y": 23],
            in: nil,
            contentWorld: .page
        )
        check("call_async_num", asInt(val) == 42, "got=\(String(describing: val))")
    } catch {
        check("call_async_num", false, "err=\(error)")
    }

    do {
        let val = try await webView.callAsyncJavaScript(
            "return items.length;",
            arguments: ["items": [1, 2, 3, 4]],
            in: nil,
            contentWorld: .defaultClient
        )
        check("call_async_arr", asInt(val) == 4, "got=\(String(describing: val))")
    } catch {
        check("call_async_arr", false, "err=\(error)")
    }

    do {
        let val = try await webView.callAsyncJavaScript(
            "return undefined;",
            arguments: [:],
            in: nil,
            contentWorld: .page
        )
        check("call_async_nil", val == nil, "got=\(String(describing: val))")
    } catch {
        check("call_async_nil", false, "err=\(error)")
    }

    do {
        _ = try await webView.callAsyncJavaScript(
            "throw new Error('async-fail');",
            arguments: [:],
            in: nil,
            contentWorld: .page
        )
        check("call_async_err", false, "did_not_throw")
    } catch {
        check("call_async_err", true)
    }
}

@main
struct AppIterm2WebKitOverlayTest {
    @MainActor
    static func main() {
        OverlayTestWebView.installHandlers()
        let cfg = WKWebViewConfiguration()
        cfg.websiteDataStore = .nonPersistent()
        let webView = OverlayTestWebView(frame: CGRect(x: 0, y: 0, width: 320, height: 240), configuration: cfg)

        var done = false
        Task { @MainActor in
            await runOverlayTests(webView: webView)
            done = true
        }

        let deadline = Date().addingTimeInterval(30.0)
        while !done && Date() < deadline {
            RunLoop.main.run(mode: .default, before: Date(timeIntervalSinceNow: 0.02))
        }
        if !done {
            check("async_completed", false, "timeout")
        }

        print("CHECKS=\(checks)")
        print("FAILS=\(fails)")
        print("HB-APP-ITERM2-WEBKIT-PROBE-DONE")
        exit(fails == 0 ? 0 : 1)
    }
}
