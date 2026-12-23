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
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>
#include <limits.h>
#include <fcntl.h>
#include <spawn.h>
#include <mach-o/dyld.h>
#include <sys/bsm/audit.h>
#include <bsm/libbsm.h>
#include <errno.h>
#include <xpc/xpc.h>
#include <xpc/launchd.h>
#include <stdatomic.h>
#include <pthread.h>
#include <Block.h>
#ifdef MACH
#include <servers/bootstrap.h>
#endif
#include "xpc_internal.h"

extern char **environ;
extern int _xpc_pipe_interface_routine(xpc_pipe_t pipe, uint64_t routine,
    xpc_object_t msg, xpc_object_t *reply, uint64_t flags);

#define EDEN_B14_ROUTINE_SPAWN_XPC_SERVICE 0x340

extern char *strstr(const char *, const char *);

#define XPC_CONNECTION_NEXT_ID(conn) (atomic_fetch_add(&conn->xc_last_id, 1))

/* Serializes the peer/client lists shared between a listener and its
 * children. Never held across a release (may recurse into destroy). */
static pthread_mutex_t xpc_conn_lock = PTHREAD_MUTEX_INITIALIZER;

/* Claim a one-shot connection flag: true for exactly one caller, also when a
 * dead-name notification and an explicit cancel race. */
static bool
xpc_connection_claim_flag(struct xpc_connection *conn, uint64_t flag)
{
	bool claimed;

	pthread_mutex_lock(&xpc_conn_lock);
	claimed = (conn->xc_flags & flag) == 0;
	if (claimed)
		conn->xc_flags |= flag;
	pthread_mutex_unlock(&xpc_conn_lock);
	return (claimed);
}

static void xpc_send(xpc_connection_t xconn, xpc_object_t message, uint64_t id);
char *strerror(int);
char *strdup(const char *);

/* Serializes the pending-reply lists: the send path inserts, the receive
 * path and cancel remove, and the reply handler runs on its own queue. */
static pthread_mutex_t xpc_pending_lock = PTHREAD_MUTEX_INITIALIZER;

/* Fail every outstanding reply call with the error the host delivers when
 * the peer or the connection goes away. */
static void
xpc_connection_fail_pending(struct xpc_connection *conn, xpc_object_t error)
{
	struct xpc_pending_call *call;
	TAILQ_HEAD(, xpc_pending_call) failed;

	TAILQ_INIT(&failed);
	pthread_mutex_lock(&xpc_pending_lock);
	while ((call = TAILQ_FIRST(&conn->xc_pending)) != NULL) {
		TAILQ_REMOVE(&conn->xc_pending, call, xp_link);
		TAILQ_INSERT_TAIL(&failed, call, xp_link);
	}
	pthread_mutex_unlock(&xpc_pending_lock);

	while ((call = TAILQ_FIRST(&failed)) != NULL) {
		TAILQ_REMOVE(&failed, call, xp_link);
		/* Same queue rule as a delivered reply (host probe): the
		 * queue given at send time, else the global queue. */
		dispatch_async(call->xp_queue ? call->xp_queue :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			call->xp_handler(error);
			Block_release(call->xp_handler);
			free(call);
		});
	}
}

/* Fail the one pending call with this id (a message that could not be sent). */
static void
xpc_connection_fail_call(struct xpc_connection *conn, uint64_t id,
    xpc_object_t error)
{
	struct xpc_pending_call *call, *found = NULL;

	pthread_mutex_lock(&xpc_pending_lock);
	TAILQ_FOREACH(call, &conn->xc_pending, xp_link) {
		if (call->xp_id == id) {
			found = call;
			break;
		}
	}
	if (found != NULL)
		TAILQ_REMOVE(&conn->xc_pending, found, xp_link);
	pthread_mutex_unlock(&xpc_pending_lock);

	if (found == NULL)
		return;
	dispatch_async(found->xp_queue ? found->xp_queue :
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		found->xp_handler(error);
		Block_release(found->xp_handler);
		free(found);
	});
}

#ifdef MACH
#include <mach/mach.h>
#include <mach/notify.h>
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

/* A listener belongs to this process, so its credentials are this
 * process's: the host reports its own pid/uid/gid and audit session for it
 * (host probe C174 rt compares them with the peer's). */
static void
xpc_connection_set_self_credentials(struct xpc_connection *conn)
{
	conn->xc_creds.xc_remote_pid = getpid();
	conn->xc_creds.xc_remote_euid = geteuid();
	conn->xc_creds.xc_remote_guid = getegid();
#ifdef __MACH__
	{
		audit_token_t tok;
		mach_msg_type_number_t cnt = TASK_AUDIT_TOKEN_COUNT;

		if (task_info(mach_task_self(), TASK_AUDIT_TOKEN,
		    (task_info_t)&tok, &cnt) == KERN_SUCCESS) {
			conn->xc_creds.xc_audit_token = tok;
			conn->xc_creds.xc_remote_asid = (au_asid_t)tok.val[6];
		}
	}
#endif
}

xpc_connection_t
xpc_connection_create(const char *name, dispatch_queue_t targetq)
{
	char qname[96];
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn;

	if ((conn = malloc(sizeof(struct xpc_connection))) == NULL) {
		errno = ENOMEM;
		return (NULL);
	}

	memset(conn, 0, sizeof(struct xpc_connection));
	conn->xc_obj.isa = _xpc_class_for_type(_XPC_TYPE_CONNECTION);
	conn->xc_obj.xo_xpc_type = _XPC_TYPE_CONNECTION;
	conn->xc_obj.xo_refcnt = 1;
	conn->xc_last_id = 1;
	if (name != NULL && name[0] != '\0') {
		conn->xc_name = strdup(name);
		/* Host probe (C207): a named client connection reports
		 * pid 0 and euid/egid -1 until a peer is connected;
		 * endpoint connections keep the zeroed credentials. */
		conn->xc_creds.xc_remote_euid = (uid_t)-1;
		conn->xc_creds.xc_remote_guid = (gid_t)-1;
		/* Host probe C221: a named client reports asid -1 too. */
		conn->xc_creds.xc_remote_asid = (au_asid_t)-1;
		/* Host probe C217: its audit token is all -1 except pid 0. */
		for (int i = 0; i < 8; i++)
			if (i != 5)
				conn->xc_creds.xc_audit_token.val[i] = 0xFFFFFFFFu;
	}
	if (name == NULL) {
		/* Anonymous listener: it belongs to this process. */
		xpc_connection_set_self_credentials(conn);
	}
	TAILQ_INIT(&conn->xc_peers);
	TAILQ_INIT(&conn->xc_clients);
	TAILQ_INIT(&conn->xc_pending);
	TAILQ_INIT(&conn->xc_deferred);
	/* A new connection is inactive until the first xpc_connection_resume. */
	conn->xc_suspend_count = 1;

	/* Create send queue */
	snprintf(qname, sizeof(qname), "com.edenos.xpc.connection.sendq.%p", conn);
	conn->xc_send_queue = dispatch_queue_create(qname, NULL);

	/* Sends issued before the first resume/activate are held here
	 * until activation (host probe C113); suspend() does not hold
	 * sends, only receives. */
	snprintf(qname, sizeof(qname), "com.edenos.xpc.connection.heldq.%p", conn);
	conn->xc_held_queue = dispatch_queue_create(qname, NULL);
	dispatch_suspend(conn->xc_held_queue);

	/* Create recv queue */
	snprintf(qname, sizeof(qname), "com.edenos.xpc.connection.recvq.%p", conn);
	conn->xc_recv_queue = dispatch_queue_create(qname, NULL);

	/* Target queue: as on macOS, the default is a private serial queue, not
	 * the main queue (a sync send from the main thread would deadlock, and a
	 * server's handlers would depend on the main queue draining). */
	snprintf(qname, sizeof(qname), "com.edenos.xpc.connection.targetq.%p", conn);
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
		/* A listener belongs to this process (named and anonymous
		 * alike). */
		xpc_connection_set_self_credentials(conn);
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
		 * handlers get XPC_ERROR_CONNECTION_INVALID. Host probe
		 * C113: its invalidation reason names the failed lookup
		 * with ESRCH. */
		conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		xpc_connection_set_invalidation_reason(conn,
		    "failed at lookup with error 3 - No such process");
	} else {
		conn->xc_remote_owned = true;
	}

	return ((xpc_connection_t)conn);
}

