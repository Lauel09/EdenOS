/*
 * Original code Copyright 2014-2015 iXsystems, Inc.
 * Changes for ravynOS Copyright (C) 2026 Zoe Knox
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

#include <string.h>
#include <sys/bsm/audit.h>
#include <bsm/libbsm.h>
#include <errno.h>
#include <xpc/xpc.h>
#include <stdatomic.h>
#include <Block.h>
#include "xpc_internal.h"
#include "../eden_unimpl.h"

#define XPC_CONNECTION_NEXT_ID(conn) (atomic_fetch_add(&conn->xc_last_id, 1))

static void xpc_send(xpc_connection_t xconn, xpc_object_t message, uint64_t id);
char *strerror(int);
char *strdup(const char *);

/* Fail every outstanding reply call with the error the host delivers when
 * the peer or the connection goes away. */
static void
xpc_connection_fail_pending(struct xpc_connection *conn, xpc_object_t error)
{
	struct xpc_pending_call *call;

	while ((call = TAILQ_FIRST(&conn->xc_pending)) != NULL) {
		TAILQ_REMOVE(&conn->xc_pending, call, xp_link);
		dispatch_async(call->xp_queue ? call->xp_queue :
		    conn->xc_target_queue, ^{
			call->xp_handler(error);
			Block_release(call->xp_handler);
			free(call);
		});
	}
}

#ifdef MACH
#include <mach/mach.h>
static int
xpc_alloc_local_port(xpc_port_t *out)
{
	mach_port_t mp;
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mp) != KERN_SUCCESS)
		return (-1);
	if (mach_port_insert_right(mach_task_self(), mp, mp, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS)
		return (-1);
	*out = (xpc_port_t)mp;
	return (0);
}
#endif

extern void *OBJC_CLASS_$_OS_xpc_object __asm__("_OBJC_CLASS_$_OS_xpc_object");

xpc_connection_t
xpc_connection_create(const char *name, dispatch_queue_t targetq)
{
	char *qname;
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn;

	if ((conn = malloc(sizeof(struct xpc_connection))) == NULL) {
		errno = ENOMEM;
		return (NULL);
	}

	memset(conn, 0, sizeof(struct xpc_connection));
	conn->xc_obj.isa = &OBJC_CLASS_$_OS_xpc_object;
	conn->xc_obj.xo_xpc_type = _XPC_TYPE_CONNECTION;
	conn->xc_obj.xo_refcnt = 1;
	conn->xc_last_id = 1;
	if (name != NULL && name[0] != '\0')
		conn->xc_name = strdup(name);
	if (name == NULL) {
		/* Anonymous listener: it belongs to this process, and the host
		 * reports this process's pid/uid/gid for it. */
		conn->xc_creds.xc_remote_pid = getpid();
		conn->xc_creds.xc_remote_euid = geteuid();
		conn->xc_creds.xc_remote_guid = getegid();
	}
	TAILQ_INIT(&conn->xc_peers);
	TAILQ_INIT(&conn->xc_clients);
	TAILQ_INIT(&conn->xc_pending);

	/* Create send queue */
	asprintf(&qname, "com.ravynos.xpc.connection.sendq.%p", conn);
	conn->xc_send_queue = dispatch_queue_create(qname, NULL);

	/* Create recv queue */
	asprintf(&qname, "com.ravynos.xpc.connection.recvq.%p", conn);
	conn->xc_recv_queue = dispatch_queue_create(qname, NULL);

	/* Target queue: as on macOS, the default is a private serial queue, not
	 * the main queue (a sync send from the main thread would deadlock, and a
	 * server's handlers would depend on the main queue draining). */
	asprintf(&qname, "com.ravynos.xpc.connection.targetq.%p", conn);
	conn->xc_default_target_queue = dispatch_queue_create(qname, NULL);
	conn->xc_target_queue = targetq ? targetq : conn->xc_default_target_queue;

	/* Receive queue is initially suspended */
	dispatch_suspend(conn->xc_recv_queue);

#ifdef MACH
	if (name == NULL) {
		/* Anonymous listener (SDK xpc/connection.h): own Mach port,
		 * no bootstrap registration. Endpoints carry this port. */
		if (xpc_alloc_local_port(&conn->xc_local_port) != 0) {
			errno = EPERM;
			return (NULL);
		}
		conn->xc_flags |= XPC_CONNECTION_MACH_SERVICE_LISTENER;
	}
#endif

	return ((xpc_connection_t)conn);
}

