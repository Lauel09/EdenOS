// SPDX-License-Identifier: MPL-2.0
// Canonical Apple Combine ABI implementation of Publishers.Merge,
// Publishers.Merge3..Merge8, Publishers.MergeMany, and Publisher.merge(with:)
// compiled into module Combine alongside OpenCombine core.

extension Publisher {

    /// Combines elements from this publisher with those from another publisher of
    /// the same type, delivering an interleaved sequence of elements.
    public func merge<P>(
        with other: P
    ) -> Publishers.Merge<Self, P> where P: Publisher, Self.Failure == P.Failure, Self.Output == P.Output {
        return Publishers.Merge(self, other)
    }

    public func merge<B, C>(
        with b: B,
        _ c: C
    ) -> Publishers.Merge3<Self, B, C>
        where B: Publisher, C: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output
    {
        return Publishers.Merge3(self, b, c)
    }

    public func merge<B, C, D>(
        with b: B,
        _ c: C,
        _ d: D
    ) -> Publishers.Merge4<Self, B, C, D>
        where B: Publisher, C: Publisher, D: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output
    {
        return Publishers.Merge4(self, b, c, d)
    }

    public func merge<B, C, D, E>(
        with b: B,
        _ c: C,
        _ d: D,
        _ e: E
    ) -> Publishers.Merge5<Self, B, C, D, E>
        where B: Publisher, C: Publisher, D: Publisher, E: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output
    {
        return Publishers.Merge5(self, b, c, d, e)
    }

    public func merge<B, C, D, E, F>(
        with b: B,
        _ c: C,
        _ d: D,
        _ e: E,
        _ f: F
    ) -> Publishers.Merge6<Self, B, C, D, E, F>
        where B: Publisher, C: Publisher, D: Publisher, E: Publisher, F: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output
    {
        return Publishers.Merge6(self, b, c, d, e, f)
    }

    public func merge<B, C, D, E, F, G>(
        with b: B,
        _ c: C,
        _ d: D,
        _ e: E,
        _ f: F,
        _ g: G
    ) -> Publishers.Merge7<Self, B, C, D, E, F, G>
        where B: Publisher, C: Publisher, D: Publisher, E: Publisher, F: Publisher, G: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output,
              F.Failure == G.Failure, F.Output == G.Output
    {
        return Publishers.Merge7(self, b, c, d, e, f, g)
    }

    public func merge<B, C, D, E, F, G, H>(
        with b: B,
        _ c: C,
        _ d: D,
        _ e: E,
        _ f: F,
        _ g: G,
        _ h: H
    ) -> Publishers.Merge8<Self, B, C, D, E, F, G, H>
        where B: Publisher, C: Publisher, D: Publisher, E: Publisher,
              F: Publisher, G: Publisher, H: Publisher,
              Self.Failure == B.Failure, Self.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output,
              F.Failure == G.Failure, F.Output == G.Output,
              G.Failure == H.Failure, G.Output == H.Output
    {
        return Publishers.Merge8(self, b, c, d, e, f, g, h)
    }

    public func merge(with other: Self) -> Publishers.MergeMany<Self> {
        return Publishers.MergeMany(self, other)
    }
}

// MARK: - Shared Merge Subscription Engine

private final class MergeInner<Downstream: Subscriber>: Subscription {
    private let lock = UnfairLock.allocate()
    private let downstreamLock = UnfairRecursiveLock.allocate()

    private var downstream: Downstream?
    private var subscriptions: [Subscription?]
    private var pending: [Subscribers.Demand]
    private var finished: [Bool]
    private var finishedCount = 0
    private let totalCount: Int

    private var downstreamDemand: Subscribers.Demand = .none
    private var buffer: [Downstream.Input] = []
    private var bufferHead = 0
    private var draining = false
    private var cancelled = false

    init(downstream: Downstream, count: Int) {
        self.downstream = downstream
        self.totalCount = count
        self.subscriptions = Array(repeating: nil, count: count)
        self.pending = Array(repeating: .none, count: count)
        self.finished = Array(repeating: false, count: count)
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
        downstreamDemand += demand
        drainAndRequestLocked()
    }

    func cancel() {
        lock.lock()
        if cancelled {
            lock.unlock()
            return
        }
        cancelled = true
        let subs = takeAllSubscriptionsLocked()
        downstream = nil
        buffer.removeAll(keepingCapacity: false)
        bufferHead = 0
        lock.unlock()
        for sub in subs {
            sub.cancel()
        }
    }

