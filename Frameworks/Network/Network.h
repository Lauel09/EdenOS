/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __NW_NETWORK_H__
#define __NW_NETWORK_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/socket.h>
#include <dispatch/dispatch.h>
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *nw_object_t;
typedef struct nw_endpoint_s *nw_endpoint_t;
typedef struct nw_error_s *nw_error_t;
typedef struct nw_protocol_definition_s *nw_protocol_definition_t;
typedef struct nw_protocol_options_s *nw_protocol_options_t;
typedef struct nw_protocol_metadata_s *nw_protocol_metadata_t;
typedef struct nw_protocol_stack_s *nw_protocol_stack_t;
typedef struct nw_parameters_s *nw_parameters_t;
typedef struct nw_content_context_s *nw_content_context_t;
typedef struct nw_interface_s *nw_interface_t;
typedef struct nw_path_s *nw_path_t;
typedef struct nw_path_monitor_s *nw_path_monitor_t;
typedef struct nw_connection_s *nw_connection_t;
typedef struct nw_listener_s *nw_listener_t;

void *nw_retain(void *obj);
void nw_release(void *obj);

/* Endpoint */
typedef enum {
    nw_endpoint_type_invalid = 0,
    nw_endpoint_type_address = 1,
    nw_endpoint_type_host = 2,
    nw_endpoint_type_bonjour_service = 3,
    nw_endpoint_type_url = 4
} nw_endpoint_type_t;

nw_endpoint_t nw_endpoint_create_host(const char *hostname, const char *port);
nw_endpoint_t nw_endpoint_create_address(const struct sockaddr *address);
nw_endpoint_t nw_endpoint_create_url(const char *url);
nw_endpoint_type_t nw_endpoint_get_type(nw_endpoint_t endpoint);
const char *nw_endpoint_get_hostname(nw_endpoint_t endpoint);
uint16_t nw_endpoint_get_port(nw_endpoint_t endpoint);
char *nw_endpoint_copy_port_string(nw_endpoint_t endpoint);
const struct sockaddr *nw_endpoint_get_address(nw_endpoint_t endpoint);
char *nw_endpoint_copy_address_string(nw_endpoint_t endpoint);
const char *nw_endpoint_get_url(nw_endpoint_t endpoint);

/* Error */
typedef enum {
    nw_error_domain_invalid = 0,
    nw_error_domain_posix = 1,
    nw_error_domain_dns = 2,
    nw_error_domain_tls = 3
} nw_error_domain_t;

nw_error_domain_t nw_error_get_error_domain(nw_error_t error);
int32_t nw_error_get_error_code(nw_error_t error);
CFErrorRef nw_error_copy_cf_error(nw_error_t error);

/* Protocol definitions & options */
nw_protocol_definition_t nw_protocol_copy_tcp_definition(void);
nw_protocol_definition_t nw_protocol_copy_udp_definition(void);
nw_protocol_definition_t nw_protocol_copy_tls_definition(void);
nw_protocol_definition_t nw_protocol_copy_ip_definition(void);
nw_protocol_definition_t nw_protocol_options_copy_definition(nw_protocol_options_t options);

nw_protocol_options_t nw_tcp_create_options(void);
void nw_tcp_options_set_no_delay(nw_protocol_options_t options, bool no_delay);
void nw_tcp_options_set_enable_keepalive(nw_protocol_options_t options, bool enable_keepalive);
void nw_tcp_options_set_connection_timeout(nw_protocol_options_t options, uint32_t connection_timeout);

nw_protocol_options_t nw_udp_create_options(void);
void nw_udp_options_set_prefer_no_checksum(nw_protocol_options_t options, bool prefer_no_checksum);

nw_protocol_options_t nw_tls_create_options(void);
sec_protocol_options_t nw_tls_copy_sec_protocol_options(nw_protocol_options_t options);
sec_protocol_metadata_t nw_tls_copy_sec_protocol_metadata(nw_protocol_metadata_t metadata);
bool nw_protocol_metadata_is_tls(nw_protocol_metadata_t metadata);
bool nw_protocol_metadata_is_tcp(nw_protocol_metadata_t metadata);