xpc_connection_t
xpc_connection_create_mach_service(const char *name, dispatch_queue_t targetq,
    uint64_t flags)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xpc_connection_create(name, targetq);
	if (conn == NULL)
		return (NULL);

	conn->xc_flags = flags;

	if (flags & XPC_CONNECTION_MACH_SERVICE_LISTENER) {
		/* A listener belongs to this process: the host reports this
		 * process's pid/uid/gid for it (named and anonymous alike). */
		conn->xc_creds.xc_remote_pid = getpid();
		conn->xc_creds.xc_remote_euid = geteuid();
		conn->xc_creds.xc_remote_guid = getegid();
		if (transport->xt_listen(name, &conn->xc_local_port) != 0) {
			/* As on macOS: a listener for a service launchd
			 * does not know still exists; resume delivers
			 * XPC_ERROR_CONNECTION_INVALID (host probe). */
			conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		}

		return ((xpc_connection_t)conn);
	}

	if (transport->xt_lookup(name, &conn->xc_local_port, &conn->xc_remote_port) != 0) {
		/* As on macOS, a missing service still yields a connection; its
		 * handlers get XPC_ERROR_CONNECTION_INVALID. */
		conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
	}

	return ((xpc_connection_t)conn);
}

xpc_connection_t
xpc_connection_create_from_endpoint(xpc_endpoint_t endpoint)
{
	struct xpc_connection *conn;
	struct xpc_object *xo = (struct xpc_object *)endpoint;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ENDPOINT ||
	    xo->xo_u.ui == 0)
		return (NULL);
	conn = (struct xpc_connection *)xpc_connection_create("", NULL);
	if (conn == NULL)
		return (NULL);
#ifdef MACH
	if (xpc_alloc_local_port(&conn->xc_local_port) != 0)
		return (NULL);
#endif
	conn->xc_remote_port = (xpc_port_t)(uintptr_t)xo->xo_u.ui;
	if (xo->xo_remote_conn != NULL) {
		struct xpc_connection *listener = xo->xo_remote_conn;
		conn->xc_listener = listener;
		TAILQ_INSERT_TAIL(&listener->xc_clients, conn, xc_client_link);
	}
	return ((xpc_connection_t)conn);
}

void
xpc_connection_set_target_queue(xpc_connection_t xconn,
    dispatch_queue_t targetq)
{
	struct xpc_connection *conn;

	debugf("connection=%p", xconn);
	conn = (struct xpc_connection *)xconn;
	conn->xc_target_queue = targetq ? targetq : conn->xc_default_target_queue;
}

void
xpc_connection_set_event_handler(xpc_connection_t xconn,
    xpc_handler_t handler)
{
	struct xpc_connection *conn;

	debugf("connection=%p", xconn);
	conn = (struct xpc_connection *)xconn;
	conn->xc_handler = (xpc_handler_t)Block_copy(handler);
}

void
xpc_connection_suspend(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	if (conn->xc_recv_source != NULL)
		dispatch_suspend(conn->xc_recv_source);
}

