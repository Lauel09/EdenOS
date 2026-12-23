// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift StoreKit 2 bindings compiled directly into StoreKit.framework.

@_exported import Foundation
@_exported import StoreKit

// MARK: - AppStore

public enum AppStore {
    public static var canMakePayments: Bool {
        return true
    }

    public static func sync() async throws {
        // Offline/privacy-first: zero cloud phone-home when no store backend is connected.
        throw StoreKitError.notAvailableInStorefront
    }
}

// MARK: - StoreKitError

public enum StoreKitError: Error, Sendable {
    case unknown
    case userCancelled
    case networkError(URLError)
    case systemError(any Error)
    case notAvailableInStorefront
    case notEntitled
    case unsupported
}

// Local 1-word stand-in metadata for Foundation.URLError until libswiftFoundation
// exports Foundation.URLError on EdenOS. Not part of the public StoreKit API.
@usableFromInline
internal struct _EdenURLErrorStandin: Sendable {
    var _storage: AnyObject?
}

// MARK: - VerificationResult

@frozen public enum VerificationResult<SignedType> {
    case unverified(SignedType, VerificationResult<SignedType>.VerificationError)
    case verified(SignedType)

    public enum VerificationError: Error, Equatable, Hashable, Sendable {
        case revokedCertificate
        case invalidCertificateChain
        case invalidDeviceVerification
        case invalidEncoding
        case invalidSignature
        case missingRequiredProperties
    }

    public var payloadValue: SignedType {
        get throws {
            switch self {
            case .verified(let value):
                return value
            case .unverified(_, let error):
                throw error
            }
        }
    }

    public var unsafePayloadValue: SignedType {
        switch self {
        case .verified(let value):
            return value
        case .unverified(let value, _):
            return value
        }
    }
}

extension VerificationResult: Equatable where SignedType: Equatable {}
extension VerificationResult: Hashable where SignedType: Hashable {}
extension VerificationResult: Sendable where SignedType: Sendable {}

// MARK: - Transaction

public struct Transaction: Identifiable, Equatable, Hashable, Sendable {
    public typealias ID = UInt64

    public let id: UInt64
    public let originalID: UInt64
    public let productID: String
    public let purchaseDate: Date
    public let originalPurchaseDate: Date
    public let signedDate: Date
    public let revocationDate: Date?

    internal init(
        id: UInt64 = 0,
        originalID: UInt64 = 0,
        productID: String = "",
        purchaseDate: Date = Date(timeIntervalSince1970: 0),
        originalPurchaseDate: Date = Date(timeIntervalSince1970: 0),
        signedDate: Date = Date(timeIntervalSince1970: 0),
        revocationDate: Date? = nil
    ) {
        self.id = id
        self.originalID = originalID
        self.productID = productID
        self.purchaseDate = purchaseDate
        self.originalPurchaseDate = originalPurchaseDate
        self.signedDate = signedDate
        self.revocationDate = revocationDate
    }

    public func finish() async {
        // Offline/privacy-first: finishing a transaction is a local no-op without store backend.
    }
}

// MARK: - Product

public struct Product: Identifiable, Equatable, Hashable, Sendable {
    public typealias ID = String

    public struct ProductType: RawRepresentable, Equatable, Hashable, Sendable {
        public let rawValue: String

        public init(rawValue: String) {
            self.rawValue = rawValue
        }

        public static let consumable = ProductType(rawValue: "Consumable")
        public static let nonConsumable = ProductType(rawValue: "Non-Consumable")
        public static let nonRenewable = ProductType(rawValue: "Non-Renewing Subscription")
        public static let autoRenewable = ProductType(rawValue: "Auto-Renewable Subscription")
    }

    public struct PurchaseOption: Equatable, Hashable, Sendable {
        private let key: String
        private let payload: String

        private init(key: String, payload: String) {
            self.key = key
            self.payload = payload
        }

        public static func quantity(_ quantity: Int) -> PurchaseOption {
            return PurchaseOption(key: "quantity", payload: String(quantity))
        }

        public static func appAccountToken(_ token: UUID) -> PurchaseOption {
            return PurchaseOption(key: "appAccountToken", payload: token.uuidString)
        }

        public static func simulatesAskToBuyInSandbox(_ simulateAskToBuy: Bool) -> PurchaseOption {
            return PurchaseOption(key: "simulatesAskToBuyInSandbox", payload: String(simulateAskToBuy))
        }

        public static func custom(key: String, value: String) -> PurchaseOption {
            return PurchaseOption(key: "custom:\(key)", payload: value)
        }

        public static func custom(key: String, value: Double) -> PurchaseOption {
            return PurchaseOption(key: "custom:\(key)", payload: String(value))
        }

        public static func custom(key: String, value: Bool) -> PurchaseOption {
            return PurchaseOption(key: "custom:\(key)", payload: String(value))
        }