xpc_connection_t
xpc_connection_create_from_endpoint(xpc_endpoint_t endpoint)
{
	struct xpc_connection *conn;
	struct xpc_object *xo = (struct xpc_object *)endpoint;

	/* Host probe C231: a NULL endpoint traps. */
	if (xo == NULL)
		__builtin_trap();
	if (xo->xo_xpc_type != _XPC_TYPE_ENDPOINT || xo->xo_u.ui == 0)
		return (NULL);
	conn = (struct xpc_connection *)xpc_connection_create("", NULL);
	if (conn == NULL)
		return (NULL);
#ifdef MACH
	if (xpc_alloc_local_port(&conn->xc_local_port) != 0)
		return (NULL);
	/* The connection owns its own send right on the endpoint's port;
	 * the endpoint keeps its own (see xpc_endpoint_create). Failure
	 * to acquire one (dead listener port) still vends a connection,
	 * as on the host: its sends simply fail (C111 endpoint_edges). */
	if (mach_port_mod_refs(mach_task_self(),
	    (mach_port_t)(uintptr_t)xo->xo_u.ui, MACH_PORT_RIGHT_SEND, 1)
	    == KERN_SUCCESS)
		conn->xc_remote_owned = true;
#endif
	conn->xc_remote_port = (xpc_port_t)(uintptr_t)xo->xo_u.ui;
	if (xo->xo_remote_conn != NULL) {
		struct xpc_connection *listener = xo->xo_remote_conn;
		pthread_mutex_lock(&xpc_conn_lock);
		conn->xc_listener = listener;
		if ((listener->xc_flags & XPC_CONNECTION_CANCELLED) != 0)
			conn->xc_flags |= XPC_CONNECTION_LISTENER_DEAD;
		TAILQ_INSERT_TAIL(&listener->xc_clients, conn, xc_client_link);
		pthread_mutex_unlock(&xpc_conn_lock);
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
	xpc_handler_t old;

	debugf("connection=%p", xconn);
	conn = (struct xpc_connection *)xconn;
	old = conn->xc_handler;
	conn->xc_handler = (xpc_handler_t)Block_copy(handler);
	if (old != NULL)
		Block_release(old);
}

void
xpc_connection_suspend(xpc_connection_t xconn)
{
	struct xpc_connection *conn;
	int count;

	conn = (struct xpc_connection *)xconn;
	if (conn == NULL || (conn->xc_flags & XPC_CONNECTION_CANCELLED))
		return;
	pthread_mutex_lock(&xpc_conn_lock);
	count = ++conn->xc_suspend_count;
	pthread_mutex_unlock(&xpc_conn_lock);
	if (count == 1 && conn->xc_recv_source != NULL &&
	    !conn->xc_source_suspended) {
		dispatch_suspend(conn->xc_recv_source);
		conn->xc_source_suspended = true;
	}
}

static void xpc_connection_resume_held(struct xpc_connection *conn);
static void xpc_connection_drain_deferred(struct xpc_connection *conn);

void
xpc_connection_resume(xpc_connection_t xconn)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_connection *conn;
	dispatch_source_t src = NULL;
	int count;

	debugf("connection=%p", xconn);
	conn = (struct xpc_connection *)xconn;
	if (conn == NULL || (conn->xc_flags & XPC_CONNECTION_CANCELLED))
		return;

	/* Host probe C221: an unmatched resume traps, matching a
	 * second dispatch_resume on the host. */
	if (conn->xc_suspend_count <= 0)
		__builtin_trap();
	pthread_mutex_lock(&xpc_conn_lock);
	count = conn->xc_suspend_count > 0 ? --conn->xc_suspend_count : 0;
	if (count == 0)
		conn->xc_draining = true;
	pthread_mutex_unlock(&xpc_conn_lock);
	if (count > 0)
		return;

	if (conn->xc_started) {
		if (conn->xc_recv_source != NULL && conn->xc_source_suspended) {
			dispatch_resume(conn->xc_recv_source);
			conn->xc_source_suspended = false;
		}
		xpc_connection_drain_deferred(conn);
		return;
	}

	/* xpc_connection_create(name) defers the Mach lookup to the
	 * first resume (the host connects lazily); without a port the
	 * receive source cannot be created. A failed lookup takes the
	 * INVALID_STATE branch below, as create_mach_service does. */
	if (conn->xc_local_port == 0 && conn->xc_name != NULL &&
	    conn->xc_parent == NULL &&
	    !(conn->xc_flags & (XPC_CONNECTION_MACH_SERVICE_LISTENER |
	    XPC_CONNECTION_INVALID_STATE))) {
		int lrc = transport->xt_lookup(conn->xc_name,
		    &conn->xc_local_port, &conn->xc_remote_port);
		if (lrc != 0)
			lrc = _xpc_service_spawn_or_lookup(conn->xc_name,
			    &conn->xc_local_port, &conn->xc_remote_port);
		if (lrc != 0) {
			conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
			xpc_connection_set_invalidation_reason(conn,
			    "failed at lookup with error 3 - No such process");
		} else {
			conn->xc_remote_owned = true;
		}
	}

	conn->xc_started = 1;

	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		pthread_mutex_lock(&xpc_conn_lock);
		conn->xc_draining = false;
		pthread_mutex_unlock(&xpc_conn_lock);
		dispatch_resume(conn->xc_recv_queue);
		xpc_connection_resume_held(conn);
		xpc_retain((xpc_object_t)conn);
		dispatch_async(conn->xc_target_queue ? conn->xc_target_queue :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			xpc_handler_t handler = conn->xc_handler;
			if (handler != NULL)
				handler(XPC_ERROR_CONNECTION_INVALID);
			xpc_release((xpc_object_t)conn);
		});
		return;
	}

	/* Create dispatch source for top-level connection */
	if (conn->xc_flags & XPC_CONNECTION_MACH_SERVICE_LISTENER) {
		src = transport->xt_create_server_source(
		    conn->xc_local_port, conn, conn->xc_recv_queue);
	} else if (conn->xc_parent == NULL) {
		src = transport->xt_create_client_source(
		    conn->xc_local_port, conn, conn->xc_recv_queue);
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
	if (src != NULL) {
		/* The source owns one reference, dropped by its cancel
		 * handler (xpc_connection_destroy_peer). */
		conn->xc_recv_source = src;
		conn->xc_source_active = true;
		xpc_retain((xpc_object_t)conn);
		dispatch_resume(src);
	}

	dispatch_resume(conn->xc_recv_queue);
	xpc_connection_resume_held(conn);
	xpc_connection_drain_deferred(conn);
}

static void
xpc_connection_resume_held(struct xpc_connection *conn)
{
	if (conn->xc_held_queue == NULL)
		return;
	if (!atomic_exchange(&conn->xc_held_resumed, true))
		dispatch_resume(conn->xc_held_queue);
}

static void
xpc_connection_send_async(struct xpc_connection *conn, void (^work)(void))
{
	if (conn->xc_started) {
		dispatch_async(conn->xc_send_queue, work);
	} else {
		dispatch_async(conn->xc_held_queue, ^{
			dispatch_async(conn->xc_send_queue, work);
		});
	}
}

