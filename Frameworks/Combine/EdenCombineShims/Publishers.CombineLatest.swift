// SPDX-License-Identifier: MPL-2.0
// Canonical Apple Combine ABI implementation of Publishers.CombineLatest
// compiled into module Combine alongside OpenCombine core.

extension Publisher {

    /// Subscribes to an additional publisher and publishes a tuple upon receiving
    /// output from either publisher.
    public func combineLatest<P: Publisher>(
        _ other: P
    ) -> Publishers.CombineLatest<Self, P> where Failure == P.Failure {
        return Publishers.CombineLatest(self, other)
    }

    /// Subscribes to an additional publisher and invokes a closure upon receiving
    /// output from either publisher.
    public func combineLatest<P: Publisher, T>(
        _ other: P,
        _ transform: @escaping (Output, P.Output) -> T
    ) -> Publishers.Map<Publishers.CombineLatest<Self, P>, T> where Failure == P.Failure {
        return Publishers.CombineLatest(self, other).map(transform)
    }
}

extension Publishers {

    /// A publisher that receives and combines the latest elements from two publishers.
    public struct CombineLatest<A: Publisher, B: Publisher>: Publisher
        where A.Failure == B.Failure
    {
        public typealias Output = (A.Output, B.Output)
        public typealias Failure = A.Failure

        public let a: A
        public let b: B

        public init(_ a: A, _ b: B) {
            self.a = a
            self.b = b
        }

        public func receive<Downstream: Subscriber>(subscriber: Downstream)
            where Downstream.Failure == Failure, Downstream.Input == Output
        {
            let inner = Inner(downstream: subscriber)
            subscriber.receive(subscription: inner)
            a.subscribe(Inner.SideA(parent: inner))
            b.subscribe(Inner.SideB(parent: inner))
        }
    }
}

extension Publishers.CombineLatest: Equatable where A: Equatable, B: Equatable {
    public static func == (lhs: Self, rhs: Self) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b
    }
}

extension Publishers.CombineLatest {

