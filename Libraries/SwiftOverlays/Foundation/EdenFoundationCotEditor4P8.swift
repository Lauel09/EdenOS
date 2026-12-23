// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation Swift overlay additions for CotEditor 7.2.1
// (APP-COTEDITOR-SWIFT-FOUNDATION-4: 46 NotificationCenter Async/MainActor
// Messages + AsyncSequence + Combine Publisher symbols).
// Compiled with -frontend -O -parse-as-library -enable-library-evolution
// -module-name Foundation -import-underlying-module -I "$swift_sys"
// -I "$combine_mod" -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
// alongside EdenFoundationCotEditor1P8.swift, EdenFoundationCotEditor2P8.swift,
// EdenFoundationCotEditor3P8.swift, and EdenFoundationOverlayP7.swift.

@_exported import Foundation
import Combine
import Darwin

// MARK: - Group 1: NotificationCenter.Notifications (AsyncSequence, 7 symbols)

extension NotificationCenter {
  public func notifications(
    named name: Notification.Name,
    object: AnyObject? = nil
  ) -> NotificationCenter.Notifications {
    return Notifications(center: self, name: name, object: object)
  }

  public final class Notifications : AsyncSequence, @unchecked Sendable {
    public typealias Element = Notification
    public typealias AsyncIterator = Iterator

    private let _center: NotificationCenter
    private let _name: Notification.Name
    private let _object: AnyObject?
    private var _lock = pthread_mutex_t()
    private var _token: NSObjectProtocol?
    private var _continuation: AsyncStream<Notification>.Continuation?
    private var _stream: AsyncStream<Notification>!

    internal init(center: NotificationCenter, name: Notification.Name, object: AnyObject?) {
      self._center = center
      self._name = name
      self._object = object
      pthread_mutex_init(&_lock, nil)

      var capturedCont: AsyncStream<Notification>.Continuation?
      let stream = AsyncStream<Notification> { cont in
        capturedCont = cont
      }
      self._stream = stream
      self._continuation = capturedCont

      let tok = center.addObserver(forName: name, object: object, queue: nil) { notification in
        capturedCont?.yield(notification)
      }
      self._token = tok

      capturedCont?.onTermination = { [weak self] _ in
        self?._teardown()
      }
    }

    private func _teardown() {
      pthread_mutex_lock(&_lock)
      let tok = _token
      _token = nil
      let cont = _continuation
      _continuation = nil
      pthread_mutex_unlock(&_lock)
      if let tok = tok {
        _center.removeObserver(tok)
      }
      cont?.finish()
    }

    deinit {
      _teardown()
      pthread_mutex_destroy(&_lock)
    }

    public struct Iterator : AsyncIteratorProtocol {
      public typealias Element = Notification

      internal var _iterator: AsyncStream<Notification>.Iterator
      internal let _owner: Notifications

      internal init(owner: Notifications, iterator: AsyncStream<Notification>.Iterator) {
        self._owner = owner
        self._iterator = iterator
      }

      public mutating func next() async -> Notification? {
        return await _iterator.next()
      }
    }

    public final __consuming func makeAsyncIterator() -> Iterator {
      return Iterator(owner: self, iterator: _stream.makeAsyncIterator())
    }
  }
}

// MARK: - Group 2A: NotificationCenter.Publisher (Combine, 4 symbols)

