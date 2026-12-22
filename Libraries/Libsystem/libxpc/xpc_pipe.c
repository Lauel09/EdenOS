/*
 * Mach-backed xpc_pipe implementation (launchd / bootstrap / private SPI).
 */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <mach/mach.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <mach/host_special_ports.h>
#include <servers/bootstrap.h>
#include <sys/fileport.h>

#include "xpc/launchd.h"
#include "xpc_internal.h"

struct xpc_pipe_state {
	xpc_pipe_t handle;
	uint64_t flags;
	int valid;
	mach_port_t remote_port;
	mach_port_t local_port;
	struct xpc_pipe_state *next;
};

static pthread_mutex_t s_pipe_lock = PTHREAD_MUTEX_INITIALIZER;
static struct xpc_pipe_state *s_pipes;
static uint64_t s_pipe_next_id = 1;
extern xpc_object_t xpc_unpack(void *buf, size_t size,
    struct xpc_resource *res, size_t nres);
xpc_pipe_t xpc_pipe_create_from_port(mach_port_t port, uint64_t flags);

static mach_port_t
xpc_pipe_alloc_reply_port(void)
{
	mach_port_t mp = MACH_PORT_NULL;
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &mp) != KERN_SUCCESS)
		return MACH_PORT_NULL;
	if (mach_port_insert_right(mach_task_self(), mp, mp,
	    MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
		(void)mach_port_mod_refs(mach_task_self(), mp,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		return MACH_PORT_NULL;
	}
	return mp;
}

static pthread_once_t s_reply_key_once = PTHREAD_ONCE_INIT;
static pthread_key_t s_reply_port_key;

static void
xpc_pipe_free_reply_port(mach_port_t mp)
{
	if (!MACH_PORT_VALID(mp))
		return;
	(void)mach_port_mod_refs(mach_task_self(), mp, MACH_PORT_RIGHT_RECEIVE,
	    -1);
	(void)mach_port_deallocate(mach_task_self(), mp);
}

static void
xpc_pipe_reply_port_dtor(void *val)
{
	mach_port_t mp = (mach_port_t)(uintptr_t)val;
	if (MACH_PORT_VALID(mp))
		xpc_pipe_free_reply_port(mp);
}

static void
xpc_pipe_init_reply_key(void)
{
	(void)pthread_key_create(&s_reply_port_key, xpc_pipe_reply_port_dtor);
}

static mach_port_t
xpc_pipe_get_thread_reply_port(void)
{
	(void)pthread_once(&s_reply_key_once, xpc_pipe_init_reply_key);
	mach_port_t mp =
	    (mach_port_t)(uintptr_t)pthread_getspecific(s_reply_port_key);
	if (MACH_PORT_VALID(mp))
		return mp;
	mp = xpc_pipe_alloc_reply_port();
	if (MACH_PORT_VALID(mp))
		(void)pthread_setspecific(s_reply_port_key,
		    (void *)(uintptr_t)mp);
	return mp;
}

static void
xpc_pipe_reset_thread_reply_port(void)
{
	(void)pthread_once(&s_reply_key_once, xpc_pipe_init_reply_key);
	mach_port_t mp =
	    (mach_port_t)(uintptr_t)pthread_getspecific(s_reply_port_key);
	if (MACH_PORT_VALID(mp)) {
		(void)pthread_setspecific(s_reply_port_key, NULL);
		xpc_pipe_free_reply_port(mp);
	}
}

static struct xpc_pipe_state *
xpc_pipe_state_find_nolock(xpc_pipe_t handle)
{
	struct xpc_pipe_state *it = s_pipes;
	while (it != NULL) {
		if (it->handle == handle)
			return it;
		it = it->next;
	}
	return NULL;
}

static xpc_pipe_t
xpc_pipe_alloc_handle(mach_port_t remote_port)
{
	xpc_u val;
	memset(&val, 0, sizeof(val));
	val.port = remote_port;
	return (xpc_pipe_t)_xpc_prim_create(_XPC_TYPE_PIPE, val, 0);
}

xpc_pipe_t
xpc_pipe_create(const char *name, uint64_t flags)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_pipe_state *state;
	xpc_pipe_t handle;
	xpc_port_t local = 0, remote = 0;

	/* As on macOS, a pipe exists only for a name the bootstrap server
	 * knows; the pipe then speaks Mach to that service. */
	if (name == NULL)
		return NULL;
	if (transport->xt_lookup(name, &local, &remote) != 0)
		return NULL;

	handle = xpc_pipe_alloc_handle((mach_port_t)(uintptr_t)remote);
	if (handle == NULL) {
		mach_port_deallocate(mach_task_self(),
		    (mach_port_t)(uintptr_t)local);
		return NULL;
	}

	state = calloc(1, sizeof(*state));
	if (state == NULL) {
		mach_port_deallocate(mach_task_self(),
		    (mach_port_t)(uintptr_t)local);
		xpc_release(handle);
		return NULL;
	}

	state->handle = handle;
	state->flags = flags;
	state->valid = 1;
	state->local_port = (mach_port_t)(uintptr_t)local;
	state->remote_port = (mach_port_t)(uintptr_t)remote;

	pthread_mutex_lock(&s_pipe_lock);
	state->next = s_pipes;
	s_pipes = state;
	pthread_mutex_unlock(&s_pipe_lock);

	return handle;
}

