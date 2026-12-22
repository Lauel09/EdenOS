/*
 * Copyright 2014-2015 iXsystems, Inc.
 * All rights reserved
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted providing that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 */

#ifndef	_LIBXPC_XPC_INTERNAL_H
#define	_LIBXPC_XPC_INTERNAL_H

#include <sys/queue.h>
#include <sys/uio.h>
#include <stdatomic.h>
#include <dispatch/dispatch.h>
#include "mpack.h"

#ifdef XPC_DEBUG
#define debugf(...) 				\
    do { 					\
    	fprintf(stderr, "%s: ", __func__);	\
    	fprintf(stderr, __VA_ARGS__);		\
    	fprintf(stderr, "\n");			\
    } while(0);
#else
#define debugf(...)
#endif

#define _XPC_TYPE_INVALID		0
#define _XPC_TYPE_DICTIONARY		1
#define _XPC_TYPE_ARRAY			2
#define _XPC_TYPE_BOOL			3
#define _XPC_TYPE_CONNECTION		4
#define _XPC_TYPE_ENDPOINT		5
#define	_XPC_TYPE_NULL			6
#define _XPC_TYPE_INT64			8
#define _XPC_TYPE_UINT64		9
#define _XPC_TYPE_DATE			10
#define _XPC_TYPE_DATA			11
#define _XPC_TYPE_STRING		12
#define _XPC_TYPE_UUID			13
#define _XPC_TYPE_FD			14
#define _XPC_TYPE_SHMEM			15
#define _XPC_TYPE_ERROR			16
#define _XPC_TYPE_DOUBLE		17
#define _XPC_TYPE_POINTER		18
#define _XPC_TYPE_MACH_SEND		19
#define _XPC_TYPE_MACH_SEND_ONCE	20
#define _XPC_TYPE_MACH_RECV		21
#define _XPC_TYPE_ACTIVITY		22
#define _XPC_TYPE_BUNDLE		23
#define _XPC_TYPE_FILE_TRANSFER		24
#define _XPC_TYPE_PIPE			25
#define _XPC_TYPE_RICH_ERROR		26
#define _XPC_TYPE_SERIALIZER		27
#define _XPC_TYPE_SERVICE		28
#define _XPC_TYPE_SERVICE_INSTANCE	29
#define _XPC_TYPE_SESSION		30
#define _XPC_TYPE_STRING_CACHE		31
#define _XPC_TYPE_PEER_REQUIREMENT	32
#define _XPC_TYPE_LISTENER		33
#define _XPC_TYPE_BASE			34
#define _XPC_TYPE_MAX			_XPC_TYPE_BASE

#define	XPC_SEQID		"XPC sequence number"

/* msgpack extension types for XPC values msgpack cannot keep distinct. */
#define XPC_MPACK_EXT_INT64	1
#define XPC_MPACK_EXT_DATE	2
#define XPC_MPACK_EXT_UUID	3
/* Mach-right / fd placeholders: payload is a uint64 index into the
 * resource array carried out-of-band by the transport (Mach message
 * port descriptors for the Mach transport). */
#define XPC_MPACK_EXT_ENDPOINT	4
#define XPC_MPACK_EXT_MACH_SEND	5
#define XPC_MPACK_EXT_MACH_SEND_ONCE	6
#define XPC_MPACK_EXT_MACH_RECV	7
#define XPC_MPACK_EXT_FD	8
#define XPC_MPACK_EXT_SHMEM	9
#define	XPC_PROTOCOL_VERSION	1

struct xpc_object;
struct xpc_dict_pair;
struct xpc_resource;
struct xpc_credentials;

TAILQ_HEAD(xpc_dict_head, xpc_dict_pair);

/* Array membership is a heap vector, not a TAILQ threaded through the
 * elements: one object may live in several arrays at once (the host
 * retains, it does not relink), and a per-object link cannot represent
 * that.  count is xo_size. */
struct xpc_array_state {
	struct xpc_object **items;
	size_t capacity;
};

typedef void *xpc_port_t;
typedef void (*xpc_transport_init_t)();
typedef int (*xpc_transport_listen_t)(const char *, xpc_port_t *);
typedef int (*xpc_transport_lookup)(const char *, xpc_port_t *, xpc_port_t *);
typedef char *(*xpc_transport_port_to_string)(xpc_port_t);
typedef int (*xpc_transport_port_compare)(xpc_port_t, xpc_port_t);
typedef int (*xpc_transport_release)(xpc_port_t);
typedef int (*xpc_transport_send)(xpc_port_t, xpc_port_t, void *buf,
    size_t len, struct xpc_resource *, size_t);