private final class _EdenNotificationSubscription<S : Combine.Subscriber> : Combine.Subscription
  where S.Input == Notification, S.Failure == Never
{
  private var _lock = pthread_mutex_t()
  private var _subscriber: S?
  private var _center: NotificationCenter?
  private let _name: Notification.Name
  private var _object: AnyObject?
  private var _token: NSObjectProtocol?
  private var _demand: Combine.Subscribers.Demand = .none

  init(
    subscriber: S,
    center: NotificationCenter,
    name: Notification.Name,
    object: AnyObject?
  ) {
    pthread_mutex_init(&_lock, nil)
    self._subscriber = subscriber
    self._center = center
    self._name = name
    self._object = object
  }

  deinit {
    cancel()
    pthread_mutex_destroy(&_lock)
  }

  func request(_ newDemand: Combine.Subscribers.Demand) {
    guard newDemand > .none else { return }
    pthread_mutex_lock(&_lock)
    guard _subscriber != nil, let center = _center else {
      pthread_mutex_unlock(&_lock)
      return
    }
    _demand += newDemand
    let needsRegister = (_token == nil)
    let name = _name
    let obj = _object
    pthread_mutex_unlock(&_lock)

    if needsRegister {
      let tok = center.addObserver(forName: name, object: obj, queue: nil) { [weak self] notif in
        self?._deliver(notif)
      }
      pthread_mutex_lock(&_lock)
      if _subscriber == nil {
        pthread_mutex_unlock(&_lock)
        center.removeObserver(tok)
      } else if _token == nil {
        _token = tok
        pthread_mutex_unlock(&_lock)
      } else {
        pthread_mutex_unlock(&_lock)
        center.removeObserver(tok)
      }
    }
  }

  private func _deliver(_ notification: Notification) {
    pthread_mutex_lock(&_lock)
    guard let sub = _subscriber, _demand > .none else {
      pthread_mutex_unlock(&_lock)
      return
    }
    _demand -= 1
    pthread_mutex_unlock(&_lock)

    let additional = sub.receive(notification)
    if additional > .none {
      pthread_mutex_lock(&_lock)
      if _subscriber != nil {
        _demand += additional
      }
      pthread_mutex_unlock(&_lock)
    }
  }

  func cancel() {
    pthread_mutex_lock(&_lock)
    _subscriber = nil
    let tok = _token
    _token = nil
    let center = _center
    _center = nil
    _object = nil
    _demand = .none
    pthread_mutex_unlock(&_lock)
    if let tok = tok, let center = center {
      center.removeObserver(tok)
    }
  }
}

extension NotificationCenter {
  public func publisher(
    for name: Notification.Name,
    object: AnyObject? = nil
  ) -> NotificationCenter.Publisher {
    return Publisher(center: self, name: name, object: object)
  }

  public struct Publisher : Combine.Publisher, Equatable {
    public typealias Output = Notification
    public typealias Failure = Never

    public let center: NotificationCenter
    public let name: Notification.Name
    public let object: AnyObject?

    public init(center: NotificationCenter, name: Notification.Name, object: AnyObject? = nil) {
      self.center = center
      self.name = name
      self.object = object
    }

    public func receive<S : Combine.Subscriber>(subscriber: S)
      where S.Input == Notification, S.Failure == Never
    {
      let sub = _EdenNotificationSubscription(
        subscriber: subscriber,
        center: center,
        name: name,
        object: object
      )
      subscriber.receive(subscription: sub)
    }

    public static func == (lhs: NotificationCenter.Publisher, rhs: NotificationCenter.Publisher) -> Bool {
      return lhs.center === rhs.center && lhs.name == rhs.name && lhs.object === rhs.object
    }
  }
}

// MARK: - Group 2B: _KeyValueCodingAndObservingPublishing & KeyValueObservingPublisher (4 symbols)

public protocol _KeyValueCodingAndObservingPublishing {}

extension NSObject : _KeyValueCodingAndObservingPublishing {}

extension _KeyValueCodingAndObservingPublishing where Self : NSObject {
  public func publisher<Value>(
    for keyPath: KeyPath<Self, Value>,
    options: NSKeyValueObservingOptions = [.initial, .new]
  ) -> NSObject.KeyValueObservingPublisher<Self, Value> {
    return NSObject.KeyValueObservingPublisher(object: self, keyPath: keyPath, options: options)
  }
}

private final class _EdenKVOSubscription<
  Subject : NSObject,
  Value,
  S : Combine.Subscriber