void
xpc_pipe_invalidate(xpc_pipe_t pipe)
{
	pthread_mutex_lock(&s_pipe_lock);
	struct xpc_pipe_state *prev = NULL;
	struct xpc_pipe_state *state = s_pipes;
	while (state != NULL) {
		if (state->handle == pipe)
			break;
		prev = state;
		state = state->next;
	}
	if (state != NULL) {
		if (prev == NULL)
			s_pipes = state->next;
		else
			prev->next = state->next;

		if (state->valid) {
			state->valid = 0;
			if (MACH_PORT_VALID(state->local_port)) {
				(void)mach_port_mod_refs(mach_task_self(),
				    state->local_port, MACH_PORT_RIGHT_RECEIVE,
				    -1);
				(void)mach_port_deallocate(mach_task_self(),
				    state->local_port);
			}
		}
		free(state);
	}
	pthread_mutex_unlock(&s_pipe_lock);
}

static int
xpc_pipe_debug_enabled(void)
{
	static int enabled = -1;
	if (enabled < 0) {
		const char *e = getenv("EDEN_XPC_PIPE_DEBUG");
		enabled = (e != NULL && e[0] != '\0' && e[0] != '0') ? 1 : 0;
	}
	return enabled;
}

static int
b14_trace(void)
{
	return access("/tmp/B14-trace", F_OK) == 0;
}

/*
 * Modern launchctl passes a NULL pipe to _xpc_pipe_interface_routine: the
 * real libxpc is expected to use launchd's HOST_LAUNCHCTL_PORT for it.
 * Fall back to the bootstrap port when that special port is unavailable
 * (unprivileged callers).
 */
static xpc_pipe_t
b14_default_pipe(void)
{
	static xpc_pipe_t pipe;
	static pthread_mutex_t default_pipe_lock = PTHREAD_MUTEX_INITIALIZER;
	mach_port_t sp = MACH_PORT_NULL;

	pthread_mutex_lock(&default_pipe_lock);
	if (pipe == NULL) {
		if (host_get_special_port(mach_host_self(), HOST_LOCAL_NODE,
		    HOST_LAUNCHCTL_PORT, &sp) != KERN_SUCCESS ||
		    !MACH_PORT_VALID(sp))
			sp = bootstrap_port;
		if (MACH_PORT_VALID(sp))
			pipe = xpc_pipe_create_from_port(sp, 0);
	}
	pthread_mutex_unlock(&default_pipe_lock);
	return pipe;
}

static void
b14_trace_printf(const char *fmt, ...)
{
	static int fd = -2;
	va_list ap;
	char buf[512];
	int n;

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

static void
b14_client_log(const char *fmt, ...)
{
	static int fd = -2;
	char buf[512];
	va_list ap;
	int n;

	if (!xpc_pipe_debug_enabled())
		return;
	static int enabled = -1;

	if (enabled < 0)
		enabled = getenv("B14_DEBUG_PIPE") != NULL ? 1 : 0;
	if (!enabled)
		return;
	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		if ((size_t)n >= sizeof(buf))
			n = sizeof(buf) - 1;
		(void)write(fd, buf, n);
	}
}

/*
 * Pack and send an XPC dictionary over Mach when the reply port is a send or
 * send-once right owned by this task (e.g. cross-process forwarding where this
 * task does not hold the receive right for MACH_MSG_TYPE_MAKE_SEND).
 */