void
xpc_connection_send_message(xpc_connection_t xconn,
    xpc_object_t message)
{
	struct xpc_connection *conn;
	uint64_t id;

	/* Host probe C231: sending a NULL message traps. */
	if (message == NULL)
		__builtin_trap();
	conn = (struct xpc_connection *)xconn;
	conn->xc_connected = true;
	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		/* Host probe C111 cancel_sends: after a cancel already
		 * delivered CONNECTION_INVALID, later sends do not
		 * deliver it again. */
		if (conn->xc_handler != NULL &&
		    (conn->xc_flags & XPC_CONNECTION_ERROR_SENT) == 0 &&
		    xpc_connection_claim_flag(conn,
			XPC_CONNECTION_SEND_ERROR_SENT)) {
			xpc_retain((xpc_object_t)conn);
			dispatch_async(conn->xc_target_queue, ^{
				xpc_handler_t handler = conn->xc_handler;
				if (handler != NULL)
					handler(XPC_ERROR_CONNECTION_INVALID);
				xpc_release((xpc_object_t)conn);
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
	xpc_retain((xpc_object_t)conn);
	xpc_connection_send_async(conn, ^{
		xpc_send((xpc_connection_t)conn, message, id);
		xpc_release(message);
		xpc_release((xpc_object_t)conn);
	});
}

void
xpc_connection_send_message_with_reply(xpc_connection_t xconn,
    xpc_object_t message, dispatch_queue_t targetq, xpc_handler_t handler)
{
	struct xpc_connection *conn;
	struct xpc_pending_call *call;
	uint64_t id;

	/* Host probe C231: sending a NULL message traps. */
	if (message == NULL)
		__builtin_trap();
	conn = (struct xpc_connection *)xconn;
	conn->xc_connected = true;
	if (conn->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		xpc_handler_t h = (xpc_handler_t)Block_copy(handler);
		dispatch_async(targetq ? targetq :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			h(XPC_ERROR_CONNECTION_INVALID);
			Block_release(h);
		});
		return;
	}
	call = malloc(sizeof(struct xpc_pending_call));
	call->xp_id = XPC_CONNECTION_NEXT_ID(conn);
	call->xp_handler = (xpc_handler_t)Block_copy(handler);
	call->xp_queue = targetq;
	pthread_mutex_lock(&xpc_pending_lock);
	TAILQ_INSERT_TAIL(&conn->xc_pending, call, xp_link);
	pthread_mutex_unlock(&xpc_pending_lock);

	id = call->xp_id;
	xpc_retain(message);
	xpc_retain((xpc_object_t)conn);
	xpc_connection_send_async(conn, ^{
		/* The flag is per send, set just before this send is
		 * serialized: two sends of the same message object each
		 * get their own reply port (host probe C320 barrier 5). */
		((struct xpc_object *)message)->xo_flags |= _XPC_EXPECTS_REPLY;
		xpc_send((xpc_connection_t)conn, message, id);
		((struct xpc_object *)message)->xo_flags &= ~_XPC_EXPECTS_REPLY;
		xpc_release(message);
		xpc_release((xpc_object_t)conn);
	});

}

xpc_object_t
xpc_connection_send_message_with_reply_sync(xpc_connection_t conn,
    xpc_object_t message)
{
	__block xpc_object_t result = NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_send_message_with_reply(conn, message, NULL,
	    ^(xpc_object_t o) {
		/* The reply is released once this handler returns; the
		 * caller of the sync call owns what it gets (XPC_RETURNS_
		 * RETAINED in the SDK header). */
		result = xpc_retain(o);
		dispatch_semaphore_signal(sem);
	});

	dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
	dispatch_release(sem);
	return (result);
}

void
xpc_connection_send_barrier(xpc_connection_t xconn, dispatch_block_t barrier)
{
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)xconn;
	/* Host probe C111 barrier_flush: the barrier is enqueued, not
	 * synchronous - it runs after prior sends when the send queue
	 * gets to it, and the call returns first. Host probe C332
	 * mainq 5: it then runs on the connection's target queue. */
	xpc_retain((xpc_object_t)conn);
	xpc_connection_send_async(conn, ^{
		dispatch_queue_t tq = conn->xc_target_queue != NULL ?
		    conn->xc_target_queue :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);

		dispatch_async(tq, barrier);
		xpc_release((xpc_object_t)conn);
	});
}

/* A client observes INTERRUPTED when its server side goes away: its
 * event handler gets the error once and outstanding replies fail with it
 * (host probes C174 cancel2, C182 reply). The connection stays usable. */
static void
xpc_connection_interrupt_client(struct xpc_connection *client)
{
	xpc_connection_fail_pending(client, XPC_ERROR_CONNECTION_INTERRUPTED);
	if (client->xc_handler != NULL &&
	    (client->xc_flags & XPC_CONNECTION_INVALID_SENT) == 0 &&
	    xpc_connection_claim_flag(client, XPC_CONNECTION_ERROR_SENT)) {
		xpc_retain((xpc_object_t)client);
		dispatch_async(client->xc_target_queue, ^{
			if (client->xc_handler != NULL)
				client->xc_handler(
				    XPC_ERROR_CONNECTION_INTERRUPTED);
			xpc_release((xpc_object_t)client);
		});
	}
}

/* Watch a remote service's PID so that when launchd reclaims a MachServices
 * receive right (via MACH_NOTIFY_PORT_DESTROYED) upon service crash/SIGKILL,
 * the client connection still receives XPC_ERROR_CONNECTION_INTERRUPTED. */
static void
xpc_connection_watch_remote_pid(struct xpc_connection *conn, pid_t pid)
{
	dispatch_source_t old_src = NULL;
	dispatch_source_t src;

	if (conn == NULL || conn->xc_is_peer || conn->xc_listener != NULL ||
	    (conn->xc_flags & XPC_CONNECTION_MACH_SERVICE_LISTENER) != 0)
		return;
	if (pid <= 1 || pid == getpid())
		return;

	pthread_mutex_lock(&xpc_conn_lock);
	if ((conn->xc_flags & XPC_CONNECTION_CANCELLED) != 0) {
		pthread_mutex_unlock(&xpc_conn_lock);
		return;
	}
	if (conn->xc_proc_source != NULL && conn->xc_proc_pid == pid) {
		pthread_mutex_unlock(&xpc_conn_lock);
		return;
	}
	old_src = conn->xc_proc_source;
	conn->xc_proc_source = NULL;

	src = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC,
	    (uintptr_t)pid, DISPATCH_PROC_EXIT, conn->xc_target_queue);
	if (src == NULL) {
		pthread_mutex_unlock(&xpc_conn_lock);
		if (old_src != NULL)
			dispatch_source_cancel(old_src);
		return;
	}
	conn->xc_proc_source = src;
	conn->xc_proc_pid = pid;
	xpc_retain((xpc_object_t)conn);
	pthread_mutex_unlock(&xpc_conn_lock);

	if (old_src != NULL)
		dispatch_source_cancel(old_src);

	dispatch_source_set_event_handler(src, ^{
		bool should_fire = false;

		pthread_mutex_lock(&xpc_conn_lock);
		if (conn->xc_proc_source == src &&
		    (conn->xc_flags & XPC_CONNECTION_CANCELLED) == 0) {
			conn->xc_proc_source = NULL;
			should_fire = true;
		}
		pthread_mutex_unlock(&xpc_conn_lock);
		if (should_fire)
			xpc_connection_interrupt_client(conn);
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_release(src);
		xpc_release((xpc_object_t)conn);
	});
	dispatch_resume(src);
}

