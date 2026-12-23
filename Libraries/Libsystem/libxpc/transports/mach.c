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

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/fileport.h>
#include <stdbool.h>
#include <xpc/xpc.h>
#include <servers/bootstrap.h>

#include "../xpc_internal.h"

#define MAX_RECV 8192

static void
mach_trace(const char *fmt, ...)
{
	static int fd = -2;
	char buf[512];
	va_list ap;
	int n;

	const char *e = getenv("EDEN_XPC_PIPE_DEBUG");
	if (e == NULL || e[0] == '\0' || e[0] == '0')
		return;
	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0)
		(void)write(fd, buf, n);
}

struct xpc_message {
    mach_msg_header_t header;
    char body[];
};

static int
mach_lookup(const char *name, xpc_port_t *local, xpc_port_t *remote)
{
	mach_port_t mp, rmp;
	kern_return_t kr;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &mp);
	if (kr != KERN_SUCCESS) {
		errno = EPERM;
		return (-1);
	}

	kr = mach_port_insert_right(mach_task_self(), mp, mp,
	    MACH_MSG_TYPE_MAKE_SEND);
	if (kr != KERN_SUCCESS) {
		errno = EPERM;
		return (-1);
	}

	kr = bootstrap_look_up(bootstrap_port, name, &rmp);
	if (kr != KERN_SUCCESS || !MACH_PORT_VALID(rmp)) {
		/* A "success" with no port is a failure: a pipe to a null
		 * port can never work (host: unknown name returns NULL). */
		debugf("bootstrap_look_up failed kr=%d", kr);
		mach_trace("B14MACH lookup name=%s kr=%d\n", name, kr);
		(void)mach_port_mod_refs(mach_task_self(), mp,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		(void)mach_port_deallocate(mach_task_self(), mp);
		errno = EBUSY;
		return (-1);
	}
	mach_trace("B14MACH lookup name=%s ok port=%x\n", name, rmp);

	*local = (xpc_port_t)mp;
	*remote = (xpc_port_t)rmp;
	return (0);
}

static int
mach_listen(const char *name, xpc_port_t *port)
{
	mach_port_t mp;
	kern_return_t kr;

	kr = bootstrap_check_in(bootstrap_port, name, &mp);
	if (kr != KERN_SUCCESS) {
		debugf("bootstrap_check_in failed kr=%d", kr);
		mach_trace("B14MACH checkin name=%s kr=%d\n", name, kr);
		errno = EBUSY;
		return (-1);
	}
	mach_trace("B14MACH checkin name=%s ok port=%x\n", name, mp);

	/* Endpoints transfer this port with COPY_SEND, which needs a
	 * send right on it in this task. */
	(void)mach_port_insert_right(mach_task_self(), mp, mp,
	    MACH_MSG_TYPE_MAKE_SEND);
	*(mach_port_t *)port = mp;
	return (0);
}

static char *
mach_port_to_string(xpc_port_t port)
{
	mach_port_t p = (mach_port_t)port;
	char *ret;

	asprintf(&ret, "<%d>", p);
	return (ret);
}

static int
mach_port_compare(xpc_port_t p1, xpc_port_t p2)
{
	return (mach_port_t)p1 == (mach_port_t)p2;
}

static dispatch_source_t
mach_create_client_source(xpc_port_t port, void *context, dispatch_queue_t tq)
{
	mach_port_t mp = (mach_port_t)port;
	dispatch_source_t ret;

	ret = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,
	    (uintptr_t)mp, 0, tq);
	if (ret == NULL)
		return (NULL);

	dispatch_set_context(ret, context);
	dispatch_source_set_event_handler_f(ret, xpc_connection_recv_message);
	dispatch_source_set_cancel_handler(ret, ^{
	    xpc_connection_destroy_peer(dispatch_get_context(ret));
	});

	return (ret);
}

static dispatch_source_t
mach_create_server_source(xpc_port_t port, void *context, dispatch_queue_t tq)
{
	mach_port_t mp = (mach_port_t)port;
	void *client_ctx;
	dispatch_source_t ret;

	ret = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,
	    (uintptr_t)mp, 0, tq);

	dispatch_set_context(ret, context);
	dispatch_source_set_event_handler_f(ret,
	    xpc_connection_recv_mach_message);
	dispatch_source_set_cancel_handler(ret, ^{
	    xpc_connection_destroy_peer(dispatch_get_context(ret));
	});
	
	return (ret);
}

#define _ALIGN(x) (((uint64_t)(x) + 63) & ~63) /* align to register size */

static int
mach_send(xpc_port_t local, xpc_port_t remote, void *buf, size_t len,
    struct xpc_resource *res, size_t nres)
{
	mach_port_t src, dst;
	size_t size, msg_size, i, nports = 0;
	struct {
		mach_msg_header_t header;
		mach_msg_body_t body;
		mach_msg_port_descriptor_t descs[1];
	} *cpx;
	struct xpc_message *message;
	kern_return_t kr;
	int err = 0;

