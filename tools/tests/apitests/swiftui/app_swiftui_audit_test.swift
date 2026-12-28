// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// app_swiftui_audit_test.swift
// Framework audit test for RoundedBorderTextFieldStyle and property-wrapper
// projected-value writes (EnvironmentObject, NSApplicationDelegateAdaptor).

import Foundation
import CoreGraphics
import AppKit
import SwiftUI

private var checks = 0
private var failures = 0

private func check(_ name: String, _ ok: Bool, _ detail: String = "") {
    checks += 1
    if !ok {
        failures += 1
        print("FAIL: \(name)\(detail.isEmpty ? "" : " (\(detail))")")
    } else {
        print("PASS: \(name)\(detail.isEmpty ? "" : " (\(detail))")")
    }
}

#if EDENOS
private final class AuditObservable: ObservableObject {
    @Published var name = "first"
}

private final class AuditDelegate: NSObject, NSApplicationDelegate {
    var marker = 0
}
#endif

@main
struct SwiftUIAuditTest {
    static func main() {
        #if EDENOS
        // RoundedBorderTextFieldStyle adds padding + rounded border around the field.
        var fieldText = "Rounded"
        let binding = Binding<String>(get: { fieldText }, set: { fieldText = $0 })
        let label = _TextFieldStyleLabel { _ in
            .text(
                "Name",
                font: .body,
                color: .primary,
                alignment: .leading,
                lineLimit: nil,
                truncationMode: .tail,
                reservesSpace: false
            )
        }
        let styledField = TextField(text: binding, prompt: nil, axis: .horizontal) { label }
        let plainField = styledField.frame(width: 200)
        let roundedField = RoundedBorderTextFieldStyle()._body(configuration: styledField).frame(width: 200)
        let plainHost = NSHostingView(rootView: plainField)
        let roundedHost = NSHostingView(rootView: roundedField)
        let plainSize = plainHost.fittingSize
        let roundedSize = roundedHost.fittingSize
        check("rounded_textfield_insets", roundedSize.height > plainSize.height &&
              abs(roundedSize.width - plainSize.width) < 1,
              "rounded=\(roundedSize) plain=\(plainSize)")
        roundedHost.flushGraphNow()
        check("rounded_textfield_input_exists", roundedHost.textInputTextViews.count == 1 &&
              roundedHost.textInputTextViews[0].string == "Rounded",
              "\(roundedHost.textInputTextViews.count)")

        // EnvironmentObject projectedValue returns a dynamic-member Wrapper.
        let originalObject = AuditObservable()
        var wrapper = EnvironmentObject<AuditObservable>()
        let retained = Unmanaged.passRetained(originalObject).toOpaque()
        withUnsafeMutablePointer(to: &wrapper) { ptr in
            ptr.withMemoryRebound(to: UnsafeMutableRawPointer?.self, capacity: 2) { slots in
                slots[0] = retained
            }
        }
        let projected: EnvironmentObject<AuditObservable>.Wrapper = wrapper.projectedValue
        let nameBinding = projected.name
        check("environment_object_wrapped", wrapper.wrappedValue === originalObject &&
              nameBinding.wrappedValue == "first", nameBinding.wrappedValue)
        nameBinding.wrappedValue = "renamed"
        check("environment_object_projected_write", originalObject.name == "renamed" &&
              projected.name.wrappedValue == "renamed", originalObject.name)

        // NSApplicationDelegateAdaptor projectedValue writes replace the delegate box.
        let adaptor = NSApplicationDelegateAdaptor(AuditDelegate.self)
        let firstDelegate = adaptor.wrappedValue
        let secondDelegate = AuditDelegate()
        var delegateBinding = adaptor.projectedValue
        delegateBinding.wrappedValue = secondDelegate
        check("app_delegate_adaptor_projected_write",
              adaptor.wrappedValue === secondDelegate &&
              delegateBinding.wrappedValue === secondDelegate &&
              firstDelegate !== secondDelegate)
        #endif

        print("AUDIT TEST: \(checks - failures)/\(checks) passed")
        if failures > 0 {
            exit(1)
        }
    }
}
