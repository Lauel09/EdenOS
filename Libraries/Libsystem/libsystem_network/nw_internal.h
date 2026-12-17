/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_NW_INTERNAL_H
#define EDEN_NW_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdatomic.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <dispatch/dispatch.h>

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

typedef struct sec_protocol_options *sec_protocol_options_t;
typedef struct sec_protocol_metadata *sec_protocol_metadata_t;

typedef enum {
    nw_endpoint_type_invalid = 0,
    nw_endpoint_type_address = 1,
    nw_endpoint_type_host = 2,
    nw_endpoint_type_bonjour_service = 3,
    nw_endpoint_type_url = 4
} nw_endpoint_type_t;

typedef enum {
    nw_error_domain_invalid = 0,
    nw_error_domain_posix = 1,
    nw_error_domain_dns = 2,
    nw_error_domain_tls = 3
} nw_error_domain_t;

typedef enum {
    nw_connection_state_invalid = 0,
    nw_connection_state_waiting = 1,
    nw_connection_state_preparing = 2,
    nw_connection_state_ready = 3,
    nw_connection_state_failed = 4,
    nw_connection_state_cancelled = 5
} nw_connection_state_t;

typedef enum {
    nw_listener_state_invalid = 0,
    nw_listener_state_waiting = 1,
    nw_listener_state_ready = 2,
    nw_listener_state_failed = 3,
    nw_listener_state_cancelled = 4
} nw_listener_state_t;

typedef enum {
    nw_path_status_invalid = 0,
    nw_path_status_satisfied = 1,
    nw_path_status_unsatisfied = 2,
    nw_path_status_satisfiable = 3
} nw_path_status_t;

typedef enum {
    nw_interface_type_other = 0,
    nw_interface_type_wifi = 1,
    nw_interface_type_cellular = 2,
    nw_interface_type_wired = 3,
    nw_interface_type_loopback = 4
} nw_interface_type_t;

typedef void (^nw_parameters_configure_protocol_block_t)(nw_protocol_options_t options);
typedef void (^nw_connection_state_changed_handler_t)(nw_connection_state_t state, nw_error_t error);
typedef void (^nw_connection_send_completion_t)(nw_error_t error);
typedef void (^nw_connection_receive_completion_t)(dispatch_data_t content, nw_content_context_t context, bool is_complete, nw_error_t error);
typedef void (^nw_listener_state_changed_handler_t)(nw_listener_state_t state, nw_error_t error);
typedef void (^nw_listener_new_connection_handler_t)(nw_connection_t connection);
typedef void (^nw_path_monitor_update_handler_t)(nw_path_t path);
typedef void (^nw_path_monitor_cancel_handler_t)(void);
typedef bool (^nw_path_enumerate_interfaces_block_t)(nw_interface_t interface);

#define NW_OBJ_MAGIC 0x4E574F42u

enum {
    NW_KIND_ENDPOINT = 1,
    NW_KIND_ERROR = 2,
    NW_KIND_PROTO_DEF = 3,
    NW_KIND_PROTO_OPTS = 4,
    NW_KIND_PROTO_META = 5,
    NW_KIND_PROTO_STACK = 6,
    NW_KIND_PARAMETERS = 7,
    NW_KIND_CONTENT_CTX = 8,
    NW_KIND_INTERFACE = 9,
    NW_KIND_PATH = 10,
    NW_KIND_PATH_MONITOR = 11,
    NW_KIND_CONNECTION = 12,
    NW_KIND_LISTENER = 13
};

enum {
    NW_PROTO_TCP = 1,
    NW_PROTO_UDP = 2,
    NW_PROTO_TLS = 3,
    NW_PROTO_IP = 4
};

struct nw_object_base {
    uint32_t magic;
    uint32_t kind;
    _Atomic int32_t refcount;
    bool immortal;
    void (*dispose)(void *obj);
};

struct nw_endpoint_s {
    struct nw_object_base base;
    nw_endpoint_type_t type;
    char *hostname;
    char *port_str;
    char *url_str;
    uint16_t port;
    struct sockaddr_storage addr;
    socklen_t addr_len;
};

struct nw_error_s {
    struct nw_object_base base;
    nw_error_domain_t domain;
    int32_t code;
};

struct nw_protocol_definition_s {
    struct nw_object_base base;
    int proto_id;
    const char *name;
};

struct nw_protocol_options_s {
    struct nw_object_base base;
    int proto_id;
    bool no_delay;
    bool keepalive;
    uint32_t connection_timeout;
    bool udp_no_checksum;
    sec_protocol_options_t sec_opts;
    uint16_t tls_min_ver;
    uint16_t tls_max_ver;
    char *tls_server_name;
    char *tls_cert_pem;
    char *tls_key_pem;
};

