// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift _StoreKit_SwiftUI bindings compiled into _StoreKit_SwiftUI.framework.
// Privacy-first: zero App Store or network phone-home; product and subscription
// tasks resolve cleanly locally.

import Foundation
import StoreKit
import SwiftUI

// MARK: - EntitlementTaskState

public enum EntitlementTaskState<Value> {
    case loading
    case failure(any Error)
    case success(Value)
}

extension EntitlementTaskState: Sendable where Value: Sendable {}

extension EntitlementTaskState {
    public var value: Value? {
        switch self {
        case .success(let v):
            return v
        case .loading, .failure:
            return nil
        }
    }

    public func map<NewValue>(
        _ transform: (Value) throws -> NewValue
    ) rethrows -> EntitlementTaskState<NewValue> {
        switch self {
        case .loading:
            return .loading
        case .failure(let error):
            return .failure(error)
        case .success(let value):
            return .success(try transform(value))
        }
    }

    public func map<NewValue>(
        _ transform: (Value) async throws -> NewValue
    ) async rethrows -> EntitlementTaskState<NewValue> {
        switch self {
        case .loading:
            return .loading
        case .failure(let error):
            return .failure(error)
        case .success(let value):
            return .success(try await transform(value))
        }
    }

    public func flatMap<NewValue>(
        _ transform: (Value) throws -> EntitlementTaskState<NewValue>
    ) rethrows -> EntitlementTaskState<NewValue> {
        switch self {
        case .loading:
            return .loading
        case .failure(let error):
            return .failure(error)
        case .success(let value):
            return try transform(value)
        }
    }

    public func flatMap<NewValue>(
        _ transform: (Value) async throws -> EntitlementTaskState<NewValue>
    ) async rethrows -> EntitlementTaskState<NewValue> {
        switch self {
        case .loading:
            return .loading
        case .failure(let error):
            return .failure(error)
        case .success(let value):
            return try await transform(value)
        }
    }
}

// MARK: - StoreKit.Product TaskState & CollectionTaskState

extension StoreKit.Product {
    public enum TaskState: Sendable {
        case loading
        case unavailable
        case failure(any Error)
        case success(StoreKit.Product)
    }

    public enum CollectionTaskState: Sendable {
        case loading
        case failure(any Error)
        case success([StoreKit.Product], unavailable: [StoreKit.Product.ID])
    }
}

// MARK: - AutomaticProductPlaceholderIcon

public struct AutomaticProductPlaceholderIcon: View {
    nonisolated internal init() {}

    @MainActor @preconcurrency public var body: some View {
        EmptyView()
    }
}

// MARK: - ProductViewStyleConfiguration & ProductViewStyle

public struct ProductViewStyleConfiguration {
    @MainActor @preconcurrency public struct Icon: View {
        nonisolated internal init() {}

        @MainActor @preconcurrency public var body: some View {
            EmptyView()
        }
    }

    public let state: StoreKit.Product.TaskState
    public let icon: ProductViewStyleConfiguration.Icon
    public let hasCurrentEntitlement: Bool
    public let descriptionVisibility: Visibility

    nonisolated internal init(
        state: StoreKit.Product.TaskState = .unavailable,
        icon: ProductViewStyleConfiguration.Icon = Icon(),
        hasCurrentEntitlement: Bool = false,
        descriptionVisibility: Visibility = .automatic
    ) {
        self.state = state
        self.icon = icon
        self.hasCurrentEntitlement = hasCurrentEntitlement
        self.descriptionVisibility = descriptionVisibility
    }

    public var product: StoreKit.Product? {
        if case .success(let product) = state {
            return product
        }
        return nil
    }

    public func purchase() {
        // Offline/privacy-first: zero App Store / network phone-home.
    }
}

public protocol ProductViewStyle {
    typealias Configuration = ProductViewStyleConfiguration
    associatedtype Body: View

    @ViewBuilder @MainActor @preconcurrency
    func makeBody(configuration: Self.Configuration) -> Self.Body
}

// MARK: - ProductView

public struct ProductView<Icon, PlaceholderIcon>: View
where Icon: View, PlaceholderIcon: View {
    private let productID: StoreKit.Product.ID?
    private let prefersPromotionalIcon: Bool

    nonisolated public init(
        id productID: StoreKit.Product.ID,
        prefersPromotionalIcon: Bool = false,
        @ViewBuilder icon: () -> Icon,
        @ViewBuilder placeholderIcon: () -> PlaceholderIcon
    ) {
        self.productID = productID
        self.prefersPromotionalIcon = prefersPromotionalIcon
        _ = icon()
        _ = placeholderIcon()
    }

    nonisolated public init(
        id productID: StoreKit.Product.ID,
        prefersPromotionalIcon: Bool = false,
        @ViewBuilder icon: () -> Icon
    ) where PlaceholderIcon == AutomaticProductPlaceholderIcon {
        self.productID = productID
        self.prefersPromotionalIcon = prefersPromotionalIcon
        _ = icon()
    }

    nonisolated public init(
        id productID: StoreKit.Product.ID,
        prefersPromotionalIcon: Bool = false
    ) where Icon == EmptyView, PlaceholderIcon == EmptyView {
        self.productID = productID
        self.prefersPromotionalIcon = prefersPromotionalIcon
    }

    nonisolated public init(
        _ product: StoreKit.Product,
        prefersPromotionalIcon: Bool = false,
        @ViewBuilder icon: () -> Icon
    ) where PlaceholderIcon == EmptyView {
        self.productID = product.id
        self.prefersPromotionalIcon = prefersPromotionalIcon
        _ = icon()
    }

    nonisolated public init(
        _ product: StoreKit.Product,
        prefersPromotionalIcon: Bool = true
    ) where Icon == EmptyView, PlaceholderIcon == EmptyView {
        self.productID = product.id
        self.prefersPromotionalIcon = prefersPromotionalIcon
    }

    nonisolated public init(
        _ configuration: ProductViewStyleConfiguration
    ) where Icon == ProductViewStyleConfiguration.Icon,
            PlaceholderIcon == ProductViewStyleConfiguration.Icon {
        self.productID = configuration.product?.id
        self.prefersPromotionalIcon = false
    }

    @MainActor @preconcurrency public var body: some View {
        EmptyView()
    }
}

// MARK: - SwiftUI.View Extensions

extension SwiftUI.View {
    nonisolated public func productViewStyle<S: ProductViewStyle>(
        _ style: S
    ) -> some View {
        _ = style
        return self
    }

    nonisolated public func productIconBorder() -> some View {
        return self
    }

    nonisolated public func storeProductTask(
        for id: StoreKit.Product.ID,
        priority: TaskPriority = .medium,
        action: @escaping (StoreKit.Product.TaskState) async -> Void
    ) -> some View {
        _ = (id, priority, action)
        return self
    }

    nonisolated public func storeProductsTask<IDs: Collection & Equatable & Sendable>(
        for ids: IDs,
        priority: TaskPriority = .medium,
        action: @escaping (StoreKit.Product.CollectionTaskState) async -> Void
    ) -> some View where IDs.Element == StoreKit.Product.ID {
        _ = (ids, priority, action)
        return self
    }

    nonisolated public func subscriptionStatusTask(
        for groupID: String,
        priority: TaskPriority = .medium,
        action: @escaping (EntitlementTaskState<[StoreKit.Product.SubscriptionInfo.Status]>) async -> Void
    ) -> some View {
        _ = (groupID, priority, action)
        return self
    }
}