void
xpc_connection_cancel(xpc_connection_t connection)
{
	struct xpc_connection *conn;
	struct xpc_connection **peers = NULL, **clients = NULL;
	struct xpc_connection *p;
	dispatch_source_t proc_src = NULL;
	size_t npeers = 0, nclients = 0, i;

	if (connection == NULL)
		return;
	/* Hold a reference across the cancel: cancelling the receive
	 * source can destroy the connection (via its cancel handler)
	 * while this call is still using it (C111 peer_recreate). */
	xpc_retain(connection);
	conn = (struct xpc_connection *)connection;
	pthread_mutex_lock(&xpc_conn_lock);
	if (conn->xc_flags & XPC_CONNECTION_CANCELLED) {
		pthread_mutex_unlock(&xpc_conn_lock);
		xpc_release(connection);
		return;
	}
	conn->xc_flags |= XPC_CONNECTION_CANCELLED |
	    XPC_CONNECTION_INVALID_STATE;
	proc_src = conn->xc_proc_source;
	conn->xc_proc_source = NULL;
	pthread_mutex_unlock(&xpc_conn_lock);
	if (proc_src != NULL)
		dispatch_source_cancel(proc_src);
	/* Host probe C113: an explicit cancel is recorded as the
	 * invalidation reason (a prior lookup failure keeps its own). */
	xpc_connection_set_invalidation_reason(conn,
	    "xpc_connection_cancel()");
	xpc_connection_resume_held(conn);

	/* Pending replies owned by this connection are invalid; replies
	 * pending against its clients are interrupted (host probe). */
	xpc_connection_fail_pending(conn, XPC_ERROR_CONNECTION_INVALID);

	if (conn->xc_recv_source != NULL) {
		/* A suspended source cannot deliver its cancel handler. */
		if (conn->xc_source_suspended) {
			dispatch_resume(conn->xc_recv_source);
			conn->xc_source_suspended = false;
		}
		dispatch_source_cancel(conn->xc_recv_source);
	}

	/* As on macOS: the cancelled connection observes CONNECTION_INVALID.
	 * Its peers are cancelled the same way (INVALID); its in-process
	 * clients observe INTERRUPTED, exactly as a remote peer does when the
	 * Mach port goes away. The INVALID event is terminal and uses its own
	 * flag: a client that already saw INTERRUPTED still gets it (host
	 * probe C174 cancel2). */
	if (conn->xc_handler != NULL &&
	    xpc_connection_claim_flag(conn, XPC_CONNECTION_INVALID_SENT)) {
		xpc_retain((xpc_object_t)conn);
		dispatch_async(conn->xc_target_queue, ^{
			xpc_handler_t handler = conn->xc_handler;
			if (handler != NULL)
				handler(XPC_ERROR_CONNECTION_INVALID);
			xpc_release((xpc_object_t)conn);
		});
	}

	/* Snapshot both lists under the lock: a peer's cancel handler runs
	 * concurrently and removes entries (never hold the lock across a
	 * cancel or a release). */
	pthread_mutex_lock(&xpc_conn_lock);
	TAILQ_FOREACH(p, &conn->xc_peers, xc_link)
		npeers++;
	TAILQ_FOREACH(p, &conn->xc_clients, xc_client_link)
		nclients++;
	if (npeers > 0)
		peers = calloc(npeers, sizeof(*peers));
	if (nclients > 0)
		clients = calloc(nclients, sizeof(*clients));
	i = 0;
	TAILQ_FOREACH(p, &conn->xc_peers, xc_link) {
		if (peers != NULL && i < npeers) {
			xpc_retain((xpc_object_t)p);
			peers[i++] = p;
		}
	}
	i = 0;
	TAILQ_FOREACH(p, &conn->xc_clients, xc_client_link) {
		if (clients != NULL && i < nclients) {
			xpc_retain((xpc_object_t)p);
			clients[i++] = p;
		}
	}
	pthread_mutex_unlock(&xpc_conn_lock);

	for (i = 0; i < npeers && peers != NULL; i++) {
		xpc_connection_cancel((xpc_connection_t)peers[i]);
		xpc_release((xpc_object_t)peers[i]);
	}
	for (i = 0; i < nclients && clients != NULL; i++) {
		struct xpc_connection *client = clients[i];

		client->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		/* Host probe C111 client_err_on_listener_cancel: a client
		 * that never sent anything is not connected yet and gets
		 * no error when the listener dies. */
		if (!client->xc_connected) {
			xpc_release((xpc_object_t)client);
			continue;
		}
		xpc_connection_interrupt_client(client);
		xpc_release((xpc_object_t)client);
	}

	/* A peer going away interrupts its client: the client's receive
	 * port is the peer's remote port. A later explicit cancel still
	 * delivers INVALID (host probe C182 reply msg3). */
	if (conn->xc_is_peer && conn->xc_parent != NULL) {
		struct xpc_connection *client = NULL, *cand;

		pthread_mutex_lock(&xpc_conn_lock);
		TAILQ_FOREACH(cand, &conn->xc_parent->xc_clients,
		    xc_client_link) {
			if (xpc_get_transport()->xt_port_compare(
			    conn->xc_remote_port, cand->xc_local_port)) {
				client = cand;
				xpc_retain((xpc_object_t)cand);
				break;
			}
		}
		pthread_mutex_unlock(&xpc_conn_lock);
		if (client != NULL) {
			xpc_connection_interrupt_client(client);
			xpc_release((xpc_object_t)client);
		}
	}
	free(peers);
	free(clients);
#ifdef MACH
	/* Release the send right the listener holds, so peers waiting on the
	 * port receive the no-senders notification. A peer shares this port
	 * with its listener and must not release it. The release runs on
	 * the send queue so sends queued before the cancel still go out
	 * first (C111 set_conn_transfer). */
	if (!conn->xc_is_peer && conn->xc_parent == NULL &&
	    conn->xc_local_port != 0 && !conn->xc_local_port_released) {
		mach_port_t port = (mach_port_t)conn->xc_local_port;
		conn->xc_local_port_released = true;
		dispatch_async(conn->xc_send_queue, ^{
			/* Only the receive right is released here: the port
			 * dies (peers get their dead-name notification) and
			 * send rights others hold stay valid until they
			 * release them. */
			(void)mach_port_mod_refs(mach_task_self(), port,
			    MACH_PORT_RIGHT_RECEIVE, -1);
			(void)mach_port_deallocate(mach_task_self(), port);
		});
	}
#endif
	xpc_release(connection);
}

/* Release the source references when they are the only ones left: cancelling
 * the sources makes their cancel handlers drop them. */
void
xpc_connection_release_to_source(struct xpc_connection *conn,
    uint32_t remaining)
{
	dispatch_source_t proc_src = NULL;
	uint32_t owned;

	if (conn->xc_is_peer)
		return;	/* a peer lives as long as its client, not its refs */
	if (conn->xc_flags & XPC_CONNECTION_CANCELLED)
		return;

	pthread_mutex_lock(&xpc_conn_lock);
	owned = (conn->xc_source_active && conn->xc_recv_source != NULL ? 1U : 0U) +
	    (conn->xc_proc_source != NULL ? 1U : 0U);
	if (owned == 0 || remaining != owned) {
		pthread_mutex_unlock(&xpc_conn_lock);
		return;
	}
	proc_src = conn->xc_proc_source;
	conn->xc_proc_source = NULL;
	pthread_mutex_unlock(&xpc_conn_lock);

	if (proc_src != NULL)
		dispatch_source_cancel(proc_src);
	if (conn->xc_source_active && conn->xc_recv_source != NULL) {
		if (conn->xc_source_suspended) {
			dispatch_resume(conn->xc_recv_source);
			conn->xc_source_suspended = false;
		}
		dispatch_source_cancel(conn->xc_recv_source);
	}
}

void
xpc_connection_destroy(struct xpc_connection *conn)
{
	struct xpc_connection *peer, *client;
	struct xpc_pending_call *call;
	struct xpc_deferred_event *ev;
	dispatch_source_t src;
	TAILQ_HEAD(, xpc_connection) dead_peers;

	TAILQ_INIT(&dead_peers);

	while ((ev = TAILQ_FIRST(&conn->xc_deferred)) != NULL) {
		TAILQ_REMOVE(&conn->xc_deferred, ev, de_link);
		xpc_release(ev->de_obj);
		free(ev);
	}

	pthread_mutex_lock(&xpc_conn_lock);
	if (conn->xc_parent != NULL) {
		TAILQ_REMOVE(&conn->xc_parent->xc_peers, conn, xc_link);
		conn->xc_parent = NULL;
	}
	if (conn->xc_listener != NULL) {
		TAILQ_REMOVE(&conn->xc_listener->xc_clients, conn,
		    xc_client_link);
		conn->xc_listener = NULL;
	}
	if (!conn->xc_is_peer) {
		/* Detach the children under the lock; cancelling their
		 * sources happens below, outside it. Each is retained so a
		 * concurrent source cancel handler cannot free it first. */
		while ((peer = TAILQ_FIRST(&conn->xc_peers)) != NULL) {
			TAILQ_REMOVE(&conn->xc_peers, peer, xc_link);
			peer->xc_parent = NULL;
			xpc_retain((xpc_object_t)peer);
			TAILQ_INSERT_TAIL(&dead_peers, peer, xc_link);
		}
		TAILQ_FOREACH(client, &conn->xc_clients, xc_client_link)
			client->xc_listener = NULL;
	}
	pthread_mutex_unlock(&xpc_conn_lock);

	while ((peer = TAILQ_FIRST(&dead_peers)) != NULL) {
		TAILQ_REMOVE(&dead_peers, peer, xc_link);
		xpc_connection_cancel((xpc_connection_t)peer);
		xpc_release((xpc_object_t)peer);
	}

	/* The finalizer disposes of the context (SDK xpc/connection.h);
	 * the host does not call it when no context was ever set. */
	if (conn->xc_finalizer != NULL && conn->xc_context != NULL)
		conn->xc_finalizer(conn->xc_context);

	if (conn->xc_handler != NULL) {
		Block_release(conn->xc_handler);
		conn->xc_handler = NULL;
	}
	while ((call = TAILQ_FIRST(&conn->xc_pending)) != NULL) {
		TAILQ_REMOVE(&conn->xc_pending, call, xp_link);
		if (call->xp_handler != NULL)
			Block_release(call->xp_handler);
		free(call);
	}

	/* Normally the source released itself through its cancel handler. */
	src = conn->xc_recv_source;
	conn->xc_recv_source = NULL;
	if (src != NULL) {
		if (conn->xc_source_suspended)
			dispatch_resume(src);
		dispatch_set_context(src, NULL);
		dispatch_source_cancel(src);
		dispatch_release(src);
	}

	if (!conn->xc_started) {
		dispatch_resume(conn->xc_recv_queue);
		conn->xc_started = 1;
	}

#ifdef MACH
	/* A peer shares its listener's local port; it never owns it. */
	if (!conn->xc_is_peer && conn->xc_local_port != 0 &&
	    !conn->xc_local_port_released) {
		(void)mach_port_mod_refs(mach_task_self(),
		    (mach_port_t)conn->xc_local_port,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)conn->xc_local_port);
		conn->xc_local_port_released = true;
	}
	if (conn->xc_notify_port != 0) {
		(void)mach_port_mod_refs(mach_task_self(),
		    (mach_port_t)conn->xc_notify_port,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		conn->xc_notify_port = 0;
	}
	if (conn->xc_remote_port != 0 && conn->xc_remote_owned) {
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)conn->xc_remote_port);
		conn->xc_remote_port = 0;
	}
