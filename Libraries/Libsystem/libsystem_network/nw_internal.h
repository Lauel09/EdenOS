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
typedef struct nw_txt_record_s *nw_txt_record_t;
typedef struct nw_advertise_descriptor_s *nw_advertise_descriptor_t;
typedef struct nw_browse_descriptor_s *nw_browse_descriptor_t;
typedef struct nw_browse_result_s *nw_browse_result_t;
typedef struct nw_browser_s *nw_browser_t;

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

typedef enum {
    nw_ws_version_13 = 1
} nw_ws_version_t;

typedef enum {
    nw_ws_opcode_invalid = -1,
    nw_ws_opcode_cont = 0x0,
    nw_ws_opcode_text = 0x1,
    nw_ws_opcode_binary = 0x2,
    nw_ws_opcode_close = 0x8,
    nw_ws_opcode_ping = 0x9,
    nw_ws_opcode_pong = 0xA
} nw_ws_opcode_t;

typedef enum {
    nw_ws_close_code_normal_closure = 1000,
    nw_ws_close_code_going_away = 1001,
    nw_ws_close_code_protocol_error = 1002,
    nw_ws_close_code_unsupported_data = 1003,
    nw_ws_close_code_no_status_received = 1005,
    nw_ws_close_code_abnormal_closure = 1006,
    nw_ws_close_code_invalid_frame_payload_data = 1007,
    nw_ws_close_code_policy_violation = 1008,
    nw_ws_close_code_message_too_big = 1009,
    nw_ws_close_code_mandatory_extension = 1010,
    nw_ws_close_code_internal_server_error = 1011,
    nw_ws_close_code_tls_handshake = 1015
} nw_ws_close_code_t;

typedef enum {
    nw_browser_state_invalid = 0,
    nw_browser_state_ready = 1,
    nw_browser_state_failed = 2,
    nw_browser_state_cancelled = 3,
    nw_browser_state_waiting = 4
} nw_browser_state_t;

typedef enum {
    nw_browse_result_change_invalid = 0x00,
    nw_browse_result_change_identical = 0x01,
    nw_browse_result_change_result_added = 0x02,
    nw_browse_result_change_result_removed = 0x04,
    nw_browse_result_change_interface_added = 0x08,
    nw_browse_result_change_interface_removed = 0x10,
    nw_browse_result_change_txt_record_changed = 0x20
} nw_browse_result_change_t;

typedef void (^nw_parameters_configure_protocol_block_t)(nw_protocol_options_t options);
typedef void (^nw_connection_state_changed_handler_t)(nw_connection_state_t state, nw_error_t error);
typedef void (^nw_connection_send_completion_t)(nw_error_t error);
typedef void (^nw_connection_receive_completion_t)(dispatch_data_t content, nw_content_context_t context, bool is_complete, nw_error_t error);
typedef void (^nw_listener_state_changed_handler_t)(nw_listener_state_t state, nw_error_t error);
typedef void (^nw_listener_new_connection_handler_t)(nw_connection_t connection);
typedef void (^nw_path_monitor_update_handler_t)(nw_path_t path);
typedef void (^nw_path_monitor_cancel_handler_t)(void);
typedef bool (^nw_path_enumerate_interfaces_block_t)(nw_interface_t interface);
typedef bool (^nw_txt_record_applier_t)(const char *key, const uint8_t *value, size_t value_len);
typedef void (^nw_browser_state_changed_handler_t)(nw_browser_state_t state, nw_error_t error);
typedef void (^nw_browser_browse_results_changed_handler_t)(nw_browse_result_t old_result, nw_browse_result_t new_result, bool batch_complete);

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
    NW_KIND_LISTENER = 13,
    NW_KIND_TXT_RECORD = 14,
    NW_KIND_ADVERTISE_DESC = 15,
    NW_KIND_BROWSE_DESC = 16,
    NW_KIND_BROWSE_RESULT = 17,
    NW_KIND_BROWSER = 18
};