/* *buf is transport-allocated; *len is a capacity hint on entry and the
 * payload length on return. */
typedef int(*xpc_transport_recv)(xpc_port_t, xpc_port_t*, void **buf,
    size_t *len, struct xpc_resource **, size_t *, struct xpc_credentials *);
typedef dispatch_source_t (*xpc_transport_create_source)(xpc_port_t,
    void *, dispatch_queue_t);

typedef union {
	struct xpc_dict_head dict;
	struct xpc_array_state array;
	uint64_t ui;
	int64_t i;
	char *str;
	bool b;
	double d;
	uintptr_t ptr;
	int fd;
	uuid_t uuid;
#ifdef __MACH__
	mach_port_t port;
#endif
} xpc_u;

struct xpc_frame_header {
    uint64_t version;
    uint64_t id;
    uint64_t length;
    uint64_t spare[4];
};

#define _XPC_FROM_WIRE 0x1
#define _XPC_IMMORTAL 0x2
#define _XPC_OWNS_STRING 0x4
#define _XPC_IS_REPLY 0x4	/* from xpc_dictionary_create_reply() */
#define _XPC_OWNS_BYTES 0x8	/* xo_ptr was allocated by the object */
#define _XPC_EXPECTS_REPLY 0x10	/* received message: the sender waits for a reply */
#define _XPC_ENDPOINT_OWNS_PORT 0x20	/* endpoint owns its port send right */
#define _XPC_PORT_OWNS 0x40	/* mach-send/recv object owns its port right */
#define _XPC_OWNS_DISPATCH 0x80	/* data from dispatch: xo_remote_conn is the mapped data */
/* xc_flags bit (above the public XPC_CONNECTION_MACH_SERVICE_* flags): the
 * named service was not found. */
#define XPC_CONNECTION_INVALID_STATE	(1ULL << 62)	/* exported global object: never freed */
#define XPC_CONNECTION_CANCELLED	(1ULL << 61)
#define XPC_CONNECTION_ERROR_SENT	(1ULL << 60)
#define XPC_CONNECTION_SEND_ERROR_SENT	(1ULL << 59)
#define XPC_CONNECTION_INVALID_SENT	(1ULL << 58)
#define XPC_CONNECTION_LISTENER_DEAD	(1ULL << 57)	/* endpoint conn vended by a cancelled listener */
struct xpc_object {
	void *			isa;
	uint8_t			xo_xpc_type;
	uint16_t		xo_flags;
	volatile _Atomic(uint32_t)	xo_refcnt;
	size_t			xo_size;
	xpc_u			xo_u;
#ifdef __MACH__
	audit_token_t *		xo_audit_token;
#endif
	TAILQ_ENTRY(xpc_object) xo_link;
	uint64_t		xo_wire_id;	/* received message: its sequence id;
						 * reply: the request's id */
	void *			xo_remote_conn;	/* received message: the connection
						 * that sent it (xpc_dictionary_get_
						 * remote_connection) */
	xpc_port_t		xo_reply_port;	/* per-message xpc_pipe reply port */
	xpc_port_t		xo_reply_local;	/* per-message xpc_pipe local port */
};

struct xpc_dict_pair {
	const char *		key;
	struct xpc_object *	value;
	TAILQ_ENTRY(xpc_dict_pair) xo_link;
};

struct xpc_pending_call {
	uint64_t		xp_id;
	xpc_object_t		xp_response;
	dispatch_queue_t	xp_queue;
	xpc_handler_t		xp_handler;
	TAILQ_ENTRY(xpc_pending_call) xp_link;
};

/* An event that arrived while its connection was suspended (host probe
 * C174 susp: a suspended connection delivers nothing until it resumes). */
struct xpc_deferred_event {
	xpc_object_t		de_obj;
	uint64_t		de_id;
	TAILQ_ENTRY(xpc_deferred_event) de_link;
};

struct xpc_credentials {
    uid_t			xc_remote_euid;
    gid_t			xc_remote_guid;
    pid_t			xc_remote_pid;
#ifdef __MACH__
    au_asid_t			xc_remote_asid;
    audit_token_t		xc_audit_token;
#endif
};

