// SPDX-License-Identifier: MPL-2.0
// Force-load marker & C global accessors for libswiftXPC.dylib.
#include <xpc/xpc.h>

char _swift_FORCE_LOAD_$_swiftXPC = 0;

extern const struct _xpc_type_s _xpc_type_bundle;
extern const struct _xpc_type_s _xpc_type_file_transfer;
extern const struct _xpc_type_s _xpc_type_mach_recv;
extern const struct _xpc_type_s _xpc_type_mach_send;
extern const struct _xpc_type_s _xpc_type_mach_send_once;
extern const struct _xpc_type_s _xpc_type_pipe;
extern const struct _xpc_type_s _xpc_type_pointer;
extern const struct _xpc_type_s _xpc_type_serializer;
extern const struct _xpc_type_s _xpc_type_service;
extern const struct _xpc_type_s _xpc_type_service_instance;

xpc_type_t _eden_xpc_type_activity(void) { return XPC_TYPE_ACTIVITY; }
xpc_type_t _eden_xpc_type_array(void) { return XPC_TYPE_ARRAY; }
xpc_type_t _eden_xpc_type_bool(void) { return XPC_TYPE_BOOL; }
xpc_type_t _eden_xpc_type_bundle(void) { return &_xpc_type_bundle; }
xpc_type_t _eden_xpc_type_connection(void) { return XPC_TYPE_CONNECTION; }
xpc_type_t _eden_xpc_type_data(void) { return XPC_TYPE_DATA; }
xpc_type_t _eden_xpc_type_date(void) { return XPC_TYPE_DATE; }
xpc_type_t _eden_xpc_type_dictionary(void) { return XPC_TYPE_DICTIONARY; }
xpc_type_t _eden_xpc_type_double(void) { return XPC_TYPE_DOUBLE; }
xpc_type_t _eden_xpc_type_endpoint(void) { return XPC_TYPE_ENDPOINT; }
xpc_type_t _eden_xpc_type_error(void) { return XPC_TYPE_ERROR; }
xpc_type_t _eden_xpc_type_fd(void) { return XPC_TYPE_FD; }
xpc_type_t _eden_xpc_type_file_transfer(void) { return &_xpc_type_file_transfer; }
xpc_type_t _eden_xpc_type_int64(void) { return XPC_TYPE_INT64; }
xpc_type_t _eden_xpc_type_mach_recv(void) { return &_xpc_type_mach_recv; }
xpc_type_t _eden_xpc_type_mach_send(void) { return &_xpc_type_mach_send; }
xpc_type_t _eden_xpc_type_mach_send_once(void) { return &_xpc_type_mach_send_once; }
xpc_type_t _eden_xpc_type_null(void) { return XPC_TYPE_NULL; }
xpc_type_t _eden_xpc_type_pipe(void) { return &_xpc_type_pipe; }
xpc_type_t _eden_xpc_type_pointer(void) { return &_xpc_type_pointer; }
xpc_type_t _eden_xpc_type_rich_error(void) { return XPC_TYPE_RICH_ERROR; }
xpc_type_t _eden_xpc_type_serializer(void) { return &_xpc_type_serializer; }
xpc_type_t _eden_xpc_type_service(void) { return &_xpc_type_service; }
xpc_type_t _eden_xpc_type_service_instance(void) { return &_xpc_type_service_instance; }
xpc_type_t _eden_xpc_type_shmem(void) { return XPC_TYPE_SHMEM; }
xpc_type_t _eden_xpc_type_string(void) { return XPC_TYPE_STRING; }
xpc_type_t _eden_xpc_type_uint64(void) { return XPC_TYPE_UINT64; }
xpc_type_t _eden_xpc_type_uuid(void) { return XPC_TYPE_UUID; }

xpc_object_t _eden_xpc_bool_true(void) { return (xpc_object_t)XPC_BOOL_TRUE; }
xpc_object_t _eden_xpc_bool_false(void) { return (xpc_object_t)XPC_BOOL_FALSE; }
xpc_object_t _eden_xpc_error_connection_interrupted(void) { return (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED; }
xpc_object_t _eden_xpc_error_connection_invalid(void) { return (xpc_object_t)XPC_ERROR_CONNECTION_INVALID; }
xpc_object_t _eden_xpc_error_termination_imminent(void) { return (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT; }
xpc_object_t _eden_xpc_error_peer_code_signing_requirement(void) {
    return (xpc_object_t)&_xpc_error_peer_code_signing_requirement;
}

const char *_eden_xpc_error_key_description(void) { return XPC_ERROR_KEY_DESCRIPTION; }
const char *_eden_xpc_event_key_name(void) { return XPC_EVENT_KEY_NAME; }