    func makeSide(index: Int) -> Side {
        return Side(parent: self, index: index)
    }

    private func takeAllSubscriptionsLocked() -> [Subscription] {
        var result: [Subscription] = []
        result.reserveCapacity(subscriptions.count)
        for i in 0..<subscriptions.count {
            if let sub = subscriptions[i].take() {
                result.append(sub)
            }
        }
        return result
    }

    private func drainAndRequestLocked() {
        if draining {
            lock.unlock()
            return
        }
        draining = true

        while true {
            while !cancelled && downstreamDemand > 0 && bufferHead < buffer.count {
                let value = buffer[bufferHead]
                bufferHead += 1
                if bufferHead == buffer.count {
                    buffer.removeAll(keepingCapacity: true)
                    bufferHead = 0
                }
                downstreamDemand -= 1
                guard let ds = downstream else { break }
                lock.unlock()

                downstreamLock.lock()
                let extra = ds.receive(value)
                downstreamLock.unlock()

                lock.lock()
                if !cancelled && extra > 0 {
                    downstreamDemand += extra
                }
            }

            if !cancelled && bufferHead == buffer.count && finishedCount == totalCount {
                cancelled = true
                draining = false
                let ds = downstream.take()
                let subs = takeAllSubscriptionsLocked()
                buffer.removeAll(keepingCapacity: false)
                bufferHead = 0
                lock.unlock()
                for sub in subs {
                    sub.cancel()
                }
                downstreamLock.lock()
                ds?.receive(completion: .finished)
                downstreamLock.unlock()
                return
            }

            if !cancelled && bufferHead == buffer.count && downstreamDemand > 0 {
                var requests: [(Subscription, Subscribers.Demand)] = []
                for i in 0..<totalCount {
                    guard !finished[i], let sub = subscriptions[i] else { continue }
                    if downstreamDemand == .unlimited {
                        if pending[i] != .unlimited {
                            pending[i] = .unlimited
                            requests.append((sub, .unlimited))
                        }
                    } else if pending[i] != .unlimited {
                        let need = downstreamDemand.max ?? 0
                        let have = pending[i].max ?? 0
                        if need > have {
                            let delta = Subscribers.Demand.max(need - have)
                            pending[i] += delta
                            requests.append((sub, delta))
                        }
                    }
                }
                if !requests.isEmpty {
                    lock.unlock()
                    for (sub, delta) in requests {
                        sub.request(delta)
                    }
                    lock.lock()
                    continue
                }
            }

            draining = false
            lock.unlock()
            return
        }
    }

    fileprivate func receiveSubscription(_ subscription: Subscription, at index: Int) {
        lock.lock()
        if cancelled || subscriptions[index] != nil || finished[index] {
            lock.unlock()
            subscription.cancel()
            return
        }
        subscriptions[index] = subscription
        var toRequest: Subscribers.Demand = .none
        if bufferHead == buffer.count && downstreamDemand > 0 {
            pending[index] = downstreamDemand
            toRequest = downstreamDemand
        }
        lock.unlock()
        if toRequest > 0 {
            subscription.request(toRequest)
        }
    }

    fileprivate func receive(_ input: Downstream.Input, at index: Int) -> Subscribers.Demand {
        lock.lock()
        if cancelled || finished[index] {
            lock.unlock()
            return .none
        }
        if pending[index] != .unlimited && pending[index] > 0 {
            pending[index] -= 1
        }
        buffer.append(input)
        drainAndRequestLocked()
        return .none
    }

    fileprivate func receiveCompletion(
        _ completion: Subscribers.Completion<Downstream.Failure>,
        at index: Int
    ) {
        lock.lock()
        if cancelled || finished[index] {
            lock.unlock()
            return
        }
        switch completion {
        case .finished:
            finished[index] = true
            subscriptions[index] = nil
            finishedCount += 1
            if finishedCount == totalCount && bufferHead == buffer.count && !draining {
                cancelled = true
                let ds = downstream.take()
                buffer.removeAll(keepingCapacity: false)
                bufferHead = 0
                lock.unlock()
                downstreamLock.lock()
                ds?.receive(completion: .finished)
                downstreamLock.unlock()
            } else {
                lock.unlock()
            }
        case .failure(let error):
            cancelled = true
            finished[index] = true
            subscriptions[index] = nil
            let subs = takeAllSubscriptionsLocked()
            let ds = downstream.take()
            buffer.removeAll(keepingCapacity: false)
            bufferHead = 0
            lock.unlock()
            for sub in subs {
                sub.cancel()
            }
            downstreamLock.lock()
            ds?.receive(completion: .failure(error))
            downstreamLock.unlock()
        }
    }

