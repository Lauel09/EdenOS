// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for APP-COTEDITOR-STOREKIT-SWIFTUI-1
// (_StoreKit_SwiftUI.framework Swift ABI parity for CotEditor 7.2.1).

import Foundation
import StoreKit
import SwiftUI

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ cond: Bool) {
    gChecks += 1
    if cond {
        print("CHECK \(name): PASS")
    } else {
        gFails += 1
        print("CHECK \(name): FAIL")
    }
}

private func isView<V: View>(_ view: V) -> Bool {
    _ = view
    return true
}

private struct CustomProductViewStyle: ProductViewStyle {
    func makeBody(configuration: Configuration) -> some View {
        let _ = configuration.state
        let iconView: ProductViewStyleConfiguration.Icon = configuration.icon
        let _ = isView(iconView)
        return ProductView(configuration)
    }
}

@main
struct StoreKitSwiftUIProbe {
    static func main() async {
        // 1. EntitlementTaskState<Value> cases, .value getter, and Sendable
        let etsLoading: EntitlementTaskState<Int> = .loading
        let etsFail: EntitlementTaskState<Int> = .failure(StoreKitError.userCancelled)
        let etsOk: EntitlementTaskState<Int> = .success(42)
        let etsStatus: EntitlementTaskState<[Product.SubscriptionInfo.Status]> = .success([])
        check(
            "entitlement_task_state_value",
            etsLoading.value == nil && etsFail.value == nil && etsOk.value == 42
                && (etsStatus.value?.isEmpty == true)
        )

        // 2. EntitlementTaskState.map
        let mappedOk = etsOk.map { $0 * 2 }
        let mappedLoad = etsLoading.map { $0 * 2 }
        let mappedFail = etsFail.map { $0 * 2 }
        check(
            "entitlement_task_state_map",
            mappedOk.value == 84 && mappedLoad.value == nil && mappedFail.value == nil
        )

        // 3. StoreKit.Product.TaskState cases & matching
        let tsLoad = Product.TaskState.loading
        let tsUnavail = Product.TaskState.unavailable
        let tsFail = Product.TaskState.failure(StoreKitError.notAvailableInStorefront)
        var tsOk = false
        if case .loading = tsLoad, case .unavailable = tsUnavail, case .failure = tsFail {
            tsOk = true
        }
        check("product_task_state_cases", tsOk)

        // 4. StoreKit.Product.CollectionTaskState cases & matching
        let ctsLoad = Product.CollectionTaskState.loading
        let ctsFail = Product.CollectionTaskState.failure(StoreKitError.notAvailableInStorefront)
        let ctsSuccess = Product.CollectionTaskState.success(
            [], unavailable: ["com.coteditor.donation.1"]
        )
        var ctsOk = false
        if case .loading = ctsLoad,
            case .failure = ctsFail,
            case .success(let products, unavailable: let unavailable) = ctsSuccess
        {
            ctsOk = products.isEmpty && unavailable == ["com.coteditor.donation.1"]
        }
        check("product_collection_task_state_cases", ctsOk)

        // 5. ProductView with icon closure (AutomaticProductPlaceholderIcon) & View conformance
        let pvWithIcon = ProductView(
            id: "com.coteditor.donation.1",
            prefersPromotionalIcon: false
        ) {
            EmptyView()
        }
        let pvDefault = ProductView(id: "com.coteditor.donation.2")
        check(
            "product_view_inits_and_conformance",
            isView(pvWithIcon) && isView(pvDefault)
        )

        // 6. ProductViewStyle + productViewStyle(_:) + productIconBorder()
        let styled = pvWithIcon
            .productViewStyle(CustomProductViewStyle())
            .productIconBorder()
        check("product_view_style_and_icon_border", isView(styled))

        // 7. storeProductsTask(for:priority:action:) & subscriptionStatusTask(for:priority:action:)
        let withProductsTask = EmptyView().storeProductsTask(
            for: ["com.coteditor.donation.1", "com.coteditor.donation.2"],
            priority: .utility
        ) { _ in }
        let withSubTask = EmptyView().subscriptionStatusTask(
            for: "com.coteditor.group",
            priority: .medium
        ) { _ in }
        check(
            "store_and_subscription_task_modifiers",
            isView(withProductsTask) && isView(withSubTask)
        )

        // 8. Type metadata distinctness
        let metaOk =
            ObjectIdentifier(ProductView<EmptyView, AutomaticProductPlaceholderIcon>.self)
                != ObjectIdentifier(AutomaticProductPlaceholderIcon.self)
            && ObjectIdentifier(ProductViewStyleConfiguration.self)
                != ObjectIdentifier(ProductViewStyleConfiguration.Icon.self)
            && ObjectIdentifier(Product.TaskState.self)
                != ObjectIdentifier(Product.CollectionTaskState.self)
            && ObjectIdentifier(EntitlementTaskState<Int>.self)
                != ObjectIdentifier(EntitlementTaskState<[Product.SubscriptionInfo.Status]>.self)
        check("storekit_swiftui_type_metadata", metaOk)

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-APP-COTEDITOR-STOREKIT-SWIFTUI-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