static int
xpc_pipe_send_move_reply(xpc_object_t msg, uint64_t id, mach_port_t reply_port,
    mach_msg_type_name_t reply_disp, mach_port_t remote_port)
{
	struct xpc_resource_list list = { 0 };
	mpack_writer_t writer;
	char *packed = NULL;
	size_t packed_size = 0;
	size_t frame_len, payload_off, msg_size;
	struct xpc_frame_header *fh;
	kern_return_t kr;
	int rc = 0;

	mpack_writer_init_growable(&writer, &packed, &packed_size);
	xpc2mpack_r(&writer, msg, &list);
	if (mpack_writer_destroy(&writer) != mpack_ok) {
		free(packed);
		free(list.items);
		return -1;
	}

	frame_len = sizeof(*fh) + packed_size;
	if (list.count == 0) {
		payload_off = sizeof(mach_msg_header_t);
		msg_size = (payload_off + frame_len + 63) & ~(size_t)63;
		mach_msg_header_t *hdr = calloc(1, msg_size);
		if (hdr == NULL) {
			free(packed);
			free(list.items);
			return -1;
		}
		hdr->msgh_bits =
		    MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, reply_disp);
		hdr->msgh_size = (mach_msg_size_t)msg_size;
		hdr->msgh_remote_port = remote_port;
		hdr->msgh_local_port = reply_port;
		fh = (struct xpc_frame_header *)((char *)hdr + payload_off);
		fh->version = XPC_PROTOCOL_VERSION;
		fh->id = id;
		fh->length = packed_size;
		if (MACH_PORT_VALID(reply_port))
			fh->spare[0] = 1;
		memcpy((char *)(fh + 1), packed, packed_size);
		kr = mach_msg_send(hdr);
		free(hdr);
		if (kr != KERN_SUCCESS)
			rc = -1;
	} else {
		payload_off = sizeof(mach_msg_header_t) +
		    sizeof(mach_msg_body_t) +
		    list.count * sizeof(mach_msg_port_descriptor_t);
		msg_size = (payload_off + frame_len + 63) & ~(size_t)63;
		char *buf = calloc(1, msg_size);
		if (buf == NULL) {
			free(packed);
			free(list.items);
			return -1;
		}
		mach_msg_header_t *hdr = (mach_msg_header_t *)buf;
		mach_msg_body_t *body = (mach_msg_body_t *)(hdr + 1);
		mach_msg_port_descriptor_t *descs =
		    (mach_msg_port_descriptor_t *)(body + 1);
		hdr->msgh_bits =
		    MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, reply_disp) |
		    MACH_MSGH_BITS_COMPLEX;
		hdr->msgh_size = (mach_msg_size_t)msg_size;
		hdr->msgh_remote_port = remote_port;
		hdr->msgh_local_port = reply_port;
		body->msgh_descriptor_count = (mach_msg_size_t)list.count;
		for (size_t i = 0; i < list.count; i++) {
			if (list.items[i].xr_type == XPC_RESOURCE_FD) {
				fileport_t fp = MACH_PORT_NULL;
				if (fileport_makeport(list.items[i].xr_fd,
				    &fp) != 0) {
					for (size_t j = 0; j < i; j++) {
						if (list.items[j].xr_type ==
						    XPC_RESOURCE_FD &&
						    descs[j].name !=
						    MACH_PORT_NULL)
							(void)mach_port_deallocate(
							    mach_task_self(),
							    descs[j].name);
					}
					free(buf);
					free(packed);
					free(list.items);
					return -1;
				}
				descs[i].name = fp;
				descs[i].disposition = MACH_MSG_TYPE_MOVE_SEND;
			} else {
				descs[i].name = list.items[i].xr_port;
				descs[i].disposition =
				    (mach_msg_type_name_t)list.items[i].xr_disp;
			}
			descs[i].type = MACH_MSG_PORT_DESCRIPTOR;
		}
		fh = (struct xpc_frame_header *)(buf + payload_off);
		fh->version = XPC_PROTOCOL_VERSION;
		fh->id = id;
		fh->length = packed_size;
		if (MACH_PORT_VALID(reply_port))
			fh->spare[0] = 1;
		memcpy((char *)(fh + 1), packed, packed_size);
		kr = mach_msg_send(hdr);
		if (kr != KERN_SUCCESS) {
			for (size_t i = 0; i < list.count; i++) {
				if (list.items[i].xr_type == XPC_RESOURCE_FD &&
				    descs[i].name != MACH_PORT_NULL)
					(void)mach_port_deallocate(
					    mach_task_self(), descs[i].name);
			}
			rc = -1;
		}
		free(buf);
	}

	free(packed);
	free(list.items);
	return rc;
}