#endif

	xpc_connection_resume_held(conn);
	dispatch_release(conn->xc_send_queue);
	dispatch_release(conn->xc_held_queue);
	dispatch_release(conn->xc_recv_queue);
	dispatch_release(conn->xc_default_target_queue);
	free((void *)conn->xc_name);
	free(conn->xc_invalidation_reason);
	free(conn);
}

void
xpc_connection_set_invalidation_reason(struct xpc_connection *conn,
    const char *reason)
{
	if (conn == NULL || reason == NULL)
		return;
	if (conn->xc_invalidation_reason != NULL)
		return;
	conn->xc_invalidation_reason = strdup(reason);
}

char *
xpc_connection_copy_invalidation_reason(xpc_connection_t connection)
{
	struct xpc_connection *conn = (struct xpc_connection *)connection;

	if (conn == NULL || conn->xc_invalidation_reason == NULL)
		return (NULL);
	return (strdup(conn->xc_invalidation_reason));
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
	 * in xc_creds; a listener carries this process's own token (host
	 * probe C174 rt). */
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
	struct xpc_connection *conn;

	conn = (struct xpc_connection *)connection;
	conn->xc_finalizer = finalizer;
}

xpc_endpoint_t
xpc_endpoint_create(xpc_connection_t connection)
{
	struct xpc_connection *conn = (struct xpc_connection *)connection;
	xpc_u val;

	/* Host probe C231: NULL or a non-connection object traps. */
	if (conn == NULL ||
	    ((struct xpc_object *)conn)->xo_xpc_type != _XPC_TYPE_CONNECTION)
		__builtin_trap();
	if (conn->xc_local_port == 0)
		return (NULL);
	/* Endpoint prim object holds the listener Mach port and, for
	 * in-process peers, the listener connection itself. In-process
	 * (and same-task) peers connect via create_from_endpoint; sending
	 * an endpoint through mpack to another process needs Mach right
	 * transfer in xpc_pipe (INFO_NEEDED, Docs/compat/F1.md). */
	val.ui = (uint64_t)(uintptr_t)conn->xc_local_port;
	{
		uint16_t flags = 0;
#ifdef MACH
		/* The endpoint owns its own send right, released when it
		 * is destroyed: a receiver of the endpoint may outlive
		 * it, and a connection made from it deallocates only
		 * its own right. Acquiring that right can fail for a
		 * cancelled listener's dead port; the host still vends
		 * an endpoint then (C111 endpoint_edges). */
		if (mach_port_mod_refs(mach_task_self(),
		    (mach_port_t)conn->xc_local_port, MACH_PORT_RIGHT_SEND, 1)
		    == KERN_SUCCESS)
			flags |= _XPC_ENDPOINT_OWNS_PORT;
#endif
		xpc_endpoint_t ep = (xpc_endpoint_t)_xpc_prim_create_flags(
		    _XPC_TYPE_ENDPOINT, val, 1, flags);
		if (ep != NULL)
			((struct xpc_object *)ep)->xo_remote_conn =
			    xpc_retain(connection);
		return (ep);
	}
}

static int
xpc_plist_get_string(const char *plist_path, const char *key, char *out, size_t out_sz)
{
	int fd;
	char *buf;
	ssize_t n;
	char pat[256];
	char *p, *s, *e;
	size_t len;

	if (plist_path == NULL || key == NULL || out == NULL || out_sz == 0)
		return (-1);
	fd = open(plist_path, O_RDONLY);
	if (fd < 0)
		return (-1);
	buf = malloc(65536);
	if (buf == NULL) {
		close(fd);
		return (-1);
	}
	n = read(fd, buf, 65535);
	close(fd);
	if (n <= 0) {
		free(buf);
		return (-1);
	}
	buf[n] = '\0';

	snprintf(pat, sizeof(pat), "<key>%s</key>", key);
	p = strstr(buf, pat);
	if (p == NULL) {
		free(buf);
		return (-1);
	}
	p += strlen(pat);
	s = strstr(p, "<string>");
	if (s == NULL) {
		free(buf);
		return (-1);
	}
	s += strlen("<string>");
	e = strstr(s, "</string>");
	if (e == NULL) {
		free(buf);
		return (-1);
	}
	len = (size_t)(e - s);
	if (len >= out_sz)
		len = out_sz - 1;
	memcpy(out, s, len);
	out[len] = '\0';
	free(buf);
	return (0);
}

static int
xpc_scan_services_dir(const char *dir_path, const char *service_name,
    char *exec_out, size_t exec_sz)
{
	DIR *d;
	struct dirent *de;

	if (dir_path == NULL || dir_path[0] == '\0')
		return (-1);
	d = opendir(dir_path);
	if (d == NULL)
		return (-1);
	while ((de = readdir(d)) != NULL) {
		size_t nlen = strlen(de->d_name);
		char plist_path[PATH_MAX];
		char bundle_id[256];
		char exec_name[256];

		if (nlen < 5 || strcmp(de->d_name + nlen - 4, ".xpc") != 0)
			continue;
		snprintf(plist_path, sizeof(plist_path),
		    "%s/%s/Contents/Info.plist", dir_path, de->d_name);
		if (xpc_plist_get_string(plist_path, "CFBundleIdentifier",
		    bundle_id, sizeof(bundle_id)) != 0)
			continue;
		if (strcmp(bundle_id, service_name) != 0)
			continue;
		if (xpc_plist_get_string(plist_path, "CFBundleExecutable",
		    exec_name, sizeof(exec_name)) != 0 || exec_name[0] == '\0')
			continue;
		snprintf(exec_out, exec_sz, "%s/%s/Contents/MacOS/%s",
		    dir_path, de->d_name, exec_name);
		if (access(exec_out, X_OK) == 0) {
			closedir(d);
			return (0);
		}
	}
	closedir(d);
	return (-1);
}