void
xpc_connection_resume(xpc_connection_t xconn)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn;

	debugf("connection=%p", xconn);
	conn = (struct xpc_connection *)xconn;

	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		xpc_handler_t handler = conn->xc_handler;
		dispatch_resume(conn->xc_recv_queue);
		if (handler != NULL) {
			dispatch_async(conn->xc_target_queue ? conn->xc_target_queue :
			    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
				handler(XPC_ERROR_CONNECTION_INVALID);
			});
		}
		return;
	}

	/* Create dispatch source for top-level connection */
	if (conn->xc_flags & XPC_CONNECTION_MACH_SERVICE_LISTENER) {
		conn->xc_recv_source = transport->xt_create_server_source(
		    conn->xc_local_port, conn, conn->xc_recv_queue);
		dispatch_resume(conn->xc_recv_source);
	} else {
		if (conn->xc_parent == NULL) {
			conn->xc_recv_source = transport->xt_create_client_source(
			    conn->xc_local_port, conn, conn->xc_recv_queue);
			dispatch_resume(conn->xc_recv_source);
#ifdef MACH
			if (conn->xc_remote_port != 0) {
				/* The peer's death is how a connection learns
				 * that it was interrupted (as on macOS).
				 * xc_remote_port is a send right, so request
				 * MACH_NOTIFY_DEAD_NAME (not NO_SENDERS, which
				 * requires a receive right and would fail with
				 * KERN_INVALID_RIGHT and trigger SEND_ONCE). */
				mach_port_t prev = MACH_PORT_NULL;
				kern_return_t nkr = mach_port_request_notification(
				    mach_task_self(),
				    (mach_port_t)conn->xc_remote_port,
				    MACH_NOTIFY_DEAD_NAME, 1,
				    (mach_port_t)conn->xc_local_port,
				    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
				if (nkr == KERN_SUCCESS && prev != MACH_PORT_NULL)
					mach_port_deallocate(mach_task_self(), prev);
			}
#endif
		}
	}

	dispatch_resume(conn->xc_recv_queue);
}

void
xpc_connection_send_message(xpc_connection_t xconn,
    xpc_object_t message)
{
	struct xpc_connection *conn;
	uint64_t id;

	conn = (struct xpc_connection *)xconn;
	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		if (conn->xc_handler != NULL &&
		    !(conn->xc_flags & XPC_CONNECTION_SEND_ERROR_SENT)) {
			xpc_handler_t handler = conn->xc_handler;
			conn->xc_flags |= XPC_CONNECTION_SEND_ERROR_SENT;
			dispatch_async(conn->xc_target_queue, ^{
				handler(XPC_ERROR_CONNECTION_INVALID);
			});
		}
		return;
	}
	if (((struct xpc_object *)message)->xo_flags & _XPC_IS_REPLY)
		id = ((struct xpc_object *)message)->xo_wire_id;
	else
		id = xpc_dictionary_get_uint64(message, XPC_SEQID);

	if (id == 0)
		id = XPC_CONNECTION_NEXT_ID(conn);

	/* The caller may release the message as soon as this returns. */
	xpc_retain(message);
	dispatch_async(conn->xc_send_queue, ^{
		xpc_send(xconn, message, id);
		xpc_release(message);
	});
}

void
xpc_connection_send_message_with_reply(xpc_connection_t xconn,
    xpc_object_t message, dispatch_queue_t targetq, xpc_handler_t handler)
{
	struct xpc_connection *conn;
	struct xpc_pending_call *call;

	conn = (struct xpc_connection *)xconn;
	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		dispatch_async(targetq ? targetq :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			handler(XPC_ERROR_CONNECTION_INVALID);
		});
		return;
	}
	call = malloc(sizeof(struct xpc_pending_call));
	call->xp_id = XPC_CONNECTION_NEXT_ID(conn);
	call->xp_handler = (xpc_handler_t)Block_copy(handler);
	call->xp_queue = targetq;
	TAILQ_INSERT_TAIL(&conn->xc_pending, call, xp_link);

	xpc_retain(message);
	((struct xpc_object *)message)->xo_flags |= _XPC_EXPECTS_REPLY;
	dispatch_async(conn->xc_send_queue, ^{
		xpc_send(xconn, message, call->xp_id);
		((struct xpc_object *)message)->xo_flags &= ~_XPC_EXPECTS_REPLY;
		xpc_release(message);
	});

}

xpc_object_t
xpc_connection_send_message_with_reply_sync(xpc_connection_t conn,
    xpc_object_t message)
{
	__block xpc_object_t result;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_send_message_with_reply(conn, message, NULL,
	    ^(xpc_object_t o) {
		result = o;
		dispatch_semaphore_signal(sem);
	});

	dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
	return (result);
}

void
xpc_connection_send_barrier(xpc_connection_t xconn, dispatch_block_t barrier)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	dispatch_sync(conn->xc_send_queue, barrier);
}