nw_protocol_options_t nw_protocol_stack_copy_transport_protocol(nw_protocol_stack_t stack);
void nw_protocol_stack_set_transport_protocol(nw_protocol_stack_t stack, nw_protocol_options_t options);
nw_protocol_options_t nw_protocol_stack_copy_internet_protocol(nw_protocol_stack_t stack);
void nw_protocol_stack_prepend_application_protocol(nw_protocol_stack_t stack, nw_protocol_options_t options);
void nw_protocol_stack_clear_application_protocols(nw_protocol_stack_t stack);

/* Parameters */
typedef enum {
    nw_interface_type_other = 0,
    nw_interface_type_wifi = 1,
    nw_interface_type_cellular = 2,
    nw_interface_type_wired = 3,
    nw_interface_type_loopback = 4
} nw_interface_type_t;

typedef void (^nw_parameters_configure_protocol_block_t)(nw_protocol_options_t options);
extern const nw_parameters_configure_protocol_block_t _nw_parameters_configure_protocol_default_configuration;
extern const nw_parameters_configure_protocol_block_t _nw_parameters_configure_protocol_disable;
#define NW_PARAMETERS_DEFAULT_CONFIGURATION (_nw_parameters_configure_protocol_default_configuration)
#define NW_PARAMETERS_DISABLE_PROTOCOL (_nw_parameters_configure_protocol_disable)

nw_parameters_t nw_parameters_create(void);
nw_parameters_t nw_parameters_create_secure_tcp(
    nw_parameters_configure_protocol_block_t configure_tls,
    nw_parameters_configure_protocol_block_t configure_tcp);
nw_parameters_t nw_parameters_create_secure_udp(
    nw_parameters_configure_protocol_block_t configure_dtls,
    nw_parameters_configure_protocol_block_t configure_udp);
nw_parameters_t nw_parameters_copy(nw_parameters_t parameters);
nw_protocol_stack_t nw_parameters_copy_default_protocol_stack(nw_parameters_t parameters);
void nw_parameters_set_local_endpoint(nw_parameters_t parameters, nw_endpoint_t local_endpoint);
nw_endpoint_t nw_parameters_copy_local_endpoint(nw_parameters_t parameters);
void nw_parameters_set_reuse_local_address(nw_parameters_t parameters, bool reuse_local_address);
bool nw_parameters_get_reuse_local_address(nw_parameters_t parameters);
void nw_parameters_set_allow_local_endpoint_reuse(nw_parameters_t parameters, bool allow);
void nw_parameters_set_required_interface_type(nw_parameters_t parameters, nw_interface_type_t interface_type);
void nw_parameters_set_include_peer_to_peer(nw_parameters_t parameters, bool include_peer_to_peer);

/* Content context */
extern const nw_content_context_t _nw_content_context_default_message;
extern const nw_content_context_t _nw_content_context_final_send;
extern const nw_content_context_t _nw_content_context_default_stream;
#define NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT (_nw_content_context_default_message)
#define NW_CONNECTION_FINAL_MESSAGE_CONTEXT (_nw_content_context_final_send)
#define NW_CONNECTION_DEFAULT_STREAM_CONTEXT (_nw_content_context_default_stream)

nw_content_context_t nw_content_context_create(const char *context_identifier);
void nw_content_context_set_is_final(nw_content_context_t context, bool is_final);
bool nw_content_context_get_is_final(nw_content_context_t context);
const char *nw_content_context_get_identifier(nw_content_context_t context);

/* Interface, Path & Path Monitor */
typedef enum {
    nw_path_status_invalid = 0,
    nw_path_status_satisfied = 1,
    nw_path_status_unsatisfied = 2,
    nw_path_status_satisfiable = 3
} nw_path_status_t;

nw_interface_type_t nw_interface_get_type(nw_interface_t interface);
const char *nw_interface_get_name(nw_interface_t interface);
uint32_t nw_interface_get_index(nw_interface_t interface);

nw_path_status_t nw_path_get_status(nw_path_t path);
bool nw_path_is_expensive(nw_path_t path);
bool nw_path_is_constrained(nw_path_t path);
bool nw_path_has_ipv4(nw_path_t path);
bool nw_path_has_ipv6(nw_path_t path);
bool nw_path_has_dns(nw_path_t path);
bool nw_path_uses_interface_type(nw_path_t path, nw_interface_type_t interface_type);
typedef bool (^nw_path_enumerate_interfaces_block_t)(nw_interface_t interface);
void nw_path_enumerate_interfaces(nw_path_t path, nw_path_enumerate_interfaces_block_t enumerate_block);