> : Combine.Subscription where S.Input == Value, S.Failure == Never {
  private var _lock = pthread_mutex_t()
  private var _subscriber: S?
  private var _object: Subject?
  private let _keyPath: KeyPath<Subject, Value>
  private let _options: NSKeyValueObservingOptions
  private var _observation: NSKeyValueObservation?
  private var _started: Bool = false
  private var _demand: Combine.Subscribers.Demand = .none

  init(
    subscriber: S,
    object: Subject,
    keyPath: KeyPath<Subject, Value>,
    options: NSKeyValueObservingOptions
  ) {
    pthread_mutex_init(&_lock, nil)
    self._subscriber = subscriber
    self._object = object
    self._keyPath = keyPath
    self._options = options
  }

  deinit {
    cancel()
    pthread_mutex_destroy(&_lock)
  }

  func request(_ newDemand: Combine.Subscribers.Demand) {
    guard newDemand > .none else { return }
    pthread_mutex_lock(&_lock)
    guard _subscriber != nil, let obj = _object else {
      pthread_mutex_unlock(&_lock)
      return
    }
    _demand += newDemand
    let shouldStart = !_started
    _started = true
    let kp = _keyPath
    let opts = _options
    pthread_mutex_unlock(&_lock)

    if shouldStart {
      let obs = obj.observe(kp, options: opts) { [weak self] target, change in
        guard let self = self else { return }
        let val: Value = change.newValue ?? target[keyPath: kp]
        self._deliver(val)
      }
      pthread_mutex_lock(&_lock)
      if _subscriber == nil {
        pthread_mutex_unlock(&_lock)
        obs.invalidate()
      } else {
        _observation = obs
        pthread_mutex_unlock(&_lock)
      }
    }
  }

  private func _deliver(_ value: Value) {
    pthread_mutex_lock(&_lock)
    guard let sub = _subscriber, _demand > .none else {
      pthread_mutex_unlock(&_lock)
      return
    }
    _demand -= 1
    pthread_mutex_unlock(&_lock)

    let additional = sub.receive(value)
    if additional > .none {
      pthread_mutex_lock(&_lock)
      if _subscriber != nil {
        _demand += additional
      }
      pthread_mutex_unlock(&_lock)
    }
  }

  func cancel() {
    pthread_mutex_lock(&_lock)
    _subscriber = nil
    let obs = _observation
    _observation = nil
    _object = nil
    _demand = .none
    pthread_mutex_unlock(&_lock)
    obs?.invalidate()
  }
}

extension NSObject {
  public struct KeyValueObservingPublisher<Subject : NSObject, Value> : Equatable {
    public let object: Subject
    public let keyPath: KeyPath<Subject, Value>
    public let options: NSKeyValueObservingOptions

    public init(
      object: Subject,
      keyPath: KeyPath<Subject, Value>,
      options: NSKeyValueObservingOptions
    ) {
      self.object = object
      self.keyPath = keyPath
      self.options = options
    }

    public static func == (
      lhs: NSObject.KeyValueObservingPublisher<Subject, Value>,
      rhs: NSObject.KeyValueObservingPublisher<Subject, Value>
    ) -> Bool {
      return lhs.object === rhs.object
        && lhs.keyPath == rhs.keyPath
        && lhs.options == rhs.options
    }
  }
}

extension NSObject.KeyValueObservingPublisher : Combine.Publisher {
  public typealias Output = Value
  public typealias Failure = Never

  public func receive<S : Combine.Subscriber>(subscriber: S)
    where S.Input == Value, S.Failure == Never
  {
    let sub = _EdenKVOSubscription(
      subscriber: subscriber,
      object: object,
      keyPath: keyPath,
      options: options
    )
    subscriber.receive(subscription: sub)
  }
}

extension NSObject.KeyValueObservingPublisher {
  public func didChange() -> Combine.Publishers.Map<NSObject.KeyValueObservingPublisher<Subject, Value>, Void> {
    return map { _ in () }
  }
}

// MARK: - Group 3: Typed NotificationCenter Messages (31 symbols)

private let _edenTypedMessageBoxKey = "__eden_nc_typed_message_box__"