    struct Side: Subscriber {
        typealias Input = Downstream.Input
        typealias Failure = Downstream.Failure
        let combineIdentifier = CombineIdentifier()
        let parent: MergeInner
        let index: Int

        func receive(subscription: Subscription) {
            parent.receiveSubscription(subscription, at: index)
        }

        func receive(_ input: Downstream.Input) -> Subscribers.Demand {
            return parent.receive(input, at: index)
        }

        func receive(completion: Subscribers.Completion<Downstream.Failure>) {
            parent.receiveCompletion(completion, at: index)
        }
    }
}

// MARK: - Publishers.Merge .. Publishers.Merge8 & Publishers.MergeMany

extension Publishers {

    public struct Merge<A, B>: Publisher
        where A: Publisher, B: Publisher,
              A.Failure == B.Failure, A.Output == B.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B

        public init(_ a: A, _ b: B) {
            self.a = a
            self.b = b
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, B.Failure == S.Failure, B.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 2)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
        }

        public func merge<P>(with other: P) -> Publishers.Merge3<A, B, P>
            where P: Publisher, B.Failure == P.Failure, B.Output == P.Output
        {
            return Publishers.Merge3(a, b, other)
        }

        public func merge<Z, Y>(with z: Z, _ y: Y) -> Publishers.Merge4<A, B, Z, Y>
            where Z: Publisher, Y: Publisher,
                  B.Failure == Z.Failure, B.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output
        {
            return Publishers.Merge4(a, b, z, y)
        }

        public func merge<Z, Y, X>(with z: Z, _ y: Y, _ x: X) -> Publishers.Merge5<A, B, Z, Y, X>
            where Z: Publisher, Y: Publisher, X: Publisher,
                  B.Failure == Z.Failure, B.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output
        {
            return Publishers.Merge5(a, b, z, y, x)
        }

        public func merge<Z, Y, X, W>(
            with z: Z, _ y: Y, _ x: X, _ w: W
        ) -> Publishers.Merge6<A, B, Z, Y, X, W>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher,
                  B.Failure == Z.Failure, B.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output
        {
            return Publishers.Merge6(a, b, z, y, x, w)
        }

        public func merge<Z, Y, X, W, V>(
            with z: Z, _ y: Y, _ x: X, _ w: W, _ v: V
        ) -> Publishers.Merge7<A, B, Z, Y, X, W, V>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher, V: Publisher,
                  B.Failure == Z.Failure, B.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output,
                  W.Failure == V.Failure, W.Output == V.Output
        {
            return Publishers.Merge7(a, b, z, y, x, w, v)
        }

        public func merge<Z, Y, X, W, V, U>(
            with z: Z, _ y: Y, _ x: X, _ w: W, _ v: V, _ u: U
        ) -> Publishers.Merge8<A, B, Z, Y, X, W, V, U>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher, V: Publisher, U: Publisher,
                  B.Failure == Z.Failure, B.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output,
                  W.Failure == V.Failure, W.Output == V.Output,
                  V.Failure == U.Failure, V.Output == U.Output
        {
            return Publishers.Merge8(a, b, z, y, x, w, v, u)
        }
    }

    public struct Merge3<A, B, C>: Publisher
        where A: Publisher, B: Publisher, C: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C

        public init(_ a: A, _ b: B, _ c: C) {
            self.a = a
            self.b = b
            self.c = c
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, C.Failure == S.Failure, C.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 3)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
        }

        public func merge<P>(with other: P) -> Publishers.Merge4<A, B, C, P>
            where P: Publisher, C.Failure == P.Failure, C.Output == P.Output
        {
            return Publishers.Merge4(a, b, c, other)
        }

        public func merge<Z, Y>(with z: Z, _ y: Y) -> Publishers.Merge5<A, B, C, Z, Y>
            where Z: Publisher, Y: Publisher,
                  C.Failure == Z.Failure, C.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output
        {
            return Publishers.Merge5(a, b, c, z, y)
        }

        public func merge<Z, Y, X>(with z: Z, _ y: Y, _ x: X) -> Publishers.Merge6<A, B, C, Z, Y, X>
            where Z: Publisher, Y: Publisher, X: Publisher,
                  C.Failure == Z.Failure, C.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output
        {
            return Publishers.Merge6(a, b, c, z, y, x)
        }

        public func merge<Z, Y, X, W>(
            with z: Z, _ y: Y, _ x: X, _ w: W
        ) -> Publishers.Merge7<A, B, C, Z, Y, X, W>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher,
                  C.Failure == Z.Failure, C.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output
        {
            return Publishers.Merge7(a, b, c, z, y, x, w)
        }

        public func merge<Z, Y, X, W, V>(
            with z: Z, _ y: Y, _ x: X, _ w: W, _ v: V
        ) -> Publishers.Merge8<A, B, C, Z, Y, X, W, V>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher, V: Publisher,
                  C.Failure == Z.Failure, C.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output,
                  W.Failure == V.Failure, W.Output == V.Output
        {
            return Publishers.Merge8(a, b, c, z, y, x, w, v)
        }
    }

    public struct Merge4<A, B, C, D>: Publisher
        where A: Publisher, B: Publisher, C: Publisher, D: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C
        public let d: D

        public init(_ a: A, _ b: B, _ c: C, _ d: D) {
            self.a = a
            self.b = b
            self.c = c
            self.d = d
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, D.Failure == S.Failure, D.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 4)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
            d.subscribe(inner.makeSide(index: 3))
        }

        public func merge<P>(with other: P) -> Publishers.Merge5<A, B, C, D, P>
            where P: Publisher, D.Failure == P.Failure, D.Output == P.Output
        {
            return Publishers.Merge5(a, b, c, d, other)
        }

        public func merge<Z, Y>(with z: Z, _ y: Y) -> Publishers.Merge6<A, B, C, D, Z, Y>
            where Z: Publisher, Y: Publisher,
                  D.Failure == Z.Failure, D.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output
        {
            return Publishers.Merge6(a, b, c, d, z, y)
        }

        public func merge<Z, Y, X>(
            with z: Z, _ y: Y, _ x: X
        ) -> Publishers.Merge7<A, B, C, D, Z, Y, X>
            where Z: Publisher, Y: Publisher, X: Publisher,
                  D.Failure == Z.Failure, D.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output
        {
            return Publishers.Merge7(a, b, c, d, z, y, x)
        }

        public func merge<Z, Y, X, W>(
            with z: Z, _ y: Y, _ x: X, _ w: W
        ) -> Publishers.Merge8<A, B, C, D, Z, Y, X, W>
            where Z: Publisher, Y: Publisher, X: Publisher, W: Publisher,
                  D.Failure == Z.Failure, D.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output,
                  X.Failure == W.Failure, X.Output == W.Output
        {
            return Publishers.Merge8(a, b, c, d, z, y, x, w)
        }
    }

    public struct Merge5<A, B, C, D, E>: Publisher
        where A: Publisher, B: Publisher, C: Publisher, D: Publisher, E: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C
        public let d: D
        public let e: E

        public init(_ a: A, _ b: B, _ c: C, _ d: D, _ e: E) {
            self.a = a
            self.b = b
            self.c = c
            self.d = d
            self.e = e
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, E.Failure == S.Failure, E.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 5)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
            d.subscribe(inner.makeSide(index: 3))
            e.subscribe(inner.makeSide(index: 4))
        }

        public func merge<P>(with other: P) -> Publishers.Merge6<A, B, C, D, E, P>
            where P: Publisher, E.Failure == P.Failure, E.Output == P.Output
        {
            return Publishers.Merge6(a, b, c, d, e, other)
        }

        public func merge<Z, Y>(with z: Z, _ y: Y) -> Publishers.Merge7<A, B, C, D, E, Z, Y>
            where Z: Publisher, Y: Publisher,
                  E.Failure == Z.Failure, E.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output
        {
            return Publishers.Merge7(a, b, c, d, e, z, y)
        }

        public func merge<Z, Y, X>(
            with z: Z, _ y: Y, _ x: X
        ) -> Publishers.Merge8<A, B, C, D, E, Z, Y, X>
            where Z: Publisher, Y: Publisher, X: Publisher,
                  E.Failure == Z.Failure, E.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output,
                  Y.Failure == X.Failure, Y.Output == X.Output
        {
            return Publishers.Merge8(a, b, c, d, e, z, y, x)
        }
    }

    public struct Merge6<A, B, C, D, E, F>: Publisher
        where A: Publisher, B: Publisher, C: Publisher, D: Publisher, E: Publisher, F: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C
        public let d: D
        public let e: E
        public let f: F

        public init(_ a: A, _ b: B, _ c: C, _ d: D, _ e: E, _ f: F) {
            self.a = a
            self.b = b
            self.c = c
            self.d = d
            self.e = e
            self.f = f
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, F.Failure == S.Failure, F.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 6)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
            d.subscribe(inner.makeSide(index: 3))
            e.subscribe(inner.makeSide(index: 4))
            f.subscribe(inner.makeSide(index: 5))
        }

        public func merge<P>(with other: P) -> Publishers.Merge7<A, B, C, D, E, F, P>
            where P: Publisher, F.Failure == P.Failure, F.Output == P.Output
        {
            return Publishers.Merge7(a, b, c, d, e, f, other)
        }

        public func merge<Z, Y>(with z: Z, _ y: Y) -> Publishers.Merge8<A, B, C, D, E, F, Z, Y>
            where Z: Publisher, Y: Publisher,
                  F.Failure == Z.Failure, F.Output == Z.Output,
                  Z.Failure == Y.Failure, Z.Output == Y.Output
        {
            return Publishers.Merge8(a, b, c, d, e, f, z, y)
        }
    }

    public struct Merge7<A, B, C, D, E, F, G>: Publisher
        where A: Publisher, B: Publisher, C: Publisher, D: Publisher,
              E: Publisher, F: Publisher, G: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output,
              F.Failure == G.Failure, F.Output == G.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C
        public let d: D
        public let e: E
        public let f: F
        public let g: G

        public init(_ a: A, _ b: B, _ c: C, _ d: D, _ e: E, _ f: F, _ g: G) {
            self.a = a
            self.b = b
            self.c = c
            self.d = d
            self.e = e
            self.f = f
            self.g = g
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, G.Failure == S.Failure, G.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 7)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
            d.subscribe(inner.makeSide(index: 3))
            e.subscribe(inner.makeSide(index: 4))
            f.subscribe(inner.makeSide(index: 5))
            g.subscribe(inner.makeSide(index: 6))
        }

        public func merge<P>(with other: P) -> Publishers.Merge8<A, B, C, D, E, F, G, P>
            where P: Publisher, G.Failure == P.Failure, G.Output == P.Output
        {
            return Publishers.Merge8(a, b, c, d, e, f, g, other)
        }
    }

    public struct Merge8<A, B, C, D, E, F, G, H>: Publisher
        where A: Publisher, B: Publisher, C: Publisher, D: Publisher,
              E: Publisher, F: Publisher, G: Publisher, H: Publisher,
              A.Failure == B.Failure, A.Output == B.Output,
              B.Failure == C.Failure, B.Output == C.Output,
              C.Failure == D.Failure, C.Output == D.Output,
              D.Failure == E.Failure, D.Output == E.Output,
              E.Failure == F.Failure, E.Output == F.Output,
              F.Failure == G.Failure, F.Output == G.Output,
              G.Failure == H.Failure, G.Output == H.Output
    {
        public typealias Output = A.Output
        public typealias Failure = A.Failure

        public let a: A
        public let b: B
        public let c: C
        public let d: D
        public let e: E
        public let f: F
        public let g: G
        public let h: H

        public init(_ a: A, _ b: B, _ c: C, _ d: D, _ e: E, _ f: F, _ g: G, _ h: H) {
            self.a = a
            self.b = b
            self.c = c
            self.d = d
            self.e = e
            self.f = f
            self.g = g
            self.h = h
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, H.Failure == S.Failure, H.Output == S.Input
        {
            let inner = MergeInner(downstream: subscriber, count: 8)
            subscriber.receive(subscription: inner)
            a.subscribe(inner.makeSide(index: 0))
            b.subscribe(inner.makeSide(index: 1))
            c.subscribe(inner.makeSide(index: 2))
            d.subscribe(inner.makeSide(index: 3))
            e.subscribe(inner.makeSide(index: 4))
            f.subscribe(inner.makeSide(index: 5))
            g.subscribe(inner.makeSide(index: 6))
            h.subscribe(inner.makeSide(index: 7))
        }
    }

    public struct MergeMany<Upstream>: Publisher where Upstream: Publisher {
        public typealias Output = Upstream.Output
        public typealias Failure = Upstream.Failure

        public let publishers: [Upstream]

        public init(_ upstream: Upstream...) {
            self.publishers = upstream
        }

        public init<S>(_ upstream: S) where Upstream == S.Element, S: Swift.Sequence {
            self.publishers = Array(upstream)
        }

        public func receive<S>(subscriber: S)
            where S: Subscriber, Upstream.Failure == S.Failure, Upstream.Output == S.Input
        {
            if publishers.isEmpty {
                subscriber.receive(subscription: Subscriptions.empty)
                subscriber.receive(completion: .finished)
                return
            }
            let inner = MergeInner(downstream: subscriber, count: publishers.count)
            subscriber.receive(subscription: inner)
            for (index, upstream) in publishers.enumerated() {
                upstream.subscribe(inner.makeSide(index: index))
            }
        }

        public func merge(with other: Upstream) -> Publishers.MergeMany<Upstream> {
            return Publishers.MergeMany(publishers + [other])
        }
    }
}