	src = (mach_port_t)local;
	dst = (mach_port_t)remote;

	for (i = 0; i < nres; i++) {
		if (res[i].xr_type == XPC_RESOURCE_PORT ||
		    res[i].xr_type == XPC_RESOURCE_FD)
			nports++;
		else {
			debugf("mach transport: unsupported resource type %d", res[i].xr_type);
			errno = EOPNOTSUPP;
			return (-1);
		}
	}

	debugf("local=%d remote=%d nports=%zu", src, dst, nports);

	if (nports == 0) {
		msg_size = _ALIGN(len + sizeof(struct xpc_message));
		/* The kernel sends msgh_size bytes: the alignment padding
		 * must be defined, not heap remnants. */
		message = calloc(1, msg_size);
		if (message == NULL)
			return (ENOMEM);
		message->header.msgh_size = msg_size;
		message->header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
		    MACH_MSG_TYPE_MAKE_SEND);
		message->header.msgh_remote_port = dst;
		message->header.msgh_local_port = src;
		memcpy(&message->body, buf, len);
		kr = mach_msg_send(&message->header);
		if (kr != KERN_SUCCESS) {
			debugf("failed, kr=%d", kr);
			err = (kr == KERN_INVALID_TASK) ? EPIPE : EINVAL;
		}
		free(message);
		return (err);
	}

	size = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t) +
	    nports * sizeof(mach_msg_port_descriptor_t) + len;
	msg_size = _ALIGN(size);
	cpx = malloc(msg_size);
	if (cpx == NULL)
		return (ENOMEM);
	memset(cpx, 0, msg_size);
	cpx->header.msgh_size = msg_size;
	cpx->header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
	    MACH_MSG_TYPE_MAKE_SEND) | MACH_MSGH_BITS_COMPLEX;
	cpx->header.msgh_remote_port = dst;
	cpx->header.msgh_local_port = src;
	cpx->body.msgh_descriptor_count = nports;
	for (i = 0; i < nres; i++) {
		mach_msg_port_descriptor_t *d = &cpx->descs[i];
		if (res[i].xr_type == XPC_RESOURCE_FD) {
			fileport_t fp = MACH_PORT_NULL;
			if (fileport_makeport(res[i].xr_fd, &fp) != 0) {
				for (size_t j = 0; j < i; j++) {
					if (res[j].xr_type == XPC_RESOURCE_FD &&
					    cpx->descs[j].name != MACH_PORT_NULL)
						mach_port_deallocate(mach_task_self(), cpx->descs[j].name);
				}
				free(cpx);
				errno = EBADF;
				return (-1);
			}
			d->name = fp;
			d->disposition = MACH_MSG_TYPE_MOVE_SEND;
		} else {
			d->name = res[i].xr_port;
			d->disposition = (mach_msg_type_name_t)res[i].xr_disp;
		}
		d->type = MACH_MSG_PORT_DESCRIPTOR;
	}
	memcpy((char *)&cpx->descs[nports], buf, len);
	kr = mach_msg_send(&cpx->header);
	if (kr != KERN_SUCCESS) {
		debugf("complex failed, kr=%d", kr);
		for (i = 0; i < nres; i++) {
			if (res[i].xr_type == XPC_RESOURCE_FD &&
			    cpx->descs[i].name != MACH_PORT_NULL)
				(void)mach_port_deallocate(mach_task_self(),
				    cpx->descs[i].name);
		}
		err = (kr == KERN_INVALID_TASK) ? EPIPE : EINVAL;
	}
	free(cpx);
	return (err);
}

static int
mach_recv(xpc_port_t local, xpc_port_t *remote, void **buf, size_t *len,
    struct xpc_resource **res, size_t *nres, struct xpc_credentials *creds)
{
	size_t alloc, i, payload_off, payload_len;
	struct xpc_message *message;
	mach_port_t src;
	mach_msg_header_t *request;
	kern_return_t kr;
	mach_msg_option_t opts;
	mach_msg_trailer_t *tr;
	audit_token_t *auditp;