private final class _EdenTypedMessageBox : NSObject {
  let value: Any
  init(_ value: Any) {
    self.value = value
    super.init()
  }
}

private var _edenObsTokenLock: pthread_mutex_t = {
  var m = pthread_mutex_t()
  pthread_mutex_init(&m, nil)
  return m
}()
private var _edenObsTokenNextId: UInt64 = 1
private var _edenObsTokenTable: [UInt64: (NotificationCenter, NSObjectProtocol)] = [:]

private func _edenRegisterObsToken(
  center: NotificationCenter,
  observer: NSObjectProtocol
) -> NotificationCenter.ObservationToken {
  pthread_mutex_lock(&_edenObsTokenLock)
  let id = _edenObsTokenNextId
  _edenObsTokenNextId += 1
  _edenObsTokenTable[id] = (center, observer)
  pthread_mutex_unlock(&_edenObsTokenLock)
  return NotificationCenter.ObservationToken(_id: id)
}

private func _edenRemoveObsToken(_ token: NotificationCenter.ObservationToken, from center: NotificationCenter) {
  pthread_mutex_lock(&_edenObsTokenLock)
  let entry = _edenObsTokenTable.removeValue(forKey: token._id)
  pthread_mutex_unlock(&_edenObsTokenLock)
  if let (registeredCenter, obs) = entry {
    registeredCenter.removeObserver(obs)
  } else {
    _ = center
  }
}

extension NotificationCenter {
  public protocol AsyncMessage : Sendable {
    associatedtype Subject
    static var name: Notification.Name { get }
    static func makeMessage(_ notification: Notification) -> Self?
    static func makeNotification(_ message: Self) -> Notification
  }

  public protocol MainActorMessage : SendableMetatype {
    associatedtype Subject
    static var name: Notification.Name { get }
    @MainActor static func makeMessage(_ notification: Notification) -> Self?
    @MainActor static func makeNotification(_ message: Self) -> Notification
  }

  public protocol MessageIdentifier {
    associatedtype MessageType
  }

  public struct BaseMessageIdentifier<MessageType> : NotificationCenter.MessageIdentifier, Sendable {
    public init() where MessageType : NotificationCenter.MainActorMessage {}
    public init() where MessageType : NotificationCenter.AsyncMessage {}
  }

  public struct ObservationToken : Hashable, Sendable {
    internal let _id: UInt64

    internal init(_id: UInt64) {
      self._id = _id
    }

    public static func == (a: NotificationCenter.ObservationToken, b: NotificationCenter.ObservationToken) -> Bool {
      return a._id == b._id
    }

    public func hash(into hasher: inout Hasher) {
      hasher.combine(_id)
    }
  }
}

extension NotificationCenter.AsyncMessage {
  public static var name: Notification.Name {
    return Notification.Name(String(reflecting: Self.self))
  }

  public static func makeMessage(_ notification: Notification) -> Self? {
    return nil
  }

  public static func makeNotification(_ message: Self) -> Notification {
    return Notification(name: Self.name, object: nil, userInfo: nil)
  }
}

extension NotificationCenter.MainActorMessage {
  public static var name: Notification.Name {
    return Notification.Name(String(reflecting: Self.self))
  }

  @MainActor public static func makeMessage(_ notification: Notification) -> Self? {
    return nil
  }

  @MainActor public static func makeNotification(_ message: Self) -> Notification {
    return Notification(name: Self.name, object: nil, userInfo: nil)
  }
}

private func _edenExtractMainActorMessage<Message : NotificationCenter.MainActorMessage>(
  _ notification: Notification,
  as type: Message.Type
) -> Message? {
  if let box = notification.userInfo?[_edenTypedMessageBoxKey] as? _EdenTypedMessageBox,
     let msg = box.value as? Message {
    return msg
  }
  return MainActor.assumeIsolated {
    Message.makeMessage(notification)
  }
}

private func _edenExtractAsyncMessage<Message : NotificationCenter.AsyncMessage>(
  _ notification: Notification,
  as type: Message.Type
) -> Message? {
  if let box = notification.userInfo?[_edenTypedMessageBoxKey] as? _EdenTypedMessageBox,
     let msg = box.value as? Message {
    return msg
  }
  return Message.makeMessage(notification)
}