// MARK: - Equatable Conformances

extension Publishers.Merge: Equatable where A: Equatable, B: Equatable {
    public static func == (lhs: Publishers.Merge<A, B>, rhs: Publishers.Merge<A, B>) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b
    }
}

extension Publishers.Merge3: Equatable where A: Equatable, B: Equatable, C: Equatable {
    public static func == (
        lhs: Publishers.Merge3<A, B, C>,
        rhs: Publishers.Merge3<A, B, C>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c
    }
}

extension Publishers.Merge4: Equatable
    where A: Equatable, B: Equatable, C: Equatable, D: Equatable
{
    public static func == (
        lhs: Publishers.Merge4<A, B, C, D>,
        rhs: Publishers.Merge4<A, B, C, D>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c && lhs.d == rhs.d
    }
}

extension Publishers.Merge5: Equatable
    where A: Equatable, B: Equatable, C: Equatable, D: Equatable, E: Equatable
{
    public static func == (
        lhs: Publishers.Merge5<A, B, C, D, E>,
        rhs: Publishers.Merge5<A, B, C, D, E>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c && lhs.d == rhs.d
            && lhs.e == rhs.e
    }
}

extension Publishers.Merge6: Equatable
    where A: Equatable, B: Equatable, C: Equatable, D: Equatable, E: Equatable, F: Equatable
{
    public static func == (
        lhs: Publishers.Merge6<A, B, C, D, E, F>,
        rhs: Publishers.Merge6<A, B, C, D, E, F>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c && lhs.d == rhs.d
            && lhs.e == rhs.e && lhs.f == rhs.f
    }
}