static int
xpc_find_service_executable(const char *service_name, char *exec_out, size_t exec_sz)
{
	const char *env_dirs = getenv("EDEN_XPC_SERVICES_DIR");
	char exe_path[PATH_MAX];
	char resolved[PATH_MAX];
	uint32_t exe_size = sizeof(exe_path);

	if (env_dirs != NULL && env_dirs[0] != '\0') {
		char *copy = strdup(env_dirs);
		if (copy != NULL) {
			char *cur = copy;
			while (*cur != '\0') {
				char *sep = cur;
				while (*sep != '\0' && *sep != ':')
					sep++;
				if (*sep == ':')
					*sep++ = '\0';
				if (xpc_scan_services_dir(cur, service_name,
				    exec_out, exec_sz) == 0) {
					free(copy);
					return (0);
				}
				cur = sep;
			}
			free(copy);
		}
	}

	if (_NSGetExecutablePath(exe_path, &exe_size) == 0) {
		if (realpath(exe_path, resolved) == NULL)
			strlcpy(resolved, exe_path, sizeof(resolved));
		for (;;) {
			size_t rlen = strlen(resolved);
			char *p = NULL;
			for (size_t i = rlen; i > 0; i--) {
				if (resolved[i - 1] == '/') {
					p = resolved + i - 1;
					break;
				}
			}
			if (p == NULL || p <= resolved)
				break;
			*p = '\0';
			size_t dlen = strlen(resolved);
			if (dlen > 4 && strcmp(resolved + dlen - 4, ".app") == 0) {
				char svc_dir[PATH_MAX];
				snprintf(svc_dir, sizeof(svc_dir),
				    "%s/Contents/XPCServices", resolved);
				if (xpc_scan_services_dir(svc_dir, service_name,
				    exec_out, exec_sz) == 0)
					return (0);
			}
		}
	}
	return (-1);
}

int
_xpc_service_spawn_or_lookup(const char *name, xpc_port_t *local,
    xpc_port_t *remote)
{
	struct xpc_transport *transport = xpc_get_transport();
	char exec_path[PATH_MAX];
	xpc_object_t req, reply = NULL;
	int spawned = 0;

	if (name == NULL || name[0] == '\0')
		return (-1);
	if (xpc_find_service_executable(name, exec_path, sizeof(exec_path)) != 0)
		return (-1);

	/* Prefer on-demand spawn via launchd (allocates MachServices port and
	 * spawns executable with EDEN_XPC_SERVICE_NAME / XPC_SERVICE_NAME). */
	req = xpc_dictionary_create(NULL, NULL, 0);
	if (req != NULL) {
		xpc_dictionary_set_string(req, "service", name);
		xpc_dictionary_set_string(req, "executable", exec_path);
		if (_xpc_pipe_interface_routine(NULL,
		    EDEN_B14_ROUTINE_SPAWN_XPC_SERVICE, req, &reply, 0) == 0 &&
		    reply != NULL) {
			if (xpc_get_type(reply) == XPC_TYPE_DICTIONARY &&
			    xpc_dictionary_get_int64(reply, "error") == 0)
				spawned = 1;
			xpc_release(reply);
		}
		xpc_release(req);
	}

	if (spawned) {
		for (int i = 0; i < 200; i++) {
			if (transport->xt_lookup(name, local, remote) == 0)
				return (0);
			usleep(50000);
		}
		return (-1);
	}

	/* Fallback when launchd is unavailable: direct posix_spawn + bootstrap
	 * self-registration inside xpc_main(). */
	{
		pid_t pid = 0;
		char *argv[2] = { exec_path, NULL };
		size_t nenv = 0;
		while (environ != NULL && environ[nenv] != NULL)
			nenv++;
		char **child_env = calloc(nenv + 4, sizeof(char *));
		if (child_env != NULL) {
			char env1[512], env2[512], env3[64];
			snprintf(env1, sizeof(env1), "EDEN_XPC_SERVICE_NAME=%s", name);
			snprintf(env2, sizeof(env2), "XPC_SERVICE_NAME=%s", name);
			snprintf(env3, sizeof(env3), "EDEN_XPC_DIRECT_REGISTER=1");
			for (size_t i = 0; i < nenv; i++)
				child_env[i] = environ[i];
			child_env[nenv] = env1;
			child_env[nenv + 1] = env2;
			child_env[nenv + 2] = env3;
			child_env[nenv + 3] = NULL;
			if (posix_spawn(&pid, exec_path, NULL, NULL, argv, child_env) == 0) {
				free(child_env);
				for (int i = 0; i < 200; i++) {
					if (transport->xt_lookup(name, local, remote) == 0)
						return (0);
					usleep(50000);
				}
				return (-1);
			}
			free(child_env);
		}
	}
	return (-1);
}

static bool
xpc119_in_service_context(void)
{
	const char *esvc = getenv("EDEN_XPC_SERVICE_NAME");
	const char *svc = getenv("XPC_SERVICE_NAME");
	char exe_path[1024];
	uint32_t exe_size = sizeof(exe_path);

	if (esvc != NULL && esvc[0] != '\0' && strcmp(esvc, "0") != 0)
		return (true);
	/* "0" is the value launchd sets for ordinary processes (host
	 * probe: xpc_is_xpcservice stays false there). */
	if (svc != NULL && svc[0] != '\0' && strcmp(svc, "0") != 0)
		return (true);
	return (_NSGetExecutablePath(exe_path, &exe_size) == 0 &&
	    strstr(exe_path, ".xpc/") != NULL);
}

/* Host probe (out/C119 explore): a directly-run (non-service)
 * process reports false. Uses the same service-context stand-in
 * as xpc_main below. */
bool
xpc_is_xpcservice(void)
{
	return (xpc119_in_service_context());
}

void
xpc_main(xpc_connection_handler_t handler)
{
	bool in_service = xpc119_in_service_context();
	const char *svc = getenv("EDEN_XPC_SERVICE_NAME");
	char inferred_svc[256];
	xpc_connection_t listener = NULL;

	if (!in_service) {
		fprintf(stderr,
		    "An XPC Service cannot be run directly.\n");
		abort();
	}

	if (svc == NULL || svc[0] == '\0' || strcmp(svc, "0") == 0)
		svc = getenv("XPC_SERVICE_NAME");
	if (svc == NULL || svc[0] == '\0' || strcmp(svc, "0") == 0) {
		char exe_path[PATH_MAX];
		uint32_t exe_size = sizeof(exe_path);
		if (_NSGetExecutablePath(exe_path, &exe_size) == 0) {
			char *xpc_pos = strstr(exe_path, ".xpc/");
			if (xpc_pos != NULL) {
				char plist_path[PATH_MAX];
				size_t prefix_len = (size_t)(xpc_pos - exe_path) + 4;
				if (prefix_len + 24 < sizeof(plist_path)) {
					memcpy(plist_path, exe_path, prefix_len);
					memcpy(plist_path + prefix_len, "/Contents/Info.plist", 21);
					if (xpc_plist_get_string(plist_path, "CFBundleIdentifier",
					    inferred_svc, sizeof(inferred_svc)) == 0)
						svc = inferred_svc;
				}
			}
		}
	}

	if (svc != NULL && svc[0] != '\0') {
		listener = xpc_connection_create_mach_service(svc, NULL,
		    XPC_CONNECTION_MACH_SERVICE_LISTENER);
#ifdef MACH
		if (listener != NULL &&
		    (((struct xpc_connection *)listener)->xc_flags &
		    XPC_CONNECTION_INVALID_STATE)) {
			/* Fallback: direct bootstrap registration when spawned
			 * outside launchd's MachServices pre-registration. */
			mach_port_t mp = MACH_PORT_NULL;
			if (mach_port_allocate(mach_task_self(),
			    MACH_PORT_RIGHT_RECEIVE, &mp) == KERN_SUCCESS &&
			    mach_port_insert_right(mach_task_self(), mp, mp,
			    MACH_MSG_TYPE_MAKE_SEND) == KERN_SUCCESS) {
				if (bootstrap_register(bootstrap_port, (char *)svc, mp) == KERN_SUCCESS) {
					struct xpc_connection *lc =
					    (struct xpc_connection *)listener;
					lc->xc_flags &= ~XPC_CONNECTION_INVALID_STATE;
					lc->xc_local_port = (xpc_port_t)(uintptr_t)mp;
				} else {
					(void)mach_port_mod_refs(mach_task_self(), mp,
					    MACH_PORT_RIGHT_RECEIVE, -1);
					(void)mach_port_deallocate(mach_task_self(), mp);
				}
			}
		}
#endif
	}

	if (listener != NULL) {
		xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
			if (xpc_get_type(event) == XPC_TYPE_CONNECTION &&
			    handler != NULL) {
				handler((xpc_connection_t)event);
			}
		});
		xpc_connection_resume(listener);
	}

	dispatch_main();
}