extension NotificationCenter {
  public func removeObserver(_ token: NotificationCenter.ObservationToken) {
    _edenRemoveObsToken(token, from: self)
  }

  // MainActorMessage observers (3 overloads)
  public func addObserver<Identifier, Message>(
    of subject: Message.Subject,
    for identifier: Identifier,
    using observer: @escaping @MainActor (Message) -> Void
  ) -> NotificationCenter.ObservationToken
    where Identifier : NotificationCenter.MessageIdentifier,
          Message : NotificationCenter.MainActorMessage,
          Message == Identifier.MessageType,
          Message.Subject : AnyObject
  {
    _ = identifier
    let tok = self.addObserver(forName: Message.name, object: subject, queue: nil) { notification in
      if Thread.isMainThread {
        MainActor.assumeIsolated {
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      } else {
        Task { @MainActor in
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  public func addObserver<Identifier, Message>(
    of subject: Message.Subject.Type,
    for identifier: Identifier,
    using observer: @escaping @MainActor (Message) -> Void
  ) -> NotificationCenter.ObservationToken
    where Identifier : NotificationCenter.MessageIdentifier,
          Message : NotificationCenter.MainActorMessage,
          Message == Identifier.MessageType
  {
    _ = subject
    _ = identifier
    let tok = self.addObserver(forName: Message.name, object: nil, queue: nil) { notification in
      if let obj = notification.object, !(obj is Message.Subject) {
        return
      }
      if Thread.isMainThread {
        MainActor.assumeIsolated {
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      } else {
        Task { @MainActor in
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  public func addObserver<Message>(
    of subject: Message.Subject? = nil,
    for messageType: Message.Type,
    using observer: @escaping @MainActor (Message) -> Void
  ) -> NotificationCenter.ObservationToken
    where Message : NotificationCenter.MainActorMessage,
          Message.Subject : AnyObject
  {
    _ = messageType
    let tok = self.addObserver(forName: Message.name, object: subject, queue: nil) { notification in
      if subject == nil, let obj = notification.object, !(obj is Message.Subject) {
        return
      }
      if Thread.isMainThread {
        MainActor.assumeIsolated {
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      } else {
        Task { @MainActor in
          if let msg = _edenExtractMainActorMessage(notification, as: Message.self) {
            observer(msg)
          }
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  // MainActorMessage post (2 overloads)
  @MainActor
  public func post<Message>(_ message: Message, subject: Message.Subject)
    where Message : NotificationCenter.MainActorMessage,
          Message.Subject : AnyObject
  {
    var notif = Message.makeNotification(message)
    if notif.object == nil {
      notif.object = subject
    }
    var ui = notif.userInfo ?? [:]
    ui[_edenTypedMessageBoxKey] = _EdenTypedMessageBox(message)
    notif.userInfo = ui
    self.post(notif)
  }

  @MainActor
  public func post<Message>(_ message: Message)
    where Message : NotificationCenter.MainActorMessage
  {
    var notif = Message.makeNotification(message)
    var ui = notif.userInfo ?? [:]
    ui[_edenTypedMessageBoxKey] = _EdenTypedMessageBox(message)
    notif.userInfo = ui
    self.post(notif)
  }

  // AsyncMessage observers (3 overloads)
  public func addObserver<Identifier, Message>(
    of subject: Message.Subject,
    for identifier: Identifier,
    using observer: @escaping @Sendable (Message) async -> Void
  ) -> NotificationCenter.ObservationToken
    where Identifier : NotificationCenter.MessageIdentifier,
          Message : NotificationCenter.AsyncMessage,
          Message == Identifier.MessageType,
          Message.Subject : AnyObject
  {
    _ = identifier
    let tok = self.addObserver(forName: Message.name, object: subject, queue: nil) { notification in
      if let msg = _edenExtractAsyncMessage(notification, as: Message.self) {
        Task {
          await observer(msg)
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  public func addObserver<Identifier, Message>(
    of subject: Message.Subject.Type,
    for identifier: Identifier,
    using observer: @escaping @Sendable (Message) async -> Void
  ) -> NotificationCenter.ObservationToken
    where Identifier : NotificationCenter.MessageIdentifier,
          Message : NotificationCenter.AsyncMessage,
          Message == Identifier.MessageType
  {
    _ = subject
    _ = identifier
    let tok = self.addObserver(forName: Message.name, object: nil, queue: nil) { notification in
      if let obj = notification.object, !(obj is Message.Subject) {
        return
      }
      if let msg = _edenExtractAsyncMessage(notification, as: Message.self) {
        Task {
          await observer(msg)
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  public func addObserver<Message>(
    of subject: Message.Subject? = nil,
    for messageType: Message.Type,
    using observer: @escaping @Sendable (Message) async -> Void
  ) -> NotificationCenter.ObservationToken
    where Message : NotificationCenter.AsyncMessage,
          Message.Subject : AnyObject
  {
    _ = messageType
    let tok = self.addObserver(forName: Message.name, object: subject, queue: nil) { notification in
      if subject == nil, let obj = notification.object, !(obj is Message.Subject) {
        return
      }
      if let msg = _edenExtractAsyncMessage(notification, as: Message.self) {
        Task {
          await observer(msg)
        }
      }
    }
    return _edenRegisterObsToken(center: self, observer: tok)
  }

  // AsyncMessage post (2 overloads)
  public func post<Message>(_ message: Message, subject: Message.Subject)
    where Message : NotificationCenter.AsyncMessage,
          Message.Subject : AnyObject
  {
    var notif = Message.makeNotification(message)
    if notif.object == nil {
      notif.object = subject
    }
    var ui = notif.userInfo ?? [:]
    ui[_edenTypedMessageBoxKey] = _EdenTypedMessageBox(message)
    notif.userInfo = ui
    self.post(notif)
  }

  public func post<Message>(_ message: Message)
    where Message : NotificationCenter.AsyncMessage
  {
    var notif = Message.makeNotification(message)
    var ui = notif.userInfo ?? [:]
    ui[_edenTypedMessageBoxKey] = _EdenTypedMessageBox(message)
    notif.userInfo = ui
    self.post(notif)
  }
}

// MARK: - Concrete Typed Messages (9 symbols)

extension FileManager {
  public struct UbiquityIdentityDidChangeMessage : NotificationCenter.MainActorMessage, Sendable {
    public typealias Subject = FileManager

    public static var name: Notification.Name {
      return Notification.Name("NSUbiquityIdentityDidChangeNotification")
    }

    public init() {}

    @MainActor
    public static func makeMessage(_ notification: Notification) -> FileManager.UbiquityIdentityDidChangeMessage? {
      guard notification.name == Self.name else { return nil }
      return FileManager.UbiquityIdentityDidChangeMessage()
    }
  }
}

extension UserDefaults {
  public struct DidChangeMessage : NotificationCenter.AsyncMessage {
    public typealias Subject = UserDefaults

    public static var name: Notification.Name {
      return UserDefaults.didChangeNotification
    }

    public init() {}

    public static func makeMessage(_ notification: Notification) -> UserDefaults.DidChangeMessage? {
      guard notification.name == Self.name else { return nil }
      return UserDefaults.DidChangeMessage()
    }
  }
}

extension NSMetadataQuery {
  public struct DidFinishGatheringMessage : NotificationCenter.AsyncMessage {
    public typealias Subject = NSMetadataQuery

    public static var name: Notification.Name {
      return Notification.Name("NSMetadataQueryDidFinishGatheringNotification")
    }

    public init() {}

    public static func makeMessage(_ notification: Notification) -> NSMetadataQuery.DidFinishGatheringMessage? {
      guard notification.name == Self.name else { return nil }
      return NSMetadataQuery.DidFinishGatheringMessage()
    }
  }
}