typedef void (^nw_path_monitor_update_handler_t)(nw_path_t path);
typedef void (^nw_path_monitor_cancel_handler_t)(void);
nw_path_monitor_t nw_path_monitor_create(void);
nw_path_monitor_t nw_path_monitor_create_with_type(nw_interface_type_t required_interface_type);
void nw_path_monitor_set_queue(nw_path_monitor_t monitor, dispatch_queue_t queue);
void nw_path_monitor_set_update_handler(nw_path_monitor_t monitor, nw_path_monitor_update_handler_t update_handler);
void nw_path_monitor_set_cancel_handler(nw_path_monitor_t monitor, nw_path_monitor_cancel_handler_t cancel_handler);
void nw_path_monitor_start(nw_path_monitor_t monitor);
void nw_path_monitor_cancel(nw_path_monitor_t monitor);

/* Connection */
typedef enum {
    nw_connection_state_invalid = 0,
    nw_connection_state_waiting = 1,
    nw_connection_state_preparing = 2,
    nw_connection_state_ready = 3,
    nw_connection_state_failed = 4,
    nw_connection_state_cancelled = 5
} nw_connection_state_t;

typedef void (^nw_connection_state_changed_handler_t)(nw_connection_state_t state, nw_error_t error);
typedef void (^nw_connection_send_completion_t)(nw_error_t error);
typedef void (^nw_connection_receive_completion_t)(dispatch_data_t content, nw_content_context_t context, bool is_complete, nw_error_t error);
extern const nw_connection_send_completion_t _nw_connection_send_idempotent_content;
#define NW_CONNECTION_SEND_IDEMPOTENT_CONTENT (_nw_connection_send_idempotent_content)

nw_connection_t nw_connection_create(nw_endpoint_t endpoint, nw_parameters_t parameters);
void nw_connection_set_queue(nw_connection_t connection, dispatch_queue_t queue);
void nw_connection_set_state_changed_handler(nw_connection_t connection, nw_connection_state_changed_handler_t handler);
void nw_connection_start(nw_connection_t connection);
void nw_connection_cancel(nw_connection_t connection);
void nw_connection_force_cancel(nw_connection_t connection);
void nw_connection_send(nw_connection_t connection, dispatch_data_t content,
    nw_content_context_t context, bool is_complete, nw_connection_send_completion_t completion);
void nw_connection_receive(nw_connection_t connection, uint32_t minimum_incomplete_length,
    uint32_t maximum_length, nw_connection_receive_completion_t completion);
void nw_connection_receive_message(nw_connection_t connection, nw_connection_receive_completion_t completion);
nw_endpoint_t nw_connection_copy_endpoint(nw_connection_t connection);
nw_parameters_t nw_connection_copy_parameters(nw_connection_t connection);
nw_path_t nw_connection_copy_current_path(nw_connection_t connection);
nw_protocol_metadata_t nw_connection_copy_protocol_metadata(nw_connection_t connection, nw_protocol_definition_t definition);

/* Listener */
typedef enum {
    nw_listener_state_invalid = 0,
    nw_listener_state_waiting = 1,
    nw_listener_state_ready = 2,
    nw_listener_state_failed = 3,
    nw_listener_state_cancelled = 4
} nw_listener_state_t;

typedef void (^nw_listener_state_changed_handler_t)(nw_listener_state_t state, nw_error_t error);
typedef void (^nw_listener_new_connection_handler_t)(nw_connection_t connection);

nw_listener_t nw_listener_create(nw_parameters_t parameters);
nw_listener_t nw_listener_create_with_port(const char *port, nw_parameters_t parameters);
void nw_listener_set_queue(nw_listener_t listener, dispatch_queue_t queue);
void nw_listener_set_state_changed_handler(nw_listener_t listener, nw_listener_state_changed_handler_t handler);
void nw_listener_set_new_connection_handler(nw_listener_t listener, nw_listener_new_connection_handler_t handler);
void nw_listener_start(nw_listener_t listener);
void nw_listener_cancel(nw_listener_t listener);
uint16_t nw_listener_get_port(nw_listener_t listener);

#ifdef __cplusplus
}
#endif

#endif /* __NW_NETWORK_H__ */