struct nw_protocol_metadata_s {
    struct nw_object_base base;
    int proto_id;
    sec_protocol_metadata_t sec_meta;
    uint16_t negotiated_tls_ver;
    uint16_t negotiated_cipher;
};

struct nw_protocol_stack_s {
    struct nw_object_base base;
    nw_protocol_options_t transport;
    nw_protocol_options_t internet;
    nw_protocol_options_t app_protos[8];
    size_t app_count;
};

struct nw_parameters_s {
    struct nw_object_base base;
    nw_protocol_stack_t stack;
    nw_endpoint_t local_endpoint;
    bool reuse_local_address;
    bool allow_local_reuse;
    bool include_p2p;
    nw_interface_type_t required_if_type;
    bool has_required_if_type;
};

struct nw_content_context_s {
    struct nw_object_base base;
    char *identifier;
    bool is_final;
};

struct nw_interface_s {
    struct nw_object_base base;
    nw_interface_type_t type;
    uint32_t index;
    char name[64];
};

struct nw_path_s {
    struct nw_object_base base;
    nw_path_status_t status;
    bool has_ipv4;
    bool has_ipv6;
    bool has_dns;
    bool is_expensive;
    bool is_constrained;
    nw_interface_t *interfaces;
    size_t interface_count;
};

/* Core helpers */
void *_nw_alloc(size_t size, uint32_t kind, void (*dispose)(void *));
void *nw_retain(void *obj);
void nw_release(void *obj);
nw_error_t _nw_error_create(nw_error_domain_t domain, int32_t code);
nw_protocol_metadata_t _nw_protocol_metadata_create(int proto_id, sec_protocol_metadata_t sec_meta, uint16_t tls_ver, uint16_t cipher);
nw_endpoint_t nw_endpoint_create_address(const struct sockaddr *address);
extern const nw_content_context_t _nw_content_context_default_message;
extern const nw_content_context_t _nw_content_context_final_send;
extern const nw_content_context_t _nw_content_context_default_stream;
extern const nw_connection_send_completion_t _nw_connection_send_idempotent_content;

/* Path snapshot helper */
nw_path_t _nw_path_snapshot_create(bool filter_type, nw_interface_type_t type_filter);

/* TLS + SecTrust bridge */
typedef struct nw_tls_session nw_tls_session_t;

int _nw_tls_load_libs(void);
nw_tls_session_t *_nw_tls_client_create(int fd, const char *hostname,
    nw_protocol_options_t tls_opts, int32_t *out_sec_err);
nw_tls_session_t *_nw_tls_server_create(int fd, nw_protocol_options_t tls_opts,
    const char *cert_pem_path, const char *key_pem_path, int32_t *out_sec_err);
/* Returns: 0 = handshake complete & verified, 1 = want read, 2 = want write, -1 = failed (out_err set) */
int _nw_tls_handshake_step(nw_tls_session_t *sess, int32_t *out_err, nw_error_domain_t *out_domain);
/* Returns: >0 bytes read, 0 = EOF, -1 = error, -2 = want read, -3 = want write */
ssize_t _nw_tls_read(nw_tls_session_t *sess, void *buf, size_t len);
/* Returns: >0 bytes written, -1 = error, -2 = want read, -3 = want write */
ssize_t _nw_tls_write(nw_tls_session_t *sess, const void *buf, size_t len);
uint16_t _nw_tls_get_version(nw_tls_session_t *sess);
uint16_t _nw_tls_get_cipher(nw_tls_session_t *sess);
sec_protocol_metadata_t _nw_tls_copy_sec_metadata(nw_tls_session_t *sess);
void _nw_tls_destroy(nw_tls_session_t *sess);

/* Shared blocking HTTPS request helper (for CFNetwork & EdenHTTPSURLProtocol) */
typedef struct {
    int status_code;
    char *status_line;
    char *raw_headers;
    size_t raw_headers_len;
    uint8_t *body;
    size_t body_len;
    int32_t tls_osstatus; /* Security OSStatus if SecTrust failed */
    int32_t posix_errno;
    int32_t dns_err;
    uint16_t tls_version;
} eden_https_result_t;

int _eden_https_perform(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    const uint8_t *req_body, size_t req_body_len,
    bool use_tls, double timeout_sec, eden_https_result_t *out);
void _eden_https_result_free(eden_https_result_t *res);
int32_t _eden_sec_status_to_nsurl_error(int32_t osstatus);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_NW_INTERNAL_H */