    private final class Inner<Downstream: Subscriber>: Subscription
        where Downstream.Input == (A.Output, B.Output), Downstream.Failure == A.Failure
    {
        private let lock = UnfairLock.allocate()
        private let downstreamLock = UnfairRecursiveLock.allocate()

        private var downstream: Downstream?
        private var subscriptionA: Subscription?
        private var subscriptionB: Subscription?
        private var valueA: A.Output?
        private var valueB: B.Output?
        private var finishedA = false
        private var finishedB = false
        private var demand: Subscribers.Demand = .none
        private var cancelled = false

        init(downstream: Downstream) {
            self.downstream = downstream
        }

        deinit {
            lock.deallocate()
            downstreamLock.deallocate()
        }

        func request(_ demand: Subscribers.Demand) {
            guard demand > 0 else { return }
            lock.lock()
            if cancelled {
                lock.unlock()
                return
            }
            self.demand += demand
            let subA = subscriptionA
            let subB = subscriptionB
            lock.unlock()
            subA?.request(.unlimited)
            subB?.request(.unlimited)
        }

        func cancel() {
            lock.lock()
            cancelled = true
            let subA = subscriptionA.take()
            let subB = subscriptionB.take()
            downstream = nil
            valueA = nil
            valueB = nil
            lock.unlock()
            subA?.cancel()
            subB?.cancel()
        }

        fileprivate func receiveSubscriptionA(_ subscription: Subscription) {
            lock.lock()
            if cancelled || subscriptionA != nil {
                lock.unlock()
                subscription.cancel()
                return
            }
            subscriptionA = subscription
            let shouldRequest = demand > 0
            lock.unlock()
            if shouldRequest {
                subscription.request(.unlimited)
            }
        }

        fileprivate func receiveSubscriptionB(_ subscription: Subscription) {
            lock.lock()
            if cancelled || subscriptionB != nil {
                lock.unlock()
                subscription.cancel()
                return
            }
            subscriptionB = subscription
            let shouldRequest = demand > 0
            lock.unlock()
            if shouldRequest {
                subscription.request(.unlimited)
            }
        }

        fileprivate func receiveA(_ input: A.Output) -> Subscribers.Demand {
            lock.lock()
            if cancelled {
                lock.unlock()
                return .none
            }
            valueA = input
            guard let b = valueB, demand > 0, let ds = downstream else {
                lock.unlock()
                return .none
            }
            demand -= 1
            lock.unlock()

            downstreamLock.lock()
            let extra = ds.receive((input, b))
            downstreamLock.unlock()

            if extra > 0 {
                lock.lock()
                if !cancelled {
                    demand += extra
                }
                lock.unlock()
            }
            return .none
        }

        fileprivate func receiveB(_ input: B.Output) -> Subscribers.Demand {
            lock.lock()
            if cancelled {
                lock.unlock()
                return .none
            }
            valueB = input
            guard let a = valueA, demand > 0, let ds = downstream else {
                lock.unlock()
                return .none
            }
            demand -= 1
            lock.unlock()

            downstreamLock.lock()
            let extra = ds.receive((a, input))
            downstreamLock.unlock()

            if extra > 0 {
                lock.lock()
                if !cancelled {
                    demand += extra
                }
                lock.unlock()
            }
            return .none
        }

        fileprivate func receiveCompletionA(_ completion: Subscribers.Completion<A.Failure>) {
            lock.lock()
            if cancelled {
                lock.unlock()
                return
            }
            switch completion {
            case .finished:
                finishedA = true
                subscriptionA = nil
                if finishedB || valueA == nil {
                    cancelled = true
                    let subB = subscriptionB.take()
                    let ds = downstream.take()
                    valueA = nil
                    valueB = nil
                    lock.unlock()
                    subB?.cancel()
                    downstreamLock.lock()
                    ds?.receive(completion: .finished)
                    downstreamLock.unlock()
                } else {
                    lock.unlock()
                }
            case .failure(let error):
                cancelled = true
                subscriptionA = nil
                let subB = subscriptionB.take()
                let ds = downstream.take()
                valueA = nil
                valueB = nil
                lock.unlock()
                subB?.cancel()
                downstreamLock.lock()
                ds?.receive(completion: .failure(error))
                downstreamLock.unlock()
            }
        }

        fileprivate func receiveCompletionB(_ completion: Subscribers.Completion<B.Failure>) {
            lock.lock()
            if cancelled {
                lock.unlock()
                return
            }
            switch completion {
            case .finished:
                finishedB = true
                subscriptionB = nil
                if finishedA || valueB == nil {
                    cancelled = true
                    let subA = subscriptionA.take()
                    let ds = downstream.take()
                    valueA = nil
                    valueB = nil
                    lock.unlock()
                    subA?.cancel()
                    downstreamLock.lock()
                    ds?.receive(completion: .finished)
                    downstreamLock.unlock()
                } else {
                    lock.unlock()
                }
            case .failure(let error):
                cancelled = true
                subscriptionB = nil
                let subA = subscriptionA.take()
                let ds = downstream.take()
                valueA = nil
                valueB = nil
                lock.unlock()
                subA?.cancel()
                downstreamLock.lock()
                ds?.receive(completion: .failure(error))
                downstreamLock.unlock()
            }
        }

        struct SideA: Subscriber {
            typealias Input = A.Output
            typealias Failure = A.Failure
            let combineIdentifier = CombineIdentifier()
            let parent: Inner

            func receive(subscription: Subscription) {
                parent.receiveSubscriptionA(subscription)
            }
            func receive(_ input: A.Output) -> Subscribers.Demand {
                return parent.receiveA(input)
            }
            func receive(completion: Subscribers.Completion<A.Failure>) {
                parent.receiveCompletionA(completion)
            }
        }

        struct SideB: Subscriber {
            typealias Input = B.Output
            typealias Failure = B.Failure
            let combineIdentifier = CombineIdentifier()
            let parent: Inner

            func receive(subscription: Subscription) {
                parent.receiveSubscriptionB(subscription)
            }
            func receive(_ input: B.Output) -> Subscribers.Demand {
                return parent.receiveB(input)
            }
            func receive(completion: Subscribers.Completion<B.Failure>) {
                parent.receiveCompletionB(completion)
            }
        }
    }
}
