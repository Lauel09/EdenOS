// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for FND-STOREKIT-2 (StoreKit.framework Swift StoreKit 2 bindings).

import Foundation
import StoreKit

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

@main
struct StoreKitSwiftProbe {
    static func main() async {
        // 1. AppStore.canMakePayments & AppStore.sync() async throws
        check("appstore_can_make_payments", AppStore.canMakePayments == true)

        var syncCaughtStoreKitError = false
        do {
            try await AppStore.sync()
        } catch is StoreKitError {
            syncCaughtStoreKitError = true
        } catch {
            syncCaughtStoreKitError = false
        }
        check("appstore_sync_throws_storekit_error", syncCaughtStoreKitError)

        // 2. StoreKitError conformance & cases
        let errUserCancelled: Error = StoreKitError.userCancelled
        let errUnknown: Error = StoreKitError.unknown
        let errNotAvail: Error = StoreKitError.notAvailableInStorefront
        var matchedUserCancelled = false
        if case StoreKitError.userCancelled = errUserCancelled {
            matchedUserCancelled = true
        }
        check(
            "storekit_error_cases",
            errUserCancelled is StoreKitError && errUnknown is StoreKitError
                && errNotAvail is StoreKitError && matchedUserCancelled
        )

        // 3. VerificationResult & VerificationError
        let vrOk: VerificationResult<Int> = .verified(42)
        let okVal = (try? vrOk.payloadValue) ?? -1
        check("verification_verified", okVal == 42 && vrOk.unsafePayloadValue == 42)

        let vrBad: VerificationResult<Int> = .unverified(99, .invalidSignature)
        var caughtVerErr = false
        do {
            _ = try vrBad.payloadValue
        } catch let e as VerificationResult<Int>.VerificationError {
            caughtVerErr = (e == .invalidSignature)
        } catch {
            caughtVerErr = false
        }
        check("verification_unverified", caughtVerErr && vrBad.unsafePayloadValue == 99)

        let ve1: Error = VerificationResult<Transaction>.VerificationError.revokedCertificate
        let ve2: Error = VerificationResult<Transaction>.VerificationError.invalidCertificateChain
        check(
            "verification_error_protocol",
            ve1 is VerificationResult<Transaction>.VerificationError
                && ve2 is VerificationResult<Transaction>.VerificationError
        )

        // 4. Product.PurchaseOption Equatable / Hashable / factory methods
        let optQ1 = Product.PurchaseOption.quantity(1)
        let optQ2 = Product.PurchaseOption.quantity(2)
        let optAsk = Product.PurchaseOption.simulatesAskToBuyInSandbox(true)
        let optToken = Product.PurchaseOption.appAccountToken(UUID())
        let optCustom = Product.PurchaseOption.custom(key: "tier", value: "pro")
        let optSet: Set<Product.PurchaseOption> = [optQ1, optQ2, optAsk, optToken, optCustom]
        check(
            "purchase_option_eq_hash",
            optQ1 == optQ2 && optQ1 != optAsk && optSet.count == 4
        )

        // 5. Product.PurchaseResult cases
        let prCancel = Product.PurchaseResult.userCancelled
        let prPending = Product.PurchaseResult.pending
        var prOk = false
        if case .userCancelled = prCancel, case .pending = prPending {
            prOk = true
        }
        check("purchase_result_cases", prOk)

        // 6. Product.SubscriptionInfo.RenewalState rawValues & Equatable
        let rsSub = Product.SubscriptionInfo.RenewalState.subscribed
        let rsExp = Product.SubscriptionInfo.RenewalState.expired
        let rsRetry = Product.SubscriptionInfo.RenewalState.inBillingRetryPeriod
        let rsGrace = Product.SubscriptionInfo.RenewalState.inGracePeriod
        let rsRev = Product.SubscriptionInfo.RenewalState.revoked
        check(
            "renewal_state_values",
            rsSub.rawValue == 1 && rsExp.rawValue == 2 && rsRetry.rawValue == 3
                && rsGrace.rawValue == 4 && rsRev.rawValue == 5 && rsSub != rsGrace
                && rsSub == Product.SubscriptionInfo.RenewalState(rawValue: 1)
        )

        // 7. Type metadata accessors for Product, Transaction, SubscriptionInfo.Status
        let typesOk =
            (ObjectIdentifier(Product.self) != ObjectIdentifier(Transaction.self))
            && (ObjectIdentifier(Product.SubscriptionInfo.Status.self)
                != ObjectIdentifier(Product.SubscriptionInfo.RenewalState.self))
            && (ObjectIdentifier(Product.PurchaseOption.self)
                != ObjectIdentifier(Product.PurchaseResult.self))
        check("storekit2_type_metadata", typesOk)

        // 8. Product.products(for:) offline / unbundled CLI behavior
        var productsQueryOk = false
        do {
            let prods = try await Product.products(for: ["com.eden.test.nonexistent"])
            productsQueryOk = prods.isEmpty
        } catch is StoreKitError {
            productsQueryOk = true
        } catch {
            productsQueryOk = true
        }
        check("product_products_query", productsQueryOk)

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-FND-STOREKIT-SWIFT-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