void
xpc_connection_cancel(xpc_connection_t connection)
{
	struct xpc_connection *conn;

	if (connection == NULL)
		return;
	conn = (struct xpc_connection *)connection;
	if (conn->xc_flags & XPC_CONNECTION_CANCELLED)
		return;
	conn->xc_flags |= XPC_CONNECTION_CANCELLED |
	    XPC_CONNECTION_INVALID_STATE;

	/* Pending replies owned by this connection are invalid; replies
	 * pending against its clients are interrupted (host probe). */
	xpc_connection_fail_pending(conn, XPC_ERROR_CONNECTION_INVALID);

	if (conn->xc_recv_source != NULL)
		dispatch_source_cancel(conn->xc_recv_source);

	/* As on macOS: the cancelled connection and its server-side children
	 * observe CONNECTION_INVALID; the receiving end observes INTERRUPTED
	 * through the Mach no-senders/dead-name notification. */
	if (conn->xc_handler != NULL &&
	    !(conn->xc_flags & XPC_CONNECTION_ERROR_SENT)) {
		xpc_handler_t handler = conn->xc_handler;
		conn->xc_flags |= XPC_CONNECTION_ERROR_SENT;
		dispatch_async(conn->xc_target_queue, ^{
			handler(XPC_ERROR_CONNECTION_INVALID);
		});
	}
	struct xpc_connection *peer;
	TAILQ_FOREACH(peer, &conn->xc_peers, xc_link) {
		xpc_handler_t ph = peer->xc_handler;
		if (ph == NULL || (peer->xc_flags & XPC_CONNECTION_ERROR_SENT))
			continue;
		peer->xc_flags |= XPC_CONNECTION_ERROR_SENT |
		    XPC_CONNECTION_INVALID_STATE;
		dispatch_async(peer->xc_target_queue, ^{
			ph(XPC_ERROR_CONNECTION_INVALID);
		});
	}
	/* In-process clients of this endpoint observe INTERRUPTED, exactly
	 * as a remote peer does when the Mach port goes away. */
	struct xpc_connection *client;
	TAILQ_FOREACH(client, &conn->xc_clients, xc_client_link) {
		xpc_handler_t ch = client->xc_handler;
		client->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		xpc_connection_fail_pending(client, XPC_ERROR_CONNECTION_INTERRUPTED);
		if (ch == NULL || (client->xc_flags & XPC_CONNECTION_ERROR_SENT))
			continue;
		client->xc_flags |= XPC_CONNECTION_ERROR_SENT;
		dispatch_async(client->xc_target_queue, ^{
			ch(XPC_ERROR_CONNECTION_INTERRUPTED);
		});
	}
#ifdef MACH
	/* Release the send right the listener holds, so peers waiting on the
	 * port receive the no-senders notification. */
	if (conn->xc_parent == NULL && conn->xc_local_port != 0) {
		mach_port_t port = (mach_port_t)conn->xc_local_port;
		dispatch_async(conn->xc_recv_queue, ^{
			(void)mach_port_deallocate(mach_task_self(), port);
		});
	}
#endif
}

const char *
xpc_connection_get_name(xpc_connection_t connection)
{
	struct xpc_connection *conn = (struct xpc_connection *)connection;

	/* Host probe: the name the connection was created with; NULL for an
	 * anonymous listener and for a connection made from an endpoint. */
	return (conn->xc_name);
}

uid_t
xpc_connection_get_euid(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	return (conn->xc_creds.xc_remote_euid);
}

gid_t
xpc_connection_get_egid(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	return (conn->xc_creds.xc_remote_guid);
}

pid_t
xpc_connection_get_pid(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	return (conn->xc_creds.xc_remote_pid);
}

au_asid_t
xpc_connection_get_asid(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = xconn;
	return (conn->xc_creds.xc_remote_asid);
}

void
xpc_connection_get_audit_token(xpc_connection_t xconn, audit_token_t *token)
{
	struct xpc_connection *conn;

	if (token == NULL)
		return;
	conn = (struct xpc_connection *)xconn;
	/* The peer's audit token arrives with each Mach message and is kept
	 * in xc_creds; zero before the first message (host probe). */
	*token = conn->xc_creds.xc_audit_token;
}

void
xpc_connection_set_context(xpc_connection_t xconn, void *ctx)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	conn->xc_context = ctx;
}

void *
xpc_connection_get_context(xpc_connection_t xconn)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	return (conn->xc_context);
}