/* As on macOS, XPC transactions are launchd (vproc) transactions. */
extern void _vproc_transaction_begin(void);
extern void _vproc_transaction_end(void);

static int xpc_tx_depth;

void
xpc_transaction_begin(void)
{
	xpc_tx_depth++;
	_vproc_transaction_begin();
}

void
xpc_transaction_end(void)
{
	/* Host probe (C217): an unmatched end traps in libxpc. */
	if (xpc_tx_depth == 0)
		__builtin_trap();
	xpc_tx_depth--;
	_vproc_transaction_end();
}

/* Host probes (C117, C199): try_exit_clean exits the process with
 * status 0 when no transaction is outstanding; while one is open it
 * returns false. interrupt_clean_exit does not change that (C199
 * host probe: interrupt then try still exits). */
bool
xpc_transaction_try_exit_clean(void)
{
	if (xpc_tx_depth == 0)
		exit(0);
	return (false);
}

void
xpc_transaction_exit_clean(void)
{
	exit(0);
}

void
xpc_transaction_interrupt_clean_exit(void)
{
	/* No deferred clean exit exists to interrupt: try_exit_clean
	 * decides immediately (host probe C199). */
}

static void
xpc_send(xpc_connection_t xconn, xpc_object_t message, uint64_t id)
{
	struct xpc_connection *conn;
	int err;

	debugf("connection=%p, message=%p, id=%lu", xconn, message, id);

	conn = (struct xpc_connection *)xconn;
	/* Host probe (C207 ep-dead-listener): a connection vended by
	 * an already-cancelled listener fails its sends with
	 * INTERRUPTED (its server side is gone), never INVALID. */
	if ((conn->xc_flags & XPC_CONNECTION_LISTENER_DEAD) != 0 &&
	    !(((struct xpc_object *)message)->xo_flags & _XPC_IS_REPLY)) {
		xpc_connection_fail_call(conn, id,
		    XPC_ERROR_CONNECTION_INTERRUPTED);
		return;
	}
	if (xpc_pipe_send(message, id, conn->xc_local_port,
	    conn->xc_remote_port) != 0) {
		debugf("send failed: %s", strerror(errno));
		/* A message that cannot be sent fails its waiting reply
		 * instead of leaving it pending forever: a sync send would
		 * otherwise block with no one to wake it. A connection
		 * with no remote port at all (a listener) reports
		 * INTERRUPTED, as on the host (C111 send_on_listener). */
		if (!(((struct xpc_object *)message)->xo_flags & _XPC_IS_REPLY))
			xpc_connection_fail_call(conn, id,
			    (uintptr_t)conn->xc_remote_port == 0 ?
			    XPC_ERROR_CONNECTION_INTERRUPTED :
			    XPC_ERROR_CONNECTION_INVALID);
	}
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
	struct xpc_connection *conn, *peer, *found = NULL;

	conn = context;
	pthread_mutex_lock(&xpc_conn_lock);
	TAILQ_FOREACH(peer, &conn->xc_peers, xc_link) {
		if (transport->xt_port_compare(port,
		    peer->xc_remote_port)) {
			found = peer;
			break;
		}
	}
	pthread_mutex_unlock(&xpc_conn_lock);

	return (found);
}

#ifdef MACH
/* The peer learns that its client is gone through a dead-name notification
 * on the client's port, delivered to a port this peer owns. */
static void
xpc_connection_peer_notify(void *context)
{
	struct xpc_connection *peer = context;
	char buf[sizeof(mach_msg_header_t) + 64];
	mach_msg_header_t *msg = (mach_msg_header_t *)buf;
	kern_return_t kr;

	kr = mach_msg(msg, MACH_RCV_MSG, 0, sizeof(buf),
	    (mach_port_t)peer->xc_notify_port, MACH_MSG_TIMEOUT_NONE,
	    MACH_PORT_NULL);
	if (kr == KERN_SUCCESS) {
		if (msg->msgh_id == MACH_NOTIFY_DEAD_NAME &&
		    msg->msgh_size >=
		    offsetof(mach_dead_name_notification_t, not_port) +
		    sizeof(mach_port_name_t)) {
			mach_dead_name_notification_t *dn =
			    (mach_dead_name_notification_t *)msg;
			if (MACH_PORT_VALID(dn->not_port))
				(void)mach_port_deallocate(mach_task_self(),
				    dn->not_port);
		}
		mach_msg_destroy(msg);
	}
	/* Host probe: the peer observes CONNECTION_INVALID, then is torn
	 * down like any cancelled connection. */
	xpc_connection_cancel((xpc_connection_t)peer);
}

static dispatch_source_t
xpc_connection_create_peer_notify_source(struct xpc_connection *peer)
{
	mach_port_t np, prev = MACH_PORT_NULL;
	dispatch_source_t src;
	kern_return_t kr;

	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &np) != KERN_SUCCESS)
		return (NULL);
	kr = mach_port_request_notification(mach_task_self(),
	    (mach_port_t)peer->xc_remote_port, MACH_NOTIFY_DEAD_NAME, 1, np,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	if (kr != KERN_SUCCESS) {
		(void)mach_port_mod_refs(mach_task_self(), np,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		return (NULL);
	}
	if (prev != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), prev);
	peer->xc_notify_port = (xpc_port_t)np;
	src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,
	    (uintptr_t)np, 0, peer->xc_target_queue);
	dispatch_set_context(src, peer);
	dispatch_source_set_event_handler_f(src, xpc_connection_peer_notify);
	dispatch_source_set_cancel_handler(src, ^{
	    xpc_connection_destroy_peer(dispatch_get_context(src));
	});
	return (src);
}
#endif

void *
xpc_connection_new_peer(void *context, xpc_port_t local, xpc_port_t remote, dispatch_source_t src)
{
	struct xpc_connection *conn, *peer;
	bool deliver = src != NULL;

	conn = context;
	peer = (struct xpc_connection *)xpc_connection_create(NULL, NULL);
	peer->xc_parent = conn;
	peer->xc_is_peer = true;
	/* create(NULL) allocated a fresh anonymous-listener port + flag;
	 * the peer uses the listener's local port instead. */
	peer->xc_flags &= ~XPC_CONNECTION_MACH_SERVICE_LISTENER;
#ifdef MACH
	if (peer->xc_local_port != 0 && (xpc_port_t)peer->xc_local_port != local) {
		(void)mach_port_mod_refs(mach_task_self(),
		    (mach_port_t)peer->xc_local_port,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)peer->xc_local_port);
	}
#endif
	peer->xc_local_port = local;
	peer->xc_remote_port = remote;
	peer->xc_remote_owned = true;	/* send right transferred by the recv */
	peer->xc_recv_source = src;
#ifdef MACH
	if (src == NULL)
		src = xpc_connection_create_peer_notify_source(peer);
#endif

	pthread_mutex_lock(&xpc_conn_lock);
	TAILQ_INSERT_TAIL(&conn->xc_peers, peer, xc_link);
	pthread_mutex_unlock(&xpc_conn_lock);

	if (src) {
		/* The source owns the connection's original reference: its
		 * cancel handler (xpc_connection_destroy_peer) drops it. */
		dispatch_set_context(src, peer);
		peer->xc_recv_source = src;
		peer->xc_source_active = true;
		dispatch_resume(src);
	}
	if (deliver) {
		/* Only a caller-supplied source delivers the peer here; the
		 * Mach receive path calls the listener handler itself. */
		xpc_retain((xpc_object_t)peer);
		xpc_retain((xpc_object_t)conn);
		dispatch_async(conn->xc_target_queue, ^{
		    xpc_handler_t handler = conn->xc_handler;
		    if (handler != NULL)
			    handler(peer);
		    xpc_release((xpc_object_t)peer);
		    xpc_release((xpc_object_t)conn);
		});
	}

	return (peer);
}

/* Cancel handler of a connection's receive source: drop the source and the
 * reference it owns. Peers are torn down for real here. */