extension Publishers.Merge7: Equatable
    where A: Equatable, B: Equatable, C: Equatable, D: Equatable,
          E: Equatable, F: Equatable, G: Equatable
{
    public static func == (
        lhs: Publishers.Merge7<A, B, C, D, E, F, G>,
        rhs: Publishers.Merge7<A, B, C, D, E, F, G>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c && lhs.d == rhs.d
            && lhs.e == rhs.e && lhs.f == rhs.f && lhs.g == rhs.g
    }
}

extension Publishers.Merge8: Equatable
    where A: Equatable, B: Equatable, C: Equatable, D: Equatable,
          E: Equatable, F: Equatable, G: Equatable, H: Equatable
{
    public static func == (
        lhs: Publishers.Merge8<A, B, C, D, E, F, G, H>,
        rhs: Publishers.Merge8<A, B, C, D, E, F, G, H>
    ) -> Bool {
        return lhs.a == rhs.a && lhs.b == rhs.b && lhs.c == rhs.c && lhs.d == rhs.d
            && lhs.e == rhs.e && lhs.f == rhs.f && lhs.g == rhs.g && lhs.h == rhs.h
    }
}

extension Publishers.MergeMany: Equatable where Upstream: Equatable {
    public static func == (
        lhs: Publishers.MergeMany<Upstream>,
        rhs: Publishers.MergeMany<Upstream>
    ) -> Bool {
        return lhs.publishers == rhs.publishers
    }
}