void
xpc_connection_set_finalizer_f(xpc_connection_t connection,
    xpc_finalizer_t finalizer)
{
	/* INFO_NEEDED: connections are never freed yet (xpc_object_destroy
	 * keeps them for queued handler blocks), so a finalizer cannot run. */
	EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_finalizer_f);
}

xpc_endpoint_t
xpc_endpoint_create(xpc_connection_t connection)
{
	struct xpc_connection *conn = (struct xpc_connection *)connection;
	xpc_u val;

	if (conn == NULL || conn->xc_local_port == 0)
		return (NULL);
	/* Endpoint prim object holds the listener Mach port and, for
	 * in-process peers, the listener connection itself. In-process
	 * (and same-task) peers connect via create_from_endpoint; sending
	 * an endpoint through mpack to another process needs Mach right
	 * transfer in xpc_pipe (INFO_NEEDED, Docs/compat/F1.md). */
	val.ui = (uint64_t)(uintptr_t)conn->xc_local_port;
	{
		xpc_endpoint_t ep = (xpc_endpoint_t)_xpc_prim_create(
		    _XPC_TYPE_ENDPOINT, val, 1);
		if (ep != NULL)
			((struct xpc_object *)ep)->xo_remote_conn =
			    xpc_retain(connection);
		return (ep);
	}
}

void
xpc_main(xpc_connection_handler_t handler)
{

	dispatch_main();
}

/* As on macOS, XPC transactions are launchd (vproc) transactions. */
extern void _vproc_transaction_begin(void);
extern void _vproc_transaction_end(void);

void
xpc_transaction_begin(void)
{
	_vproc_transaction_begin();
}

void
xpc_transaction_end(void)
{
	_vproc_transaction_end();
}

static void
xpc_send(xpc_connection_t xconn, xpc_object_t message, uint64_t id)
{
	struct xpc_connection *conn;
	int err;

	debugf("connection=%p, message=%p, id=%lu", xconn, message, id);

	conn = (struct xpc_connection *)xconn;
	if (xpc_pipe_send(message, id, conn->xc_local_port,
	    conn->xc_remote_port) != 0)
		debugf("send failed: %s", strerror(errno));
}

#ifdef MACH
static void
xpc_connection_set_credentials(struct xpc_connection *conn, audit_token_t *tok)
{
	uid_t uid;
	gid_t gid;
	pid_t pid;
	au_asid_t asid;

	if (tok == NULL)
		return;

	audit_token_to_au32(*tok, NULL, &uid, &gid, NULL, NULL, &pid, &asid,
	    NULL);

	conn->xc_creds.xc_remote_euid = uid;
	conn->xc_creds.xc_remote_guid = gid;
	conn->xc_creds.xc_remote_pid = pid;
	conn->xc_creds.xc_remote_asid = asid;
}
#endif

struct xpc_connection *
xpc_connection_get_peer(void *context, xpc_port_t port)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn, *peer;

	conn = context;
	TAILQ_FOREACH(peer, &conn->xc_peers, xc_link) {
		if (transport->xt_port_compare(port,
		    peer->xc_remote_port)) {
			return (peer);
		}
	}

	return (NULL);
}

void *
xpc_connection_new_peer(void *context, xpc_port_t local, xpc_port_t remote, dispatch_source_t src)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn, *peer;

	conn = context;
	peer = (struct xpc_connection *)xpc_connection_create(NULL, NULL);
	peer->xc_parent = conn;
	/* create(NULL) allocated a fresh anonymous-listener port + flag;
	 * the peer uses the listener's local port instead. */
	peer->xc_flags &= ~XPC_CONNECTION_MACH_SERVICE_LISTENER;
#ifdef MACH
	if (peer->xc_local_port != 0 && (xpc_port_t)peer->xc_local_port != local)
		mach_port_deallocate(mach_task_self(), (mach_port_t)peer->xc_local_port);
#endif
	peer->xc_local_port = local;
	peer->xc_remote_port = remote;
	peer->xc_recv_source = src;

	TAILQ_INSERT_TAIL(&conn->xc_peers, peer, xc_link);

	if (src) {
		dispatch_set_context(src, peer);
		dispatch_resume(src);
		dispatch_async(conn->xc_target_queue, ^{
		    conn->xc_handler(peer);
		});
	}

	return (peer);
}

