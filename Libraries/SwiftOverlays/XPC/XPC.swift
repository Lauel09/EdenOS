// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin XPC Swift overlay for EdenOS (arm64 + x86_64).

@_exported import XPC

@_silgen_name("_eden_xpc_type_activity") private func _eden_xpc_type_activity() -> xpc_type_t
@_silgen_name("_eden_xpc_type_array") private func _eden_xpc_type_array() -> xpc_type_t
@_silgen_name("_eden_xpc_type_bool") private func _eden_xpc_type_bool() -> xpc_type_t
@_silgen_name("_eden_xpc_type_bundle") private func _eden_xpc_type_bundle() -> xpc_type_t
@_silgen_name("_eden_xpc_type_connection") private func _eden_xpc_type_connection() -> xpc_type_t
@_silgen_name("_eden_xpc_type_data") private func _eden_xpc_type_data() -> xpc_type_t
@_silgen_name("_eden_xpc_type_date") private func _eden_xpc_type_date() -> xpc_type_t
@_silgen_name("_eden_xpc_type_dictionary") private func _eden_xpc_type_dictionary() -> xpc_type_t
@_silgen_name("_eden_xpc_type_double") private func _eden_xpc_type_double() -> xpc_type_t
@_silgen_name("_eden_xpc_type_endpoint") private func _eden_xpc_type_endpoint() -> xpc_type_t
@_silgen_name("_eden_xpc_type_error") private func _eden_xpc_type_error() -> xpc_type_t
@_silgen_name("_eden_xpc_type_fd") private func _eden_xpc_type_fd() -> xpc_type_t
@_silgen_name("_eden_xpc_type_file_transfer") private func _eden_xpc_type_file_transfer() -> xpc_type_t
@_silgen_name("_eden_xpc_type_int64") private func _eden_xpc_type_int64() -> xpc_type_t
@_silgen_name("_eden_xpc_type_mach_recv") private func _eden_xpc_type_mach_recv() -> xpc_type_t
@_silgen_name("_eden_xpc_type_mach_send") private func _eden_xpc_type_mach_send() -> xpc_type_t
@_silgen_name("_eden_xpc_type_mach_send_once") private func _eden_xpc_type_mach_send_once() -> xpc_type_t
@_silgen_name("_eden_xpc_type_null") private func _eden_xpc_type_null() -> xpc_type_t
@_silgen_name("_eden_xpc_type_pipe") private func _eden_xpc_type_pipe() -> xpc_type_t
@_silgen_name("_eden_xpc_type_pointer") private func _eden_xpc_type_pointer() -> xpc_type_t
@_silgen_name("_eden_xpc_type_rich_error") private func _eden_xpc_type_rich_error() -> xpc_type_t
@_silgen_name("_eden_xpc_type_serializer") private func _eden_xpc_type_serializer() -> xpc_type_t
@_silgen_name("_eden_xpc_type_service") private func _eden_xpc_type_service() -> xpc_type_t
@_silgen_name("_eden_xpc_type_service_instance") private func _eden_xpc_type_service_instance() -> xpc_type_t
@_silgen_name("_eden_xpc_type_shmem") private func _eden_xpc_type_shmem() -> xpc_type_t
@_silgen_name("_eden_xpc_type_string") private func _eden_xpc_type_string() -> xpc_type_t
@_silgen_name("_eden_xpc_type_uint64") private func _eden_xpc_type_uint64() -> xpc_type_t
@_silgen_name("_eden_xpc_type_uuid") private func _eden_xpc_type_uuid() -> xpc_type_t

@_silgen_name("_eden_xpc_bool_true") private func _eden_xpc_bool_true() -> xpc_object_t
@_silgen_name("_eden_xpc_bool_false") private func _eden_xpc_bool_false() -> xpc_object_t
@_silgen_name("_eden_xpc_error_connection_interrupted") private func _eden_xpc_error_connection_interrupted() -> xpc_object_t
@_silgen_name("_eden_xpc_error_connection_invalid") private func _eden_xpc_error_connection_invalid() -> xpc_object_t
@_silgen_name("_eden_xpc_error_termination_imminent") private func _eden_xpc_error_termination_imminent() -> xpc_object_t
@_silgen_name("_eden_xpc_error_peer_code_signing_requirement") private func _eden_xpc_error_peer_code_signing_requirement() -> xpc_object_t
@_silgen_name("_eden_xpc_error_key_description") private func _eden_xpc_error_key_description() -> UnsafePointer<CChar>
@_silgen_name("_eden_xpc_event_key_name") private func _eden_xpc_event_key_name() -> UnsafePointer<CChar>