int
xpc_pipe_routine_with_flags(xpc_pipe_t pipe, xpc_object_t msg,
    xpc_object_t *reply, uint64_t flags)
{
	struct xpc_pipe_state *state;
	mach_port_t local, remote;
	uint64_t id;
	xpc_port_t src = NULL;
	uint64_t rid = 0;
	struct xpc_credentials creds;
	mach_port_t call_local;
	int own_reply_port = 0;
	int sret, rret;

	(void)flags;

	if (reply != NULL)
		*reply = NULL;

	if (pipe == NULL || msg == NULL)
		return EINVAL;

	pthread_mutex_lock(&s_pipe_lock);
	state = xpc_pipe_state_find_nolock(pipe);
	if (state == NULL || !state->valid) {
		pthread_mutex_unlock(&s_pipe_lock);
		return EPIPE;
	}
	local = state->local_port;
	remote = state->remote_port;
	pthread_mutex_unlock(&s_pipe_lock);

	id = __atomic_add_fetch(&s_pipe_next_id, 1, __ATOMIC_RELAXED);
	call_local = local;

	/* Use an exclusive per-thread reply port so concurrent threads sharing
	 * the same xpc_pipe_t never race or steal each other's replies, and
	 * avoid per-call Mach port allocation churn. */
	if (reply != NULL) {
		call_local = xpc_pipe_get_thread_reply_port();
		if (!MACH_PORT_VALID(call_local))
			return ENOMEM;
		own_reply_port = 1;
		((struct xpc_object *)msg)->xo_flags |= _XPC_EXPECTS_REPLY;
	}
	sret = xpc_pipe_send(msg, id, (xpc_port_t)(uintptr_t)call_local,
	    (xpc_port_t)(uintptr_t)remote);
	if (reply != NULL)
		((struct xpc_object *)msg)->xo_flags &= ~_XPC_EXPECTS_REPLY;
	if (sret != 0) {
		if (own_reply_port)
			xpc_pipe_reset_thread_reply_port();
		return EPIPE; /* host: dead service send reports EPIPE */
	}
	if (reply == NULL)
		return 0;
	rret = xpc_pipe_receive((xpc_port_t)(uintptr_t)call_local, &src, reply,
	    &rid, &creds);
	if (MACH_PORT_VALID((mach_port_t)(uintptr_t)src))
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)(uintptr_t)src);
	if (rret < 0 || *reply == NULL) {
		xpc_pipe_reset_thread_reply_port();
		return EIO;
	}
	return 0;
}

int
xpc_pipe_routine(xpc_pipe_t pipe, xpc_object_t msg, xpc_object_t *reply)
{
	return xpc_pipe_routine_with_flags(pipe, msg, reply, 0);
}

int
xpc_pipe_routine_async(xpc_pipe_t pipe, xpc_object_t msg,
    mach_port_t reply_port)
{
	struct xpc_pipe_state *state;
	mach_port_t remote;
	uint64_t id;
	int sret;

	if (pipe == NULL || msg == NULL)
		return EINVAL;

	pthread_mutex_lock(&s_pipe_lock);
	state = xpc_pipe_state_find_nolock(pipe);
	if (state == NULL || !state->valid) {
		pthread_mutex_unlock(&s_pipe_lock);
		return EPIPE;
	}
	remote = state->remote_port;
	pthread_mutex_unlock(&s_pipe_lock);

	id = __atomic_add_fetch(&s_pipe_next_id, 1, __ATOMIC_RELAXED);
	if (MACH_PORT_VALID(reply_port)) {
		mach_port_type_t ptype = 0;
		if (mach_port_type(mach_task_self(), reply_port, &ptype) !=
		    KERN_SUCCESS)
			return EINVAL;
		if ((ptype & MACH_PORT_TYPE_RECEIVE) != 0) {
			((struct xpc_object *)msg)->xo_flags |=
			    _XPC_EXPECTS_REPLY;
			sret = xpc_pipe_send(msg, id,
			    (xpc_port_t)(uintptr_t)reply_port,
			    (xpc_port_t)(uintptr_t)remote);
			((struct xpc_object *)msg)->xo_flags &=
			    ~_XPC_EXPECTS_REPLY;
		} else if ((ptype & MACH_PORT_TYPE_SEND) != 0) {
			sret = xpc_pipe_send_move_reply(msg, id, reply_port,
			    MACH_MSG_TYPE_COPY_SEND, remote);
		} else if ((ptype & MACH_PORT_TYPE_SEND_ONCE) != 0) {
			sret = xpc_pipe_send_move_reply(msg, id, reply_port,
			    MACH_MSG_TYPE_MOVE_SEND_ONCE, remote);
		} else {
			return EINVAL;
		}
	} else {
		sret = xpc_pipe_send(msg, id,
		    (xpc_port_t)(uintptr_t)MACH_PORT_NULL,
		    (xpc_port_t)(uintptr_t)remote);
	}
	return sret != 0 ? EPIPE : 0;
}