struct xpc_connection {
	struct xpc_object	xc_obj;		/* first: xpc_get_type() == XPC_TYPE_CONNECTION */
	const char *		xc_name;
	xpc_port_t		xc_local_port;
    xpc_port_t		xc_remote_port;
	xpc_handler_t		xc_handler;
	dispatch_source_t	xc_recv_source;
	dispatch_source_t	xc_proc_source;	/* client: watches remote service PID exit */
	pid_t			xc_proc_pid;
	xpc_port_t		xc_notify_port;	/* peer: dead-name port of its client */
	dispatch_queue_t	xc_send_queue;
	dispatch_queue_t	xc_held_queue;	/* sends before first resume (C113) */
	_Atomic(bool)		xc_held_resumed;
	dispatch_queue_t	xc_recv_queue;
	dispatch_queue_t	xc_target_queue;
	dispatch_queue_t	xc_default_target_queue;
	int			xc_suspend_count;
	bool			xc_draining;	/* deferred events are draining:
						 * new arrivals queue behind them */
	int			xc_transaction_count;
	uid_t			xc_target_uid;	/* set_target_uid (C117) */
	uint64_t		xc_flags;
	volatile _Atomic(uint64_t)	xc_last_id;
	void *			xc_context;
	void			(*xc_finalizer)(void *);
	int			xc_started;	/* recv queue resumed */
	bool			xc_source_active; /* recv source holds a ref */
	bool			xc_source_suspended;
	bool			xc_is_peer;
	bool			xc_connected;	/* a message was sent on this connection */
	bool			xc_remote_owned;	/* owns the remote port send right */
	bool			xc_local_port_released;
	char *			xc_invalidation_reason; /* first reason wins (C113) */
	struct xpc_connection * xc_parent;
    	struct xpc_credentials	xc_creds;
	TAILQ_HEAD(, xpc_pending_call) xc_pending;
	TAILQ_HEAD(, xpc_deferred_event) xc_deferred;
	TAILQ_HEAD(, xpc_connection) xc_peers;
	TAILQ_ENTRY(xpc_connection) xc_link;
	/* In-process peers of an endpoint listener: the client side of a
	 * connection made by xpc_connection_create_from_endpoint. */
	struct xpc_connection *	xc_listener;
	TAILQ_HEAD(, xpc_connection) xc_clients;
	TAILQ_ENTRY(xpc_connection) xc_client_link;
	bool			xc_cs_requirement_set; /* cs setter traps on 2nd call after success (host probe) */
	bool			xc_peer_req_set; /* any peer setter succeeded; a further setter traps (host probe C221) */
};

struct xpc_shmem_state {
	void *region;
	size_t length;
	bool readonly;
#ifdef __MACH__
	mach_port_t port;
#endif
};

struct xpc_rich_error_state {
	char *		desc;
	bool		can_retry;
};

struct xpc_session_state {
	char *		name;		/* NULL prints as (anonymous) */
	dispatch_queue_t queue;
	xpc_connection_t conn;		/* retained; NULL while inactive */
	void *		incoming_handler; /* copied block, may be NULL */
	void *		cancel_handler;	/* copied block, may be NULL */
	xpc_object_t	cancel_error;	/* retained rich error, may be NULL */
	xpc_object_t	endpoint;	/* endpoint sessions: retained until activated */
	xpc_object_t	self;		/* self-retain while the wire block can run */
	int		state;		/* 0 inactive, 1 active, 2 canceled */
	bool		adopted_conn;	/* conn was adopted, not created here */
	bool		cs_requirement_set; /* cs setter traps on 2nd call after success (host probe) */
	bool		peer_req_set; /* any peer requirement set; object-form setter then traps (host probe C221) */
};

struct xpc_listener_state {
	char *		name;
	dispatch_queue_t queue;
	xpc_connection_t conn;		/* retained listener connection */
	void *		incoming_handler; /* copied block, may be NULL */
	int		state;		/* 0 inactive, 1 active, 2 canceled */
};

struct xpc_peer_requirement_state {
	int		kind;		/* xpc_peer_requirement_kind below */
	char *		str;		/* entitlement / signing identifier */
	xpc_object_t	value;		/* entitlement-matches value (retained) */
	xpc_object_t	lwcr;		/* lwcr dictionary (retained) */
};

#define XPC_PEER_REQUIREMENT_ENTITLEMENT_EXISTS	1
#define XPC_PEER_REQUIREMENT_ENTITLEMENT_MATCHES	2
#define XPC_PEER_REQUIREMENT_TEAM_IDENTITY	3
#define XPC_PEER_REQUIREMENT_PLATFORM_IDENTITY	4
#define XPC_PEER_REQUIREMENT_LWCR			5