public var XPC_TYPE_ACTIVITY: xpc_type_t { return _eden_xpc_type_activity() }
public var XPC_TYPE_ARRAY: xpc_type_t { return _eden_xpc_type_array() }
public var XPC_TYPE_BOOL: xpc_type_t { return _eden_xpc_type_bool() }
public var XPC_TYPE_BUNDLE: xpc_type_t { return _eden_xpc_type_bundle() }
public var XPC_TYPE_CONNECTION: xpc_type_t { return _eden_xpc_type_connection() }
public var XPC_TYPE_DATA: xpc_type_t { return _eden_xpc_type_data() }
public var XPC_TYPE_DATE: xpc_type_t { return _eden_xpc_type_date() }
public var XPC_TYPE_DICTIONARY: xpc_type_t { return _eden_xpc_type_dictionary() }
public var XPC_TYPE_DOUBLE: xpc_type_t { return _eden_xpc_type_double() }
public var XPC_TYPE_ENDPOINT: xpc_type_t { return _eden_xpc_type_endpoint() }
public var XPC_TYPE_ERROR: xpc_type_t { return _eden_xpc_type_error() }
public var XPC_TYPE_FD: xpc_type_t { return _eden_xpc_type_fd() }
public var XPC_TYPE_FILE_TRANSFER: xpc_type_t { return _eden_xpc_type_file_transfer() }
public var XPC_TYPE_INT64: xpc_type_t { return _eden_xpc_type_int64() }
public var XPC_TYPE_MACH_RECV: xpc_type_t { return _eden_xpc_type_mach_recv() }
public var XPC_TYPE_MACH_SEND: xpc_type_t { return _eden_xpc_type_mach_send() }
public var XPC_TYPE_MACH_SEND_ONCE: xpc_type_t { return _eden_xpc_type_mach_send_once() }
public var XPC_TYPE_NULL: xpc_type_t { return _eden_xpc_type_null() }
public var XPC_TYPE_PIPE: xpc_type_t { return _eden_xpc_type_pipe() }
public var XPC_TYPE_POINTER: xpc_type_t { return _eden_xpc_type_pointer() }
public var XPC_TYPE_RICH_ERROR: xpc_type_t { return _eden_xpc_type_rich_error() }
public var XPC_TYPE_SERIALIZER: xpc_type_t { return _eden_xpc_type_serializer() }
public var XPC_TYPE_SERVICE: xpc_type_t { return _eden_xpc_type_service() }
public var XPC_TYPE_SERVICE_INSTANCE: xpc_type_t { return _eden_xpc_type_service_instance() }
public var XPC_TYPE_SHMEM: xpc_type_t { return _eden_xpc_type_shmem() }
public var XPC_TYPE_STRING: xpc_type_t { return _eden_xpc_type_string() }
public var XPC_TYPE_UINT64: xpc_type_t { return _eden_xpc_type_uint64() }
public var XPC_TYPE_UUID: xpc_type_t { return _eden_xpc_type_uuid() }

public var XPC_BOOL_TRUE: xpc_object_t { return _eden_xpc_bool_true() }
public var XPC_BOOL_FALSE: xpc_object_t { return _eden_xpc_bool_false() }
public var XPC_ARRAY_APPEND: Int { return -1 }

public var XPC_ERROR_CONNECTION_INTERRUPTED: xpc_object_t {
  return _eden_xpc_error_connection_interrupted()
}
public var XPC_ERROR_CONNECTION_INVALID: xpc_object_t {
  return _eden_xpc_error_connection_invalid()
}
public var XPC_ERROR_TERMINATION_IMMINENT: xpc_object_t {
  return _eden_xpc_error_termination_imminent()
}
public var XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT: xpc_object_t {
  return _eden_xpc_error_peer_code_signing_requirement()
}
public var XPC_ERROR_KEY_DESCRIPTION: UnsafePointer<CChar> {
  return _eden_xpc_error_key_description()
}
public var XPC_EVENT_KEY_NAME: UnsafePointer<CChar> {
  return _eden_xpc_event_key_name()
}

public func xpc_uuid_create_with_uuid(_ uuid: uuid_t) -> xpc_object_t {
  return withUnsafeBytes(of: uuid) { buf in
    let ptr = buf.baseAddress!.assumingMemoryBound(to: UInt8.self)
    return xpc_uuid_create(ptr)
  }
}

public func xpc_uuid_get_uuid(_ xuuid: xpc_object_t) -> uuid_t? {
  guard let raw = xpc_uuid_get_bytes(xuuid) else { return nil }
  return raw.withMemoryRebound(to: uuid_t.self, capacity: 1) { $0.pointee }
}