int
xpc_pipe_routine_forward(xpc_pipe_t forward_to, xpc_object_t request)
{
	struct xpc_pipe_state *state;
	struct xpc_object *xo = (struct xpc_object *)request;
	mach_port_t remote, rp;
	uint64_t wire_id;
	int sret;

	if (forward_to == NULL || xo == NULL)
		return EINVAL;

	pthread_mutex_lock(&s_pipe_lock);
	state = xpc_pipe_state_find_nolock(forward_to);
	if (state == NULL || !state->valid) {
		pthread_mutex_unlock(&s_pipe_lock);
		return EPIPE;
	}
	remote = state->remote_port;
	pthread_mutex_unlock(&s_pipe_lock);

	rp = (mach_port_t)(uintptr_t)__atomic_exchange_n(&xo->xo_reply_port,
	    (xpc_port_t)0, __ATOMIC_ACQ_REL);
	wire_id = xo->xo_wire_id != 0
	    ? xo->xo_wire_id
	    : __atomic_add_fetch(&s_pipe_next_id, 1, __ATOMIC_RELAXED);

	if (MACH_PORT_VALID(rp)) {
		mach_port_type_t ptype = 0;
		if (mach_port_type(mach_task_self(), rp, &ptype) ==
		    KERN_SUCCESS && (ptype & MACH_PORT_TYPE_RECEIVE) != 0) {
			xo->xo_flags |= _XPC_EXPECTS_REPLY;
			sret = xpc_pipe_send(request, wire_id,
			    (xpc_port_t)(uintptr_t)rp,
			    (xpc_port_t)(uintptr_t)remote);
			xo->xo_flags &= ~_XPC_EXPECTS_REPLY;
			(void)mach_port_deallocate(mach_task_self(), rp);
		} else {
			mach_msg_type_name_t disp =
			    (ptype & MACH_PORT_TYPE_SEND_ONCE) != 0
			    ? MACH_MSG_TYPE_MOVE_SEND_ONCE
			    : MACH_MSG_TYPE_MOVE_SEND;
			sret = xpc_pipe_send_move_reply(request, wire_id, rp,
			    disp, remote);
			if (sret != 0)
				(void)mach_port_deallocate(mach_task_self(),
				    rp);
		}
	} else {
		sret = xpc_pipe_send(request, wire_id,
		    (xpc_port_t)(uintptr_t)MACH_PORT_NULL,
		    (xpc_port_t)(uintptr_t)remote);
	}
	return sret != 0 ? EPIPE : 0;
}

xpc_pipe_t
xpc_pipe_create_from_port(mach_port_t port, uint64_t flags)
{
	xpc_pipe_t handle;
	struct xpc_pipe_state *state;
	mach_port_t local = MACH_PORT_NULL;

	/* Host probe C269: only MACH_PORT_NULL or a name with a send right
	 * yields a pipe; a dead name or a receive-only right yields NULL. */
	if (port != MACH_PORT_NULL) {
		mach_port_type_t ptype = 0;
		if (mach_port_type(mach_task_self(), port, &ptype) !=
		    KERN_SUCCESS || (ptype & MACH_PORT_TYPE_SEND) == 0)
			return NULL;
	}
	handle = xpc_pipe_alloc_handle(port);
	if (handle == NULL)
		return NULL;
	state = calloc(1, sizeof(*state));
	if (state == NULL) {
		xpc_release(handle);
		return NULL;
	}
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &local) != KERN_SUCCESS ||
	    mach_port_insert_right(mach_task_self(), local, local,
	    MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
		free(state);
		xpc_release(handle);
		return NULL;
	}
	state->handle = handle;
	state->flags = flags;
	state->valid = 1;
	state->remote_port = port;
	state->local_port = local;
	b14_client_log("B14CLI create_from_port remote=%x local=%x flags=%llx\n",
	    port, local, (unsigned long long)flags);

	pthread_mutex_lock(&s_pipe_lock);
	state->next = s_pipes;
	s_pipes = state;
	pthread_mutex_unlock(&s_pipe_lock);

	return handle;
}