	*res = NULL;
	*nres = 0;
	*buf = NULL;
	*len = 0;
	src = (mach_port_t)local;
	opts = MACH_RCV_MSG | MACH_RCV_LARGE |
	    MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
	    MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT);

	/* Size the receive from the message itself. With MACH_RCV_LARGE a
	 * message that does not fit stays queued and the kernel reports its
	 * size in msgh_size, so nothing is lost. */
	alloc = sizeof(mach_msg_header_t) + 64 +
	    sizeof(mach_msg_audit_trailer_t);
	message = malloc(alloc);
	if (message == NULL)
		return (-1);
	request = &message->header;
	request->msgh_size = alloc - sizeof(mach_msg_audit_trailer_t);
	request->msgh_local_port = src;
	kr = mach_msg(request, opts, 0, request->msgh_size, src,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	if (kr == MACH_RCV_TOO_LARGE) {
		/* ipc_mqueue.c compares message size + trailer against
		 * rcv_size, so the receive size includes the trailer. */
		alloc = request->msgh_size + sizeof(mach_msg_audit_trailer_t);
		free(message);
		message = malloc(alloc);
		if (message == NULL)
			return (-1);
		request = &message->header;
		request->msgh_size = alloc;
		request->msgh_local_port = src;
		kr = mach_msg(request, opts, 0, request->msgh_size, src,
		    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	}

	if (kr != 0) {
		debugf("failed, kr=%d", kr);
		free(message);
		return (-1);
	}

	if (request->msgh_id == MACH_NOTIFY_NO_SENDERS ||
	    request->msgh_id == MACH_NOTIFY_DEAD_NAME) {
		if (request->msgh_id == MACH_NOTIFY_DEAD_NAME &&
		    request->msgh_size >=
		    offsetof(mach_dead_name_notification_t, not_port) +
		    sizeof(mach_port_name_t)) {
			mach_dead_name_notification_t *dn =
			    (mach_dead_name_notification_t *)request;
			if (MACH_PORT_VALID(dn->not_port))
				(void)mach_port_deallocate(mach_task_self(),
				    dn->not_port);
		}
		mach_msg_destroy(request);
		free(message);
		return (0);
	}
	if (request->msgh_id == MACH_NOTIFY_SEND_ONCE ||
	    request->msgh_id == MACH_NOTIFY_PORT_DELETED) {
		/* A dropped send-once or deleted-port notification is not a
		 * peer-death EOF and carries a 0-byte payload; ignore it so
		 * callers do not mistake payload_len==0 for a disconnect. */
		mach_msg_destroy(request);
		free(message);
		errno = EAGAIN;
		return (-1);
	}

	debugf("msgh_size=%d bits=%x", message->header.msgh_size,
	    message->header.msgh_bits);

	*remote = (xpc_port_t)request->msgh_remote_port;

	if (message->header.msgh_bits & MACH_MSGH_BITS_COMPLEX) {
		mach_msg_body_t *body;
		mach_msg_port_descriptor_t *descs;
		uint32_t count;

		body = (mach_msg_body_t *)((char *)request +
		    sizeof(mach_msg_header_t));
		count = body->msgh_descriptor_count;
		descs = (mach_msg_port_descriptor_t *)(body + 1);
		payload_off = sizeof(mach_msg_header_t) +
		    sizeof(mach_msg_body_t) +
		    count * sizeof(mach_msg_port_descriptor_t);
		if (count > 0) {
			*res = calloc(count, sizeof(**res));
			if (*res == NULL) {
				free(message);
				return (-1);
			}
			*nres = count;
			for (i = 0; i < count; i++) {
				/* Only port descriptors are produced by
				 * mach_send above; other kinds are
				 * destroyed by mach_msg_destroy rules and
				 * reported as NULL ports. */
				(*res)[i].xr_type = XPC_RESOURCE_PORT;
				(*res)[i].xr_disp = descs[i].disposition;
				(*res)[i].xr_port = descs[i].name;
				if (descs[i].type != MACH_MSG_PORT_DESCRIPTOR)
					(*res)[i].xr_port = MACH_PORT_NULL;
			}
		}
	} else {
		payload_off = sizeof(mach_msg_header_t);
	}
	if (message->header.msgh_size < payload_off) {
		free(*res);
		*res = NULL;
		*nres = 0;
		free(message);
		return (-1);
	}
	payload_len = message->header.msgh_size - payload_off;
	*buf = malloc(payload_len > 0 ? payload_len : 1);
	if (*buf == NULL) {
		free(*res);
		*res = NULL;
		*nres = 0;
		free(message);
		return (-1);
	}
	memcpy(*buf, (char *)request + payload_off, payload_len);
	*len = payload_len;

	tr = (mach_msg_trailer_t *)((char *)message + request->msgh_size);
	auditp = &((mach_msg_audit_trailer_t *)tr)->msgh_audit;
	if (creds != NULL) {
		/* Same field mapping as openbsm audit_token_to_au32()
		 * (Libraries/openbsm/libbsm/bsm_wrappers.c:472), inlined so
		 * libxpc does not depend on libbsm. */
		creds->xc_audit_token = *auditp;
		creds->xc_remote_euid = (uid_t)auditp->val[1];
		creds->xc_remote_guid = (gid_t)auditp->val[2];
		creds->xc_remote_pid = (pid_t)auditp->val[5];
		creds->xc_remote_asid = (au_asid_t)auditp->val[6];
	}
	free(message);
	return ((int)payload_len);
}

struct xpc_transport mach_transport = {
    	.xt_name = "mach",
	.xt_listen = mach_listen,
	.xt_lookup = mach_lookup,
    	.xt_port_to_string = mach_port_to_string,
    	.xt_port_compare = mach_port_compare,
    	.xt_create_client_source = mach_create_client_source,
    	.xt_create_server_source = mach_create_server_source,
	.xt_send = mach_send,
	.xt_recv = mach_recv
};