enum {
    NW_PROTO_TCP = 1,
    NW_PROTO_UDP = 2,
    NW_PROTO_TLS = 3,
    NW_PROTO_IP = 4,
    NW_PROTO_WS = 5,
    NW_PROTO_QUIC = 6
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
    char *bonjour_name;
    char *bonjour_type;
    char *bonjour_domain;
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

#define NW_WS_MAX_HEADERS 16
#define NW_WS_MAX_SUBPROTOS 8

struct nw_protocol_options_s {
    struct nw_object_base base;
    int proto_id;
    /* TCP */
    bool no_delay;
    bool keepalive;
    uint32_t connection_timeout;
    /* UDP */
    bool udp_no_checksum;
    /* TLS / QUIC */
    sec_protocol_options_t sec_opts;
    uint16_t tls_min_ver;
    uint16_t tls_max_ver;
    char *tls_server_name;
    char *tls_cert_pem;
    char *tls_key_pem;
    /* WebSocket */
    nw_ws_version_t ws_version;
    bool ws_auto_reply_ping;
    size_t ws_max_message_size;
    char *ws_header_names[NW_WS_MAX_HEADERS];
    char *ws_header_values[NW_WS_MAX_HEADERS];
    size_t ws_header_count;
    char *ws_subprotocols[NW_WS_MAX_SUBPROTOS];
    size_t ws_subprotocol_count;
    /* QUIC */
    uint64_t quic_initial_max_data;
    uint64_t quic_initial_max_stream_data_bidi_local;
    uint64_t quic_initial_max_stream_data_bidi_remote;
    uint64_t quic_initial_max_streams_bidi;
    uint64_t quic_idle_timeout_ms;
};

struct nw_protocol_metadata_s {
    struct nw_object_base base;
    int proto_id;
    sec_protocol_metadata_t sec_meta;
    uint16_t negotiated_tls_ver;
    uint16_t negotiated_cipher;
    bool tls_session_resumed;
    /* WebSocket */
    nw_ws_opcode_t ws_opcode;
    nw_ws_close_code_t ws_close_code;
    /* QUIC */
    uint64_t quic_stream_id;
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

#define NW_CONTENT_CTX_MAX_PROTOS 4

struct nw_content_context_s {
    struct nw_object_base base;
    char *identifier;
    bool is_final;
    nw_protocol_metadata_t protos[NW_CONTENT_CTX_MAX_PROTOS];
    size_t proto_count;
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

struct nw_txt_record_s {
    struct nw_object_base base;
    uint8_t *raw;
    size_t raw_len;
    size_t raw_cap;
};

struct nw_advertise_descriptor_s {
    struct nw_object_base base;
    char *name;
    char *type;
    char *domain;
    nw_txt_record_t txt_record;
    bool no_auto_rename;
};

struct nw_browse_descriptor_s {
    struct nw_object_base base;
    char *type;
    char *domain;
    bool include_txt_record;
};

struct nw_browse_result_s {
    struct nw_object_base base;
    nw_endpoint_t endpoint;
    nw_txt_record_t txt_record;
    uint32_t iface_index;
};

/* Core helpers */
void *_nw_alloc(size_t size, uint32_t kind, void (*dispose)(void *));
void *nw_retain(void *obj);
void nw_release(void *obj);
nw_error_t _nw_error_create(nw_error_domain_t domain, int32_t code);
nw_protocol_metadata_t _nw_protocol_metadata_create(int proto_id, sec_protocol_metadata_t sec_meta, uint16_t tls_ver, uint16_t cipher);
nw_endpoint_t nw_endpoint_create_address(const struct sockaddr *address);
nw_endpoint_t nw_endpoint_create_bonjour_service(const char *name, const char *type, const char *domain);
nw_txt_record_t nw_txt_record_create_with_bytes(const uint8_t *txt_bytes, size_t txt_length);
nw_protocol_metadata_t nw_ws_create_metadata(nw_ws_opcode_t opcode);
nw_content_context_t nw_content_context_create(const char *context_identifier);
void nw_content_context_set_metadata_for_protocol(nw_content_context_t context, nw_protocol_metadata_t protocol_metadata);
nw_protocol_metadata_t nw_content_context_copy_protocol_metadata(nw_content_context_t context, nw_protocol_definition_t protocol);
nw_protocol_definition_t nw_protocol_copy_ws_definition(void);
nw_protocol_definition_t nw_protocol_copy_quic_definition(void);

extern const nw_content_context_t _nw_content_context_default_message;
extern const nw_content_context_t _nw_content_context_final_send;
extern const nw_content_context_t _nw_content_context_default_stream;
extern const nw_connection_send_completion_t _nw_connection_send_idempotent_content;

/* Path snapshot helper */
nw_path_t _nw_path_snapshot_create(bool filter_type, nw_interface_type_t type_filter);

/* Direct OpenSSL 3.5 TLS + SecTrust bridge */
typedef struct nw_tls_session nw_tls_session_t;

int _nw_tls_load_libs(void);
nw_tls_session_t *_nw_tls_client_create(int fd, const char *hostname,
    nw_protocol_options_t tls_opts, int32_t *out_sec_err);
nw_tls_session_t *_nw_tls_server_create(int fd, nw_protocol_options_t tls_opts,
    const char *cert_pem_path, const char *key_pem_path, int32_t *out_sec_err);
/* Returns: 0 = handshake complete & verified, 1 = want read, 2 = want write, -1 = failed */
int _nw_tls_handshake_step(nw_tls_session_t *sess, int32_t *out_err, nw_error_domain_t *out_domain);
/* Returns: >0 bytes read, 0 = EOF, -1 = error, -2 = want read, -3 = want write */
ssize_t _nw_tls_read(nw_tls_session_t *sess, void *buf, size_t len);
/* Returns: >0 bytes written, -1 = error, -2 = want read, -3 = want write */
ssize_t _nw_tls_write(nw_tls_session_t *sess, const void *buf, size_t len);
uint16_t _nw_tls_get_version(nw_tls_session_t *sess);
uint16_t _nw_tls_get_cipher(nw_tls_session_t *sess);
bool _nw_tls_is_session_resumed(nw_tls_session_t *sess);
sec_protocol_metadata_t _nw_tls_copy_sec_metadata(nw_tls_session_t *sess);
void _nw_tls_destroy(nw_tls_session_t *sess);

/* Helper to read sec_protocol_options internals (ALPN, peer_auth_required, cert/key/identity) */
typedef struct {
    uint16_t min_version;
    uint16_t max_version;
    const char *server_name;
    const char *alpn;
    const char *cert_pem_path;
    const char *key_pem_path;
    void *local_identity;
    bool peer_auth_required;
    void *verify_block;
    dispatch_queue_t verify_queue;
} nw_sec_opts_info_t;

void _nw_tls_extract_sec_opts(sec_protocol_options_t sec_opts, nw_sec_opts_info_t *out);
int _nw_tls_configure_ssl_ctx_identity(void *ssl_ctx_void, const nw_sec_opts_info_t *info,
    const char *cert_pem_fallback, const char *key_pem_fallback);
typedef void (^nw_tls_verify_result_t)(bool accepted, int32_t osstatus);
/* Returns 0 when decided synchronously (*out_accepted valid), 1 when pending
 * (completion is invoked later on callback_queue without blocking it), or -1
 * on setup failure. */
int _nw_tls_verify_peer_begin(void *ssl_void, bool is_server, const char *hostname,
    sec_protocol_options_t sec_opts, dispatch_queue_t callback_queue,
    sec_protocol_metadata_t *out_meta, int32_t *out_osstatus, bool *out_accepted,
    nw_tls_verify_result_t completion);
int _nw_tls_verify_peer_ssl(void *ssl_void, bool is_server, const char *hostname,
    sec_protocol_options_t sec_opts, dispatch_queue_t callback_queue,
    sec_protocol_metadata_t *out_meta, int32_t *out_osstatus);
sec_protocol_metadata_t _nw_tls_retain_sec_metadata(sec_protocol_metadata_t meta);
void _nw_tls_release_sec_metadata(sec_protocol_metadata_t meta);

/* Happy Eyeballs v2 (RFC 8305) over c-ares */
typedef struct nw_he_race nw_he_race_t;
typedef void (^nw_he_completion_t)(int connected_fd, const struct sockaddr_storage *peer_addr,
    socklen_t peer_len, nw_error_domain_t err_domain, int32_t err_code);

nw_he_race_t *_nw_he_start(const char *hostname, uint16_t port, bool is_udp,
    nw_protocol_options_t tcp_opts, bool reuse_local,
    dispatch_queue_t queue, nw_he_completion_t completion);
void _nw_he_cancel(nw_he_race_t *race);

/* WebSocket (RFC 6455) */
typedef struct nw_ws_session nw_ws_session_t;
nw_ws_session_t *_nw_ws_create(bool is_server, nw_protocol_options_t ws_opts,
    const char *host, const char *path);
void _nw_ws_destroy(nw_ws_session_t *ws);
/* Transport I/O callbacks for WS handshake & framing */
typedef ssize_t (*nw_io_read_fn)(void *ctx, void *buf, size_t len);
typedef ssize_t (*nw_io_write_fn)(void *ctx, const void *buf, size_t len);
/* Handshake: 0 = done, 1 = want read, 2 = want write, -1 = error */
int _nw_ws_handshake_step(nw_ws_session_t *ws, nw_io_read_fn rfn, nw_io_write_fn wfn, void *io_ctx);
/* Frame send: returns bytes of wire frame encoded into out_buf (caller frees) */
uint8_t *_nw_ws_encode_frame(nw_ws_session_t *ws, nw_ws_opcode_t opcode,
    const uint8_t *payload, size_t payload_len, size_t *out_wire_len);
/* Frame receive: feeds raw bytes and extracts next complete message.
 * Returns: 1 = message ready (out_payload caller-freed, out_len, out_opcode, out_close_code),
 *          0 = need more bytes, -1 = protocol error.
 * If ping received & auto_reply_ping, pong frame is placed in out_pong (caller frees & sends). */
int _nw_ws_feed(nw_ws_session_t *ws, const uint8_t *data, size_t len,
    uint8_t **out_payload, size_t *out_len, nw_ws_opcode_t *out_opcode,
    nw_ws_close_code_t *out_close_code, uint8_t **out_pong, size_t *out_pong_len);
bool _nw_ws_has_buffered_frame(nw_ws_session_t *ws);

/* QUIC (RFC 9000) over ngtcp2 + libngtcp2_crypto_ossl */
typedef struct nw_quic_session nw_quic_session_t;
typedef void (^nw_quic_ready_cb_t)(int32_t err_code, nw_error_domain_t err_domain);
typedef void (^nw_quic_data_cb_t)(uint64_t stream_id, const uint8_t *data, size_t len, bool fin);

nw_quic_session_t *_nw_quic_client_create(int udp_fd,
    const struct sockaddr *local_addr, socklen_t local_len,
    const struct sockaddr *remote_addr, socklen_t remote_len,
    const char *hostname, nw_protocol_options_t quic_opts,
    dispatch_queue_t queue, nw_quic_ready_cb_t ready_cb, nw_quic_data_cb_t data_cb);

nw_quic_session_t *_nw_quic_server_accept(int udp_fd,
    const struct sockaddr *local_addr, socklen_t local_len,
    const struct sockaddr *remote_addr, socklen_t remote_len,
    const uint8_t *initial_pkt, size_t initial_len,
    nw_protocol_options_t quic_opts, dispatch_queue_t queue,
    nw_quic_ready_cb_t ready_cb, nw_quic_data_cb_t data_cb);

int _nw_quic_start(nw_quic_session_t *qs);
int _nw_quic_feed_packet(nw_quic_session_t *qs, const uint8_t *pkt, size_t len,
    const struct sockaddr *from, socklen_t from_len);
int _nw_quic_send_stream(nw_quic_session_t *qs, int64_t stream_id,
    const uint8_t *data, size_t len, bool fin, uint64_t *out_stream_id);
bool _nw_quic_match_dcid(nw_quic_session_t *qs, const uint8_t *pkt, size_t len);
sec_protocol_metadata_t _nw_quic_copy_sec_metadata(nw_quic_session_t *qs);
void _nw_quic_destroy(nw_quic_session_t *qs);

/* Bonjour (libsystem_dnssd) helpers for nw_listener & nw_connection */
typedef struct nw_bonjour_reg nw_bonjour_reg_t;
nw_bonjour_reg_t *_nw_bonjour_register(nw_advertise_descriptor_t desc, uint16_t port, dispatch_queue_t queue);
void _nw_bonjour_unregister(nw_bonjour_reg_t *reg);

typedef struct nw_bonjour_resolve nw_bonjour_resolve_t;
typedef void (^nw_bonjour_resolve_cb_t)(const char *hosttarget, uint16_t port, int32_t err);
nw_bonjour_resolve_t *_nw_bonjour_resolve(const char *name, const char *type, const char *domain,
    dispatch_queue_t queue, nw_bonjour_resolve_cb_t cb);
void _nw_bonjour_resolve_cancel(nw_bonjour_resolve_t *res);

/* Shared blocking HTTPS request helper (for CFNetwork & EdenHTTPSURLProtocol) */
typedef struct {
    int status_code;
    char *status_line;
    char *raw_headers;
    size_t raw_headers_len;
    uint8_t *body;
    size_t body_len;
    int32_t tls_osstatus;
    int32_t posix_errno;
    int32_t dns_err;
    int32_t url_error; /* NSURLErrorDomain code for HTTP/TLS stream/decode failures */
    uint16_t tls_version;
} eden_https_result_t;

typedef int (*eden_https_body_read_t)(void *ctx, uint8_t *buf, size_t max_len, size_t *out_len);
int _eden_https_perform(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    const uint8_t *req_body, size_t req_body_len,
    bool use_tls, double timeout_sec, eden_https_result_t *out);
int _eden_https_perform_stream(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    eden_https_body_read_t read_body, void *body_ctx,
    bool has_content_length, uint64_t content_length,
    bool use_tls, double timeout_sec, eden_https_result_t *out);
void _eden_https_result_free(eden_https_result_t *res);
int32_t _eden_sec_status_to_nsurl_error(int32_t osstatus);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_NW_INTERNAL_H */