void
xpc_connection_destroy_peer(void *context)
{
	struct xpc_connection *conn = context;
	dispatch_source_t src;

	if (conn == NULL)
		return;

	pthread_mutex_lock(&xpc_conn_lock);
	if (conn->xc_parent != NULL) {
		TAILQ_REMOVE(&conn->xc_parent->xc_peers, conn, xc_link);
		conn->xc_parent = NULL;
	}
	pthread_mutex_unlock(&xpc_conn_lock);

#ifdef MACH
	if (conn->xc_notify_port != 0) {
		mach_port_t prev = MACH_PORT_NULL;

		if (conn->xc_remote_port != 0) {
			(void)mach_port_request_notification(mach_task_self(),
			    (mach_port_t)conn->xc_remote_port,
			    MACH_NOTIFY_DEAD_NAME, 0, MACH_PORT_NULL,
			    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
			if (prev != MACH_PORT_NULL)
				mach_port_deallocate(mach_task_self(), prev);
		}
		(void)mach_port_mod_refs(mach_task_self(),
		    (mach_port_t)conn->xc_notify_port,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		conn->xc_notify_port = 0;
	}
#endif
	src = conn->xc_recv_source;
	conn->xc_recv_source = NULL;
	conn->xc_source_active = false;
	conn->xc_source_suspended = false;
	if (src != NULL)
		dispatch_release(src);
	xpc_release((xpc_object_t)conn);
}

static void xpc_connection_deliver_callback(struct xpc_connection *conn,
    xpc_object_t result, uint64_t id);

static void
xpc_connection_dispatch_callback(struct xpc_connection *conn,
    xpc_object_t result, uint64_t id)
{
	/* A suspended connection delivers nothing until it resumes; events
	 * queue in arrival order (host probe C174 susp). Peers share their
	 * listener's receive source, so suspending the source alone cannot
	 * hold their events. While deferred events drain, new arrivals
	 * queue behind them so delivery order stays arrival order. */
	pthread_mutex_lock(&xpc_conn_lock);
	if (conn->xc_suspend_count > 0 || conn->xc_draining) {
		struct xpc_deferred_event *ev = malloc(sizeof(*ev));

		if (ev != NULL) {
			ev->de_obj = xpc_retain(result);
			ev->de_id = id;
			TAILQ_INSERT_TAIL(&conn->xc_deferred, ev, de_link);
			pthread_mutex_unlock(&xpc_conn_lock);
			return;
		}
	}
	pthread_mutex_unlock(&xpc_conn_lock);
	xpc_connection_deliver_callback(conn, result, id);
}

static void
xpc_connection_deliver_callback(struct xpc_connection *conn,
    xpc_object_t result, uint64_t id)
{
	struct xpc_pending_call *call, *found = NULL;

	if (xpc_get_type(result) == XPC_TYPE_DICTIONARY &&
	    !(((struct xpc_object *)result)->xo_flags & _XPC_IMMORTAL))
		((struct xpc_object *)result)->xo_remote_conn =
		    xpc_retain((xpc_object_t)conn);

	/* Host probe C111 reply_plain: a plain (non-reply) dictionary
	 * arriving while replies are outstanding goes to the event
	 * handler and fails the waiting replies with INTERRUPTED. */
	if (!(((struct xpc_object *)result)->xo_flags & _XPC_IS_REPLY))
		xpc_connection_fail_pending(conn,
		    XPC_ERROR_CONNECTION_INTERRUPTED);

	pthread_mutex_lock(&xpc_pending_lock);
	TAILQ_FOREACH(call, &conn->xc_pending, xp_link) {
		if (call->xp_id == id) {
			found = call;
			break;
		}
	}
	if (found != NULL)
		TAILQ_REMOVE(&conn->xc_pending, found, xp_link);
	pthread_mutex_unlock(&xpc_pending_lock);

	if (found != NULL) {
		/* The handler runs on the queue given to the send call; a
		 * NULL queue is the global queue, not the connection's
		 * target queue (host probe). */
		xpc_retain((xpc_object_t)conn);
		xpc_retain(result);
		dispatch_async(found->xp_queue ? found->xp_queue :
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			found->xp_handler(result);
			Block_release(found->xp_handler);
			free(found);
			xpc_release(result);
			xpc_release((xpc_object_t)conn);
		});
		return;
	}

	if (conn->xc_handler) {
		debugf("yes");
		xpc_retain((xpc_object_t)conn);
		xpc_retain(result);
		dispatch_async(conn->xc_target_queue, ^{
		    debugf("calling handler=%p", conn->xc_handler);
		    xpc_handler_t handler = conn->xc_handler;

		    /* The host drops messages already queued when the
		     * connection is cancelled (probe C314 tq-order 7);
		     * error events still go through. */
		    if (handler != NULL &&
		        (xpc_get_type(result) == XPC_TYPE_ERROR ||
		         (conn->xc_flags & XPC_CONNECTION_CANCELLED) == 0))
			    handler(result);
		    xpc_release(result);
		    xpc_release((xpc_object_t)conn);
		});
	}
}

/* Deliver events deferred while suspended, in arrival order, stopping if
 * the connection is suspended again. */
static void
xpc_connection_drain_deferred(struct xpc_connection *conn)
{
	struct xpc_deferred_event *ev;

	for (;;) {
		pthread_mutex_lock(&xpc_conn_lock);
		if (conn->xc_suspend_count > 0 ||
		    (ev = TAILQ_FIRST(&conn->xc_deferred)) == NULL) {
			conn->xc_draining = false;
			pthread_mutex_unlock(&xpc_conn_lock);
			return;
		}
		TAILQ_REMOVE(&conn->xc_deferred, ev, de_link);
		pthread_mutex_unlock(&xpc_conn_lock);
		xpc_connection_deliver_callback(conn, ev->de_obj, ev->de_id);
		xpc_release(ev->de_obj);
		free(ev);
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
		/* The peer's port died: deliver INTERRUPTED, then stop.
		 * A never-connected client (nothing sent yet) gets no
		 * error, as on the host (C111 client_err_on_listener_cancel). */
		conn->xc_flags |= XPC_CONNECTION_INVALID_STATE;
		if (conn->xc_recv_source != NULL)
			dispatch_source_cancel(conn->xc_recv_source);
		if (!conn->xc_connected)
			return;
		xpc_connection_fail_pending(conn, XPC_ERROR_CONNECTION_INTERRUPTED);
		if (conn->xc_handler != NULL &&
		    (conn->xc_flags & XPC_CONNECTION_INVALID_SENT) == 0 &&
		    xpc_connection_claim_flag(conn, XPC_CONNECTION_ERROR_SENT)) {
			xpc_retain((xpc_object_t)conn);
			dispatch_async(conn->xc_target_queue, ^{
				xpc_handler_t handler = conn->xc_handler;
				if (handler != NULL)
					handler(XPC_ERROR_CONNECTION_INTERRUPTED);
				xpc_release((xpc_object_t)conn);
			});
		}
		return;
	}

#ifdef MACH
	if (MACH_PORT_VALID((mach_port_t)(uintptr_t)remote))
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)(uintptr_t)remote);
#endif
	debugf("msg=%p, id=%lu", result, id);

	conn->xc_creds = creds;
	if (creds.xc_remote_pid > 1)
		xpc_connection_watch_remote_pid(conn, creds.xc_remote_pid);

	xpc_connection_dispatch_callback(conn, result, id);
	/* The handler got a borrowed object; this is the receive path's own
	 * reference (a dictionary keeps the connection alive until it dies). */
	xpc_release(result);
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

		/* Queue the first message on the still-suspended peer
		 * now, in arrival order: delivering it from the listener
		 * block below would let later messages (deferred on
		 * the peer, drained by the handler's resume) overtake
		 * it (host probe C207 dq-order). */
		xpc_connection_dispatch_callback(peer, result, id);
		xpc_release(result);

		xpc_retain((xpc_object_t)peer);
		xpc_retain((xpc_object_t)conn);
		dispatch_async(conn->xc_target_queue, ^{
		    xpc_handler_t handler = conn->xc_handler;
		    if (handler != NULL)
			    handler(peer);
		    xpc_release((xpc_object_t)peer);
		    xpc_release((xpc_object_t)conn);
		});
	} else {
#ifdef MACH
		if (MACH_PORT_VALID((mach_port_t)(uintptr_t)remote))
			(void)mach_port_deallocate(mach_task_self(),
			    (mach_port_t)(uintptr_t)remote);
#endif
		peer->xc_creds = creds;
		xpc_connection_dispatch_callback(peer, result, id);
		xpc_release(result);
	}
}