int
_xpc_pipe_interface_routine(xpc_pipe_t pipe, uint64_t routine, xpc_object_t msg,
    xpc_object_t *reply, uint64_t flags)
{
	struct xpc_pipe_state *state;
	xpc_object_t payload;
	xpc_port_t src;
	uint64_t rid, id;
	struct xpc_credentials creds;
	int ret;

	(void)flags;
	if (reply != NULL)
		*reply = NULL;
	if (msg == NULL)
		return EINVAL;
	if (pipe == NULL) {
		pipe = b14_default_pipe();
		if (pipe == NULL)
			return EINVAL;
	}

	pthread_mutex_lock(&s_pipe_lock);
	state = xpc_pipe_state_find_nolock(pipe);
	if (state == NULL || !state->valid) {
		pthread_mutex_unlock(&s_pipe_lock);
		return EPIPE;
	}
	mach_port_t local = state->local_port;
	mach_port_t remote = state->remote_port;
	pthread_mutex_unlock(&s_pipe_lock);

	payload = msg;
	if (xpc_get_type(msg) == XPC_TYPE_DICTIONARY &&
	    xpc_dictionary_get_value(msg, "routine") == NULL) {
		xpc_object_t copy = xpc_dictionary_create(NULL, NULL, 0);
		if (copy != NULL) {
			xpc_dictionary_apply(msg,
			    ^bool(const char *k, xpc_object_t v) {
				xpc_dictionary_set_value(copy, k, v);
				return true;
			});
			xpc_dictionary_set_uint64(copy, "routine", routine);
			payload = copy;
		}
	}
	mach_port_t call_local = local;
	int own_reply_port = 0;

	if (reply != NULL) {
		call_local = xpc_pipe_get_thread_reply_port();
		if (!MACH_PORT_VALID(call_local)) {
			if (payload != msg)
				xpc_release(payload);
			return ENOMEM;
		}
		own_reply_port = 1;
	}
	id = __atomic_add_fetch(&s_pipe_next_id, 1, __ATOMIC_RELAXED);
	b14_client_log(
	    "B14CLI routine send local=%x remote=%x id=%llu routine=%llu\n",
	    call_local, remote, (unsigned long long)id,
	    (unsigned long long)routine);
	/* The peer may only build a reply for a message that asks for one
	 * (xpc_dictionary_create_reply); the flag is wire state, not a
	 * lasting property of the caller's object. */
	if (reply != NULL)
		((struct xpc_object *)payload)->xo_flags |= _XPC_EXPECTS_REPLY;
	ret = xpc_pipe_send(payload, id, (xpc_port_t)(uintptr_t)call_local,
	    (xpc_port_t)(uintptr_t)remote);
	if (reply != NULL)
		((struct xpc_object *)payload)->xo_flags &= ~_XPC_EXPECTS_REPLY;
	if (payload != msg)
		xpc_release(payload);
	if (ret != 0) {
		if (own_reply_port)
			xpc_pipe_reset_thread_reply_port();
		b14_client_log("B14CLI routine send FAILED ret=%d errno=%d\n",
		    ret, errno);
		return EIO;
	}
	if (reply == NULL)
		return 0;
	src = NULL;
	ret = xpc_pipe_receive((xpc_port_t)(uintptr_t)call_local, &src, reply,
	    &rid, &creds);
	if (MACH_PORT_VALID((mach_port_t)(uintptr_t)src))
		(void)mach_port_deallocate(mach_task_self(),
		    (mach_port_t)(uintptr_t)src);
	if (ret < 0 || *reply == NULL) {
		xpc_pipe_reset_thread_reply_port();
		b14_client_log("B14CLI routine recv FAILED ret=%d\n", ret);
		return EIO;
	}
	b14_client_log("B14CLI routine recv ok rid=%llu err=%lld\n",
	    (unsigned long long)rid,
	    (long long)(xpc_get_type(*reply) == XPC_TYPE_DICTIONARY
		? xpc_dictionary_get_uint64(*reply, "error")
		: -999));
	return 0;
}

/*
 * launchd's event loop (runtime.c:1155) receives messages on a port set:
 * XPC pipe frames are unpacked for the XPC demuxers, everything else goes
 * to the MIG demux.  A return of 1 means "no message" (timeout), which
 * launchd treats as a normal idle pass.
 */