        public static func custom(key: String, value: Data) -> PurchaseOption {
            var hex = ""
            hex.reserveCapacity(value.count * 2)
            let digits: [Character] = [
                "0", "1", "2", "3", "4", "5", "6", "7",
                "8", "9", "a", "b", "c", "d", "e", "f",
            ]
            for byte in value {
                hex.append(digits[Int(byte >> 4)])
                hex.append(digits[Int(byte & 0x0f)])
            }
            return PurchaseOption(key: "custom:\(key)", payload: hex)
        }

        // Apple StoreKit 2 keys PurchaseOption equality/hashing by option key so
        // Set<Product.PurchaseOption> deduplicates options of the same kind.
        public static func == (lhs: PurchaseOption, rhs: PurchaseOption) -> Bool {
            return lhs.key == rhs.key
        }

        public func hash(into hasher: inout Hasher) {
            hasher.combine(key)
        }
    }

    public enum PurchaseResult: Sendable {
        case success(VerificationResult<Transaction>)
        case userCancelled
        case pending
    }

    public enum PurchaseError: Error, Equatable, Hashable, Sendable {
        case invalidQuantity
        case productUnavailable
        case purchaseNotAllowed
        case ineligibleForOffer
        case invalidOfferIdentifier
        case invalidOfferPrice
        case invalidOfferSignature
        case missingOfferParameters
    }

    public struct SubscriptionInfo: Equatable, Hashable, Sendable {
        public struct RenewalState: RawRepresentable, Equatable, Hashable, Sendable {
            public let rawValue: Int

            public init(rawValue: Int) {
                self.rawValue = rawValue
            }

            public static let subscribed = RenewalState(rawValue: 1)
            public static let expired = RenewalState(rawValue: 2)
            public static let inBillingRetryPeriod = RenewalState(rawValue: 3)
            public static let inGracePeriod = RenewalState(rawValue: 4)
            public static let revoked = RenewalState(rawValue: 5)
        }

        public struct Status: Equatable, Hashable, Sendable {
            public let state: RenewalState
            public let transaction: VerificationResult<Transaction>

            internal init(state: RenewalState, transaction: VerificationResult<Transaction>) {
                self.state = state
                self.transaction = transaction
            }
        }

        public let subscriptionGroupID: String

        internal init(subscriptionGroupID: String = "") {
            self.subscriptionGroupID = subscriptionGroupID
        }

        public var status: [Status] {
            get async throws {
                return try await Product.SubscriptionInfo.status(for: subscriptionGroupID)
            }
        }

        public static func status(for groupID: String) async throws -> [Status] {
            _ = groupID
            return []
        }
    }

    public let id: String
    public let type: ProductType
    public let displayName: String
    public let description: String
    public let price: Decimal
    public let displayPrice: String
    public let isFamilyShareable: Bool
    public let subscription: SubscriptionInfo?
    private let currencyCode: String
    private let localeIdentifier: String

    internal init(
        id: String,
        type: ProductType = .nonConsumable,
        displayName: String = "",
        description: String = "",
        price: Decimal = 0,
        displayPrice: String = "$0.00",
        isFamilyShareable: Bool = false,
        subscription: SubscriptionInfo? = nil,
        currencyCode: String = "USD",
        localeIdentifier: String = "en_US"
    ) {
        self.id = id
        self.type = type
        self.displayName = displayName
        self.description = description
        self.price = price
        self.displayPrice = displayPrice
        self.isFamilyShareable = isFamilyShareable
        self.subscription = subscription
        self.currencyCode = currencyCode
        self.localeIdentifier = localeIdentifier
    }

    public static func == (lhs: Product, rhs: Product) -> Bool {
        return lhs.id == rhs.id && lhs.type == rhs.type && lhs.displayName == rhs.displayName
            && lhs.description == rhs.description && lhs.displayPrice == rhs.displayPrice
            && lhs.isFamilyShareable == rhs.isFamilyShareable
            && lhs.subscription == rhs.subscription
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(id)
        hasher.combine(type)
        hasher.combine(displayName)
        hasher.combine(description)
        hasher.combine(displayPrice)
        hasher.combine(isFamilyShareable)
        hasher.combine(subscription)
    }

    public var priceFormatStyle: Decimal.FormatStyle.Currency {
        return Decimal.FormatStyle.Currency(
            code: currencyCode,
            locale: Locale(identifier: localeIdentifier)
        )
    }

    public static func products<Identifiers: Collection>(
        for identifiers: Identifiers
    ) async throws -> [Product] where Identifiers.Element == String {
        _ = identifiers
        // Offline/privacy-first: zero cloud phone-home; no products available without store backend.
        return []
    }

    @MainActor
    public func purchase(options: Set<PurchaseOption> = []) async throws -> PurchaseResult {
        _ = options
        return .userCancelled
    }
}