struct xpc_resource {
    	int			xr_type;
#define XPC_RESOURCE_FD		0x01
#define XPC_RESOURCE_SHMEM	0x02
#define XPC_RESOURCE_PORT	0x04
    	int			xr_disp;	/* MACH_MSG_TYPE_* for PORT */
    	union {
	    int 		xr_fd;
#ifdef __MACH__
	    mach_port_t		xr_port;
#endif
	};
};

struct xpc_resource_list {
	struct xpc_resource *	items;
	size_t			count;
	size_t			cap;
};

struct xpc_transport {
    	const char *		xt_name;
    	pthread_once_t		xt_initialized;
    	xpc_transport_init_t 	xt_init;
    	xpc_transport_listen_t 	xt_listen;
    	xpc_transport_lookup 	xt_lookup;
    	xpc_transport_port_to_string xt_port_to_string;
    	xpc_transport_port_compare xt_port_compare;
    	xpc_transport_release 	xt_release;
    	xpc_transport_send 	xt_send;
    	xpc_transport_recv	xt_recv;
    	xpc_transport_create_source xt_create_server_source;
    	xpc_transport_create_source xt_create_client_source;
};

struct xpc_service {
	xpc_port_t		xs_pipe;
	TAILQ_HEAD(, xpc_connection) xs_connections;
};

#define xo_str xo_u.str
#define xo_bool xo_u.b
#define xo_uint xo_u.ui
#define xo_int xo_u.i
#define xo_ptr xo_u.ptr
#define xo_d xo_u.d
#define xo_fd xo_u.fd
#define xo_uuid xo_u.uuid
#define xo_port xo_u.port
#define xo_array xo_u.array
#define xo_dict xo_u.dict

extern xpc_object_t xpc_mach_send_create(mach_port_t port);
extern xpc_object_t xpc_mach_recv_create(mach_port_t port);

__private_extern__ struct xpc_transport *xpc_get_transport();
__private_extern__ void xpc_set_transport(struct xpc_transport *);
__private_extern__ struct xpc_object *_xpc_prim_create(int type, xpc_u value,
    size_t size);
__private_extern__ xpc_object_t _xpc_rich_error_create(const char *desc,
    bool can_retry);
__private_extern__ void xpc_connection_set_invalidation_reason(
    struct xpc_connection *conn, const char *reason);
__private_extern__ struct xpc_object *_xpc_prim_create_flags(int type,
    xpc_u value, size_t size, uint16_t flags);
__private_extern__ void *_xpc_class_for_type(int type);
__private_extern__ void _xpc_init_immortal_isa(void);
__private_extern__ const char *_xpc_get_type_name(xpc_object_t obj);
__private_extern__ struct xpc_object *mpack2xpc(mpack_node_t node);
__private_extern__ void xpc2mpack(mpack_writer_t *writer, xpc_object_t xo);
__private_extern__ struct xpc_object *mpack2xpc_r(mpack_node_t node,
    struct xpc_resource *res, size_t nres, size_t *next);
__private_extern__ void xpc2mpack_r(mpack_writer_t *writer, xpc_object_t xo,
    struct xpc_resource_list *list);
__private_extern__ int xpc_resource_list_add(struct xpc_resource_list *list,
    int type, int disp, mach_port_t port, int fd);
__private_extern__ void xpc_object_destroy(struct xpc_object *xo);
__private_extern__ void xpc_connection_destroy(struct xpc_connection *conn);
__private_extern__ void xpc_connection_release_to_source(
    struct xpc_connection *conn, uint32_t remaining);
__private_extern__ void xpc_connection_recv_message(void *);
__private_extern__ void xpc_connection_recv_mach_message(void *);
__private_extern__ void *xpc_connection_new_peer(void *context,
    xpc_port_t local, xpc_port_t remote, dispatch_source_t src);
__private_extern__ void xpc_connection_destroy_peer(void *context);
__private_extern__ int xpc_pipe_send(xpc_object_t obj, uint64_t id,
    xpc_port_t local, xpc_port_t remote);
__private_extern__ int xpc_pipe_receive(xpc_port_t local, xpc_port_t *remote,
    xpc_object_t *result, uint64_t *id, struct xpc_credentials *creds);
int _xpc_service_spawn_or_lookup(const char *name, xpc_port_t *local,
    xpc_port_t *remote);
__private_extern__ xpc_object_t xpc_create_from_bplist(const uint8_t *buf,
    size_t length);

#endif	/* _LIBXPC_XPC_INTERNAL_H */