void
xpc_connection_destroy_peer(void *context)
{
	struct xpc_connection *conn, *parent;

	conn = context;
	parent = conn->xc_parent;

	if (conn->xc_parent != NULL) {
		dispatch_async(parent->xc_target_queue, ^{
		    conn->xc_handler((xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
		});

		TAILQ_REMOVE(&parent->xc_peers, conn, xc_link);
	}

	dispatch_release(conn->xc_recv_source);
}

static void
xpc_connection_dispatch_callback(struct xpc_connection *conn,
    xpc_object_t result, uint64_t id)
{
	struct xpc_pending_call *call;

	if (xpc_get_type(result) == XPC_TYPE_DICTIONARY &&
	    !(((struct xpc_object *)result)->xo_flags & _XPC_IMMORTAL))
		((struct xpc_object *)result)->xo_remote_conn =
		    xpc_retain((xpc_object_t)conn);

	TAILQ_FOREACH(call, &conn->xc_pending, xp_link) {
		if (call->xp_id == id) {
			dispatch_async(call->xp_queue ? call->xp_queue :
			    conn->xc_target_queue, ^{
			    call->xp_handler(result);
			    TAILQ_REMOVE(&conn->xc_pending, call,
				xp_link);
			    Block_release(call->xp_handler);
			    free(call);
			});
			return;
		}
	}

	if (conn->xc_handler) {
		debugf("yes");
		dispatch_async(conn->xc_target_queue, ^{
		    debugf("calling handler=%p", conn->xc_handler);
		    conn->xc_handler(result);
		});
	}
}

void
xpc_connection_recv_message(void *context)
{
	struct xpc_pending_call *call;
	struct xpc_connection *conn;
	struct xpc_credentials creds;
	xpc_object_t result;
	xpc_port_t remote;
	uint64_t id;
	int err;

	debugf("connection=%p", context);

	conn = context;
	err = xpc_pipe_receive(conn->xc_local_port, &remote, &result, &id,
	    &creds);

	if (err < 0)
		return;

	if (err == 0) {
		/* The peer's port died: deliver INTERRUPTED, then stop. */
		conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		dispatch_source_cancel(conn->xc_recv_source);
		xpc_connection_fail_pending(conn, XPC_ERROR_CONNECTION_INTERRUPTED);
		if (conn->xc_handler != NULL &&
		    !(conn->xc_flags & XPC_CONNECTION_ERROR_SENT)) {
			xpc_handler_t handler = conn->xc_handler;
			conn->xc_flags |= XPC_CONNECTION_ERROR_SENT;
			dispatch_async(conn->xc_target_queue, ^{
				handler(XPC_ERROR_CONNECTION_INTERRUPTED);
			});
		}
		return;
	}

	debugf("msg=%p, id=%lu", result, id);

	conn->xc_creds = creds;

	xpc_connection_dispatch_callback(conn, result, id);
}

void
xpc_connection_recv_mach_message(void *context)
{
	struct xpc_transport *transport = xpc_get_transport();

	struct xpc_connection *conn, *peer;
	struct xpc_credentials creds;
	xpc_object_t result;
	xpc_port_t remote;
	uint64_t id;
	int err;

	debugf("connection=%p", context);

	conn = context;
	/* A zero return means the transport consumed a port notification
	 * (no senders / dead name), not a message: there is no result to
	 * dispatch. A negative return is a transport error. */
	if (xpc_pipe_receive(conn->xc_local_port, &remote, &result, &id,
	    &creds) <= 0)
		return;

	debugf("message=%p, id=%lu, remote=%s", result, id,
	    transport->xt_port_to_string(remote));

	peer = xpc_connection_get_peer(context, remote);
	if (!peer) {
		debugf("new peer on port %s",
		    transport->xt_port_to_string(remote));
		peer = xpc_connection_new_peer(context, conn->xc_local_port, remote, NULL);
		peer->xc_creds = creds;

		dispatch_async(conn->xc_target_queue, ^{
		    conn->xc_handler(peer);
		    xpc_connection_dispatch_callback(peer, result, id);
		});
	} else {
		peer->xc_creds = creds;
		xpc_connection_dispatch_callback(peer, result, id);
	}
}