int
xpc_pipe_try_receive(mach_port_t ipc_port_set, xpc_object_t *request,
    mach_port_t *recvp,
    boolean_t (*demux)(mach_msg_header_t *, mach_msg_header_t *),
    mach_msg_size_t msg_size, int flags)
{
	mach_msg_header_t *req;
	mach_msg_header_t *rep;
	mach_msg_size_t rcv_size;
	mach_msg_return_t mr;
	int ret = EINVAL;

	(void)flags;

	if (request == NULL || recvp == NULL || demux == NULL)
		return EINVAL;

	if (msg_size == 0)
		msg_size = 4096;
	rcv_size = msg_size + sizeof(mach_msg_audit_trailer_t);

	req = calloc(1, rcv_size);
	rep = calloc(1, rcv_size);
	if (req == NULL || rep == NULL) {
		free(req);
		free(rep);
		return ENOMEM;
	}

	mr = mach_msg(req,
	    MACH_RCV_MSG | MACH_RCV_TIMEOUT | MACH_RCV_LARGE |
	    MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT) |
	    MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0),
	    0, rcv_size, ipc_port_set, 1000, MACH_PORT_NULL);

	if (mr == MACH_RCV_TOO_LARGE) {
		rcv_size = req->msgh_size + sizeof(mach_msg_audit_trailer_t);
		free(req);
		free(rep);
		req = calloc(1, rcv_size);
		rep = calloc(1, rcv_size);
		if (req == NULL || rep == NULL) {
			ret = ENOMEM;
			goto out;
		}
		mr = mach_msg(req,
		    MACH_RCV_MSG | MACH_RCV_TIMEOUT | MACH_RCV_LARGE |
		    MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT) |
		    MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0),
		    0, rcv_size, ipc_port_set, 1000, MACH_PORT_NULL);
	}

	if (mr == MACH_RCV_TIMED_OUT || mr == MACH_RCV_INTERRUPTED) {
		ret = 1;
		goto out;
	}
	if (mr != MACH_MSG_SUCCESS) {
		/* Host probe C260: an invalid port set returns EIO and leaves
		 * the out parameters untouched. */
		ret = EIO;
		goto out;
	}
	*request = NULL;
	*recvp = MACH_PORT_NULL;

	if (b14_trace()) {
		uint32_t w[4] = { 0, 0, 0, 0 };
		if (req->msgh_size >= (int)sizeof(mach_msg_header_t) + 16)
			memcpy(w, (char *)req + sizeof(mach_msg_header_t),
			    sizeof(w));
		b14_trace_printf(
		    "B14RX id=%d bits=%x size=%d local=%x remote=%x w=%08x %08x %08x %08x\n",
		    req->msgh_id, req->msgh_bits, req->msgh_size,
		    req->msgh_local_port, req->msgh_remote_port, w[0], w[1],
		    w[2], w[3]);
	}

	/* Eden: XPC pipe frame (guest mpack framing) instead of MIG. */
	if (xpc_pipe_debug_enabled()) {
		static int b14_dbg_fd = -2;
		uint32_t w[4] = { 0, 0, 0, 0 };
		char line[256];
		int ln;

		if (b14_dbg_fd == -2)
			b14_dbg_fd = open("/dev/console", O_WRONLY);
		if (req->msgh_size >= (int)sizeof(mach_msg_header_t) + 16)
			memcpy(w, (char *)req + sizeof(mach_msg_header_t),
			    sizeof(w));
		ln = snprintf(line, sizeof(line),
		    "B14DBG tryrecv id=%d bits=%x size=%d local=%x remote=%x w=%08x %08x %08x %08x\n",
		    req->msgh_id, req->msgh_bits, req->msgh_size,
		    req->msgh_local_port, req->msgh_remote_port, w[0], w[1],
		    w[2], w[3]);
		if (b14_dbg_fd >= 0 && ln > 0)
			(void)write(b14_dbg_fd, line, ln);
	}
	{
		mach_msg_port_descriptor_t *descs = NULL;
		uint32_t ndesc = 0;
		size_t payload_off = sizeof(mach_msg_header_t);

		if (req->msgh_bits & MACH_MSGH_BITS_COMPLEX) {
			mach_msg_body_t *body = (mach_msg_body_t *)((char *)req +
			    sizeof(mach_msg_header_t));
			ndesc = body->msgh_descriptor_count;
			descs = (mach_msg_port_descriptor_t *)(body + 1);
			payload_off += sizeof(mach_msg_body_t) +
			    ndesc * sizeof(mach_msg_port_descriptor_t);
		}
		if (req->msgh_size >=
		    payload_off + sizeof(struct xpc_frame_header)) {
			struct xpc_frame_header *fh =
			    (struct xpc_frame_header *)((char *)req +
			    payload_off);
			if (fh->version == XPC_PROTOCOL_VERSION &&
			    fh->id != 0 &&
			    fh->length <=
			    req->msgh_size - payload_off - sizeof(*fh)) {
				struct xpc_resource *res = NULL;
				xpc_object_t obj = NULL;

				if (ndesc > 0) {
					res = calloc(ndesc, sizeof(*res));
					for (uint32_t i = 0; i < ndesc; i++) {
						res[i].xr_type =
						    XPC_RESOURCE_PORT;
						res[i].xr_disp =
						    descs[i].disposition;
						res[i].xr_port =
						    descs[i].type ==
						    MACH_MSG_PORT_DESCRIPTOR
						    ? descs[i].name
						    : MACH_PORT_NULL;
					}
				}
				obj = xpc_unpack((char *)fh + sizeof(*fh),
				    fh->length, res, ndesc);
				free(res);
				if (obj != NULL) {
					mach_msg_audit_trailer_t *tr =
					    (mach_msg_audit_trailer_t *)((char *)req +
					    req->msgh_size);
					audit_token_t *tok =
					    malloc(sizeof(audit_token_t));

					if (tok != NULL) {
						*tok = tr->msgh_audit;
						((struct xpc_object *)obj)->xo_audit_token =
						    tok;
					}
					((struct xpc_object *)obj)->xo_flags |=
					    _XPC_FROM_WIRE;
					((struct xpc_object *)obj)->xo_wire_id =
					    fh->id;
					if ((fh->spare[0] & 1) ||
					    MACH_PORT_VALID(
					    req->msgh_remote_port))
						((struct xpc_object *)obj)->xo_flags |=
						    _XPC_EXPECTS_REPLY;
					((struct xpc_object *)obj)->xo_reply_port =
					    (xpc_port_t)(uintptr_t)req->msgh_remote_port;
					((struct xpc_object *)obj)->xo_reply_local =
					    (xpc_port_t)(uintptr_t)req->msgh_local_port;
					*request = obj;
					*recvp = req->msgh_local_port;
					/* Keep msgh_remote_port (moved to obj->xo_reply_port) and
					 * descriptor ports (moved to obj); skip mach_msg_destroy. */
					ret = 0;
					goto out;
				}
			}
		}
	}

	/*
	 * Reply the way mach_msg_server_once() does (libsyscall/mach/mach_msg.c).
	 * MIG_NO_REPLY means the routine kept the reply right to answer later
	 * (launchd_log_drain parks syslogd's request this way); sending here
	 * would consume that send-once right and the deferred reply would fail.
	 * Notifications carry no reply port, so there is nothing to send.
	 */
	ret = demux(req, rep) ? 0 : EINVAL;

	if (!(rep->msgh_bits & MACH_MSGH_BITS_COMPLEX)) {
		kern_return_t rc = ((mig_reply_error_t *)rep)->RetCode;

		if (rc == MIG_NO_REPLY) {
			rep->msgh_remote_port = MACH_PORT_NULL;
		} else if (rc != KERN_SUCCESS) {
			/* Destroy the request but not the reply port MIG moved. */
			req->msgh_remote_port = MACH_PORT_NULL;
			mach_msg_destroy(req);
		}
	}

	if (rep->msgh_remote_port != MACH_PORT_NULL) {
		mach_msg_option_t opt = MACH_SEND_MSG;

		if (MACH_MSGH_BITS_REMOTE(rep->msgh_bits) !=
		    MACH_MSG_TYPE_MOVE_SEND_ONCE)
			opt |= MACH_SEND_TIMEOUT;
		mr = mach_msg(rep, opt, rep->msgh_size, 0, MACH_PORT_NULL,
		    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		if (mr == MACH_SEND_INVALID_DEST || mr == MACH_SEND_TIMED_OUT)
			mach_msg_destroy(rep);
	}

out:
	free(req);
	free(rep);
	return ret;
}

int
xpc_pipe_routine_reply(xpc_object_t reply)
{
	struct xpc_object *xo = (struct xpc_object *)reply;
	mach_port_t rp, lp;
	int rc;

	if (xo == NULL)
		return EPIPE;
	rp = (mach_port_t)(uintptr_t)__atomic_exchange_n(&xo->xo_reply_port,
	    (xpc_port_t)0, __ATOMIC_ACQ_REL);
	lp = (mach_port_t)(uintptr_t)xo->xo_reply_local;
	if (!MACH_PORT_VALID(rp))
		return EPIPE;
	rc = xpc_pipe_send(reply, xo->xo_wire_id, (xpc_port_t)(uintptr_t)lp,
	    (xpc_port_t)(uintptr_t)rp);
	(void)mach_port_deallocate(mach_task_self(), rp);
	return rc != 0 ? EPIPE : 0;
}

/*
 * Mach bootstrap wakeup helper: returns KERN_SUCCESS when no explicit
 * kernel-side waiter port needs a synthetic error reply.
 */
kern_return_t
xpc_call_wakeup(mach_port_t port, int error)
{
	(void)port;
	(void)error;
	return KERN_SUCCESS;
}
