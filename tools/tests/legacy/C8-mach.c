/*
 * C8-mach.c - Mach IPC differential probe (CANON Phase 1, C8).
 *
 * Built once with the host SDK and run unmodified on the macOS host and in
 * the ravynOS guest. Every check prints one deterministic C8 line: port
 * names, addresses, pids and durations are reduced to booleans or to values
 * the kernel itself defines, so the two outputs can be compared per line.
 * All receives carry a timeout; a watchdog aborts a hung probe.
 */
#include <mach/host_info.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/mach_types.h>
#include <mach/message.h>
#include <mach/notify.h>
#include <mach/port.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <mach/task_special_ports.h>
#include <mach/thread_act.h>
#include <mach/vm_map.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

struct inline_msg {
	mach_msg_header_t h;
	mach_msg_body_t b;
	uint64_t x;
};

struct ool_msg {
	mach_msg_header_t h;
	mach_msg_body_t b;
	mach_msg_ool_descriptor_t d;
};

struct port_msg {
	mach_msg_header_t h;
	mach_msg_body_t b;
	mach_msg_port_descriptor_t d;
};

struct big_msg {
	mach_msg_header_t h;
	mach_msg_body_t b;
	char data[1000];
};

/* Receive buffers must leave room for the kernel trailer. */
static union rcv_union {
	struct inline_msg in;
	struct ool_msg ool;
	struct port_msg port;
	struct big_msg big;
	char raw[4096];
} rbuf;

static void
on_alarm(int sig)
{
	static const char msg[] = "C8 WATCHDOG-EXPIRED\n";

	(void)sig;
	write(1, msg, sizeof(msg) - 1);
	_exit(99);
}

static kern_return_t
recv_msg(mach_port_t port, void *buf, mach_msg_size_t size,
    mach_msg_option_t opts, mach_msg_timeout_t timeout)
{
	mach_msg_header_t *h = buf;

	memset(buf, 0, size);
	h->msgh_local_port = port;
	return mach_msg(h, MACH_RCV_MSG | opts, 0, size, port, timeout,
	    MACH_PORT_NULL);
}

static kern_return_t
send_inline(mach_port_t dest, mach_msg_id_t id, uint64_t x,
    mach_msg_option_t opts, mach_msg_timeout_t timeout)
{
	struct inline_msg m;

	memset(&m, 0, sizeof(m));
	m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	m.h.msgh_size = sizeof(m);
	m.h.msgh_remote_port = dest;
	m.h.msgh_id = id;
	m.b.msgh_descriptor_count = 0;
	m.x = x;
	return mach_msg(&m.h, MACH_SEND_MSG | opts, sizeof(m), 0,
	    MACH_PORT_NULL, timeout, MACH_PORT_NULL);
}

static unsigned long long
fnv1a(const void *p, size_t n)
{
	const unsigned char *c = p;
	unsigned long long h = 0xcbf29ce484222325ull;

	for (size_t i = 0; i < n; i++) {
		h ^= c[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

static mach_port_t
new_recv_send(void)
{
	mach_port_t p = MACH_PORT_NULL;

	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &p) != KERN_SUCCESS)
		return MACH_PORT_NULL;
	(void)mach_port_insert_right(mach_task_self(), p, p,
	    MACH_MSG_TYPE_MAKE_SEND);
	return p;
}

static void
section_ports(void)
{
	mach_port_t rp = MACH_PORT_NULL;
	kern_return_t kr;
	uint32_t refs = 0;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	printf("C8 port_alloc_recv kr=%d valid=%d\n", (int)kr,
	    rp != MACH_PORT_NULL);
	kr = mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_MAKE_SEND);
	printf("C8 port_make_send kr=%d\n", (int)kr);

	kr = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	printf("C8 port_refs_send kr=%d refs=%u\n", (int)kr, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, 1);
	(void)mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
	    &refs);
	printf("C8 port_mod_send_plus kr=%d refs=%u\n", (int)kr, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -1);
	(void)mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
	    &refs);
	printf("C8 port_mod_send_minus kr=%d refs=%u\n", (int)kr, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -1);
	(void)mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
	    &refs);
	printf("C8 port_mod_send_zero kr=%d refs=%u\n", (int)kr, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -1);
	printf("C8 port_mod_send_underflow kr=%d\n", (int)kr);
	kr = mach_port_deallocate(mach_task_self(), rp);
	printf("C8 port_dealloc_nosend kr=%d\n", (int)kr);
	kr = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE,
	    &refs);
	printf("C8 port_refs_recv kr=%d refs=%u\n", (int)kr, refs);
	kr = mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_MAKE_SEND);
	printf("C8 port_make_send_again kr=%d\n", (int)kr);

	/* port set: a receive port member, receive from the set */
	mach_port_t ps = MACH_PORT_NULL;
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &ps);
	printf("C8 portset_alloc kr=%d valid=%d\n", (int)kr, ps != MACH_PORT_NULL);
	kr = mach_port_move_member(mach_task_self(), rp, ps);
	printf("C8 portset_move_in kr=%d\n", (int)kr);
	{
		struct inline_msg *r = &rbuf.in;
		kern_return_t s = send_inline(rp, 0x31, 0xaa, 0,
		    MACH_MSG_TIMEOUT_NONE);
		kern_return_t g = recv_msg(ps, r, sizeof(rbuf), MACH_RCV_TIMEOUT,
		    500);
		printf("C8 portset_roundtrip send=%d recv=%d id_ok=%d data_ok=%d "
		    "local_ok=%d\n", (int)s, (int)g, r->h.msgh_id == 0x31,
		    r->x == 0xaa, r->h.msgh_local_port == rp);
	}
	kr = mach_port_move_member(mach_task_self(), rp, MACH_PORT_NULL);
	printf("C8 portset_move_out kr=%d\n", (int)kr);

	/* inline message roundtrip on the plain receive port */
	{
		struct inline_msg *r = &rbuf.in;
		kern_return_t s = send_inline(rp, 0x1234, 0x1122334455667788ull,
		    0, MACH_MSG_TIMEOUT_NONE);
		kern_return_t g = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT,
		    500);
		printf("C8 inline_roundtrip send=%d recv=%d id_ok=%d data_ok=%d\n",
		    (int)s, (int)g, r->h.msgh_id == 0x1234,
		    r->x == 0x1122334455667788ull);
	}

	/* receive timeout on an empty port */
	{
		struct inline_msg *r = &rbuf.in;
		kern_return_t g = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT,
		    50);
		printf("C8 recv_timeout kr=%d\n", (int)g);
	}

	/* send timeout with a full queue (qlimit forced to 1) */
	{
		mach_port_limits_t lim = { .mpl_qlimit = 1 };
		struct inline_msg *r = &rbuf.in;
		kern_return_t a = mach_port_set_attributes(mach_task_self(), rp,
		    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim,
		    MACH_PORT_LIMITS_INFO_COUNT);
		kern_return_t s1 = send_inline(rp, 1, 1, 0, MACH_MSG_TIMEOUT_NONE);
		kern_return_t s2 = send_inline(rp, 2, 2, MACH_SEND_TIMEOUT, 50);
		kern_return_t g = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT,
		    200);
		printf("C8 send_full qlimit=%d first=%d second=%d drain=%d\n",
		    (int)a, (int)s1, (int)s2, (int)g);
		lim.mpl_qlimit = MACH_PORT_QLIMIT_DEFAULT;
		(void)mach_port_set_attributes(mach_task_self(), rp,
		    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim,
		    MACH_PORT_LIMITS_INFO_COUNT);
	}

	/* error codes: dead name destination, bogus name, short header */
	{
		mach_port_t dead = MACH_PORT_NULL;
		kern_return_t a = mach_port_allocate(mach_task_self(),
		    MACH_PORT_RIGHT_RECEIVE, &dead);
		kern_return_t i = mach_port_insert_right(mach_task_self(), dead,
		    dead, MACH_MSG_TYPE_MAKE_SEND);
		kern_return_t d = mach_port_mod_refs(mach_task_self(), dead,
		    MACH_PORT_RIGHT_RECEIVE, -1);
		kern_return_t s = send_inline(dead, 9, 9, 0,
		    MACH_MSG_TIMEOUT_NONE);
		kern_return_t g = recv_msg((mach_port_t)0xdead0001, &rbuf,
		    sizeof(rbuf), MACH_RCV_TIMEOUT, 50);
		mach_msg_header_t h;
		memset(&h, 0, sizeof(h));
		h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		h.msgh_size = 4;
		h.msgh_remote_port = rp;
		kern_return_t tiny = mach_msg(&h, MACH_SEND_MSG, 4, 0,
		    MACH_PORT_NULL, 0, MACH_PORT_NULL);
		printf("C8 errors dead_setup=%d/%d/%d send_dead=%d recv_bad=%d "
		    "send_tiny=%d\n", (int)a, (int)i, (int)d, (int)s, (int)g,
		    (int)tiny);
	}

	/* audit trailer */
	{
		struct inline_msg *r = &rbuf.in;
		kern_return_t s = send_inline(rp, 0x41, 0xbb, 0,
		    MACH_MSG_TIMEOUT_NONE);
		mach_msg_option_t opts = MACH_RCV_TRAILER_TYPE(
		    MACH_MSG_TRAILER_FORMAT_0) | MACH_RCV_TRAILER_ELEMENTS(
		    MACH_RCV_TRAILER_AUDIT);
		kern_return_t g = recv_msg(rp, r, sizeof(rbuf), opts |
		    MACH_RCV_TIMEOUT, 500);
		mach_msg_audit_trailer_t *tr =
		    (mach_msg_audit_trailer_t *)((char *)r +
		    round_msg(r->h.msgh_size));
		printf("C8 audit_trailer send=%d recv=%d type_ok=%d pid_ok=%d "
		    "uid_ok=%d\n", (int)s, (int)g,
		    tr->msgh_trailer_type == MACH_MSG_TRAILER_FORMAT_0,
		    tr->msgh_audit.val[5] == (unsigned)getpid(),
		    tr->msgh_sender.val[0] == (unsigned)getuid());
	}

	mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_mod_refs(mach_task_self(), ps, MACH_PORT_RIGHT_PORT_SET, -1);
}

static void
section_ool(void)
{
	mach_port_t rp = new_recv_send();
	static unsigned char data[4096];

	for (size_t i = 0; i < sizeof(data); i++)
		data[i] = (unsigned char)((i * 7) & 0xff);
	unsigned long long want = fnv1a(data, sizeof(data));

	struct ool_msg m;
	memset(&m, 0, sizeof(m));
	m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	m.h.msgh_size = sizeof(m);
	m.h.msgh_remote_port = rp;
	m.h.msgh_id = 0x2001;
	m.b.msgh_descriptor_count = 1;
	m.d.address = data;
	m.d.size = sizeof(data);
	m.d.deallocate = FALSE;
	m.d.copy = MACH_MSG_VIRTUAL_COPY;
	m.d.type = MACH_MSG_OOL_DESCRIPTOR;
	kern_return_t s = mach_msg(&m.h, MACH_SEND_MSG, sizeof(m), 0,
	    MACH_PORT_NULL, 0, MACH_PORT_NULL);

	struct ool_msg *r = &rbuf.ool;
	kern_return_t g = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT, 500);
	unsigned long long got = r->d.address != NULL ?
	    fnv1a(r->d.address, r->d.size) : 0;
	printf("C8 ool send=%d recv=%d size_ok=%d hash_ok=%d\n", (int)s,
	    (int)g, r->d.size == sizeof(data), got == want);
	if (r->d.address != NULL)
		vm_deallocate(mach_task_self(), (vm_address_t)r->d.address,
		    r->d.size);

	/* inline message larger than the receive buffer: MACH_RCV_TOO_LARGE */
	{
		struct big_msg bm;
		memset(&bm, 0, sizeof(bm));
		bm.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		bm.h.msgh_size = sizeof(bm);
		bm.h.msgh_remote_port = rp;
		bm.h.msgh_id = 0x2002;
		memset(bm.data, 0x5a, sizeof(bm.data));
		kern_return_t bs = mach_msg(&bm.h, MACH_SEND_MSG, sizeof(bm), 0,
		    MACH_PORT_NULL, 0, MACH_PORT_NULL);
		struct big_msg *br = &rbuf.big;
		kern_return_t small = recv_msg(rp, br, 64,
		    MACH_RCV_LARGE | MACH_RCV_TIMEOUT, 500);
		mach_msg_size_t needed = br->h.msgh_size;
		kern_return_t full = recv_msg(rp, br, sizeof(rbuf),
		    MACH_RCV_TIMEOUT, 500);
		printf("C8 ool_toolarge send=%d small=%d needed_ok=%d full=%d "
		    "data_ok=%d\n", (int)bs, (int)small,
		    needed == sizeof(bm), (int)full, br->data[999] == 0x5a);
	}

	mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
section_portdesc(void)
{
	mach_port_t rp = new_recv_send();
	mach_port_t pr = new_recv_send();

	struct port_msg m;
	memset(&m, 0, sizeof(m));
	m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	m.h.msgh_size = sizeof(m);
	m.h.msgh_remote_port = rp;
	m.h.msgh_id = 0x3001;
	m.b.msgh_descriptor_count = 1;
	m.d.name = pr;
	m.d.disposition = MACH_MSG_TYPE_COPY_SEND;
	m.d.type = MACH_MSG_PORT_DESCRIPTOR;
	kern_return_t s = mach_msg(&m.h, MACH_SEND_MSG, sizeof(m), 0,
	    MACH_PORT_NULL, 0, MACH_PORT_NULL);

	struct port_msg *r = &rbuf.port;
	kern_return_t g = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT, 500);
	mach_port_t got = r->d.name;
	int type_ok = r->d.type == MACH_MSG_PORT_DESCRIPTOR;
	int disp_ok = r->d.disposition == MACH_MSG_TYPE_MOVE_SEND;
	/* the received send right must address pr */
	kern_return_t is = send_inline(got, 0x3002, 0xcc, 0,
	    MACH_MSG_TIMEOUT_NONE);
	kern_return_t ig = recv_msg(pr, &rbuf.in, sizeof(rbuf),
	    MACH_RCV_TIMEOUT, 500);
	printf("C8 portdesc send=%d recv=%d type_ok=%d disp_ok=%d used=%d/%d "
	    "id_ok=%d\n", (int)s, (int)g, type_ok, disp_ok, (int)is, (int)ig,
	    rbuf.in.h.msgh_id == 0x3002);
	if (got != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), got);

	/* transfer a receive right through a message descriptor */
	mach_port_t rr = new_recv_send();
	kern_return_t qs = send_inline(rr, 0x3003, 0xdd, 0,
	    MACH_MSG_TIMEOUT_NONE);
	memset(&m, 0, sizeof(m));
	m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	m.h.msgh_size = sizeof(m);
	m.h.msgh_remote_port = rp;
	m.h.msgh_id = 0x3004;
	m.b.msgh_descriptor_count = 1;
	m.d.name = rr;
	m.d.disposition = MACH_MSG_TYPE_MOVE_RECEIVE;
	m.d.type = MACH_MSG_PORT_DESCRIPTOR;
	kern_return_t ms = mach_msg(&m.h, MACH_SEND_MSG, sizeof(m), 0,
	    MACH_PORT_NULL, 0, MACH_PORT_NULL);
	kern_return_t mg = recv_msg(rp, r, sizeof(rbuf), MACH_RCV_TIMEOUT, 500);
	mach_port_t newrr = r->d.name;
	kern_return_t qg = newrr != MACH_PORT_NULL ?
	    recv_msg(newrr, &rbuf.in, sizeof(rbuf), MACH_RCV_TIMEOUT, 500) :
	    KERN_INVALID_NAME;
	printf("C8 recvtransfer queued=%d send=%d recv=%d disp_recv=%d "
	    "got_valid=%d recv_queued=%d id_ok=%d\n", (int)qs, (int)ms,
	    (int)mg, r->d.disposition, newrr != MACH_PORT_NULL, (int)qg,
	    rbuf.in.h.msgh_id == 0x3003);

	mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_mod_refs(mach_task_self(), pr, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
section_notify(void)
{
	mach_port_t np = MACH_PORT_NULL, tp = MACH_PORT_NULL, prev = MACH_PORT_NULL;

	/* no-senders notification */
	np = new_recv_send();
	tp = new_recv_send();
	kern_return_t rq = mach_port_request_notification(mach_task_self(), tp,
	    MACH_NOTIFY_NO_SENDERS, 0, np, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	kern_return_t rel = mach_port_mod_refs(mach_task_self(), tp,
	    MACH_PORT_RIGHT_SEND, -1);
	mach_no_senders_notification_t ns;
	kern_return_t ng = recv_msg(np, &ns, sizeof(ns), MACH_RCV_TIMEOUT, 500);
	printf("C8 nosenders request=%d release=%d recv=%d id_ok=%d "
	    "mscount_ok=%d\n", (int)rq, (int)rel, (int)ng,
	    ng == KERN_SUCCESS &&
	    ns.not_header.msgh_id == MACH_NOTIFY_NO_SENDERS,
	    ns.not_count >= 1);
	mach_port_mod_refs(mach_task_self(), tp, MACH_PORT_RIGHT_RECEIVE, -1);

	/* dead-name notification: destroying the receive right makes the
	 * send right a dead name; sync=0 delivers the notification at once
	 * with the dead name in the message. */
	mach_port_t np2 = new_recv_send(), dp = new_recv_send();
	mach_port_t prev2 = MACH_PORT_NULL;
	kern_return_t rq2 = mach_port_request_notification(mach_task_self(), dp,
	    MACH_NOTIFY_DEAD_NAME, 0, np2, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev2);
	kern_return_t killrecv = mach_port_mod_refs(mach_task_self(), dp,
	    MACH_PORT_RIGHT_RECEIVE, -1);
	mach_dead_name_notification_t dn;
	memset(&dn, 0, sizeof(dn));
	kern_return_t dg = recv_msg(np2, &dn, sizeof(dn), MACH_RCV_TIMEOUT, 500);
	printf("C8 deadname request=%d kill_recv=%d recv=%d id_ok=%d "
	    "name_valid=%d\n", (int)rq2, (int)killrecv, (int)dg,
	    dg == KERN_SUCCESS &&
	    dn.not_header.msgh_id == MACH_NOTIFY_DEAD_NAME,
	    dn.not_port != MACH_PORT_NULL);
	if (dn.not_port != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), dn.not_port);

	mach_port_mod_refs(mach_task_self(), np, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_mod_refs(mach_task_self(), np2, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
section_special(void)
{
	mach_port_t p = MACH_PORT_NULL;
	kern_return_t kr;

	kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &p);
	printf("C8 special_bootstrap kr=%d valid=%d same=%d\n", (int)kr,
	    p != MACH_PORT_NULL, p == bootstrap_port);
	p = MACH_PORT_NULL;
	kr = task_get_special_port(mach_task_self(), TASK_HOST_PORT, &p);
	host_basic_info_data_t hbi;
	mach_msg_type_number_t cnt = HOST_BASIC_INFO_COUNT;
	kern_return_t hi = kr == KERN_SUCCESS ?
	    host_info(p, HOST_BASIC_INFO, (host_info_t)&hbi, &cnt) : kr;
	printf("C8 special_host kr=%d valid=%d info=%d pagesize_ok=%d "
	    "cpu_ok=%d\n", (int)kr, p != MACH_PORT_NULL, (int)hi,
	    vm_page_size == (vm_size_t)getpagesize(),
	    hi == KERN_SUCCESS && hbi.cpu_type == CPU_TYPE_ARM64);
	p = MACH_PORT_NULL;
	kr = task_get_special_port(mach_task_self(), TASK_NAME_PORT, &p);
	printf("C8 special_name kr=%d valid=%d\n", (int)kr,
	    p != MACH_PORT_NULL);
	if (p != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), p);

	mach_port_t t1 = mach_task_self();
	mach_port_t t2 = mach_task_self();
	mach_port_t th = mach_thread_self();
	thread_basic_info_data_t tbi;
	mach_msg_type_number_t tcnt = THREAD_BASIC_INFO_COUNT;
	kern_return_t ti = thread_info(th, THREAD_BASIC_INFO,
	    (thread_info_t)&tbi, &tcnt);
	printf("C8 special_task self_stable=%d thread_valid=%d thread_info=%d "
	    "run_state_ok=%d\n", t1 == t2 && t1 != MACH_PORT_NULL,
	    th != MACH_PORT_NULL, (int)ti,
	    ti == KERN_SUCCESS && tbi.run_state == TH_STATE_RUNNING);
	mach_port_deallocate(mach_task_self(), th);
}

static void
section_sem(void)
{
	semaphore_t sem = MACH_PORT_NULL;
	kern_return_t kr = semaphore_create(mach_task_self(), &sem,
	    SYNC_POLICY_FIFO, 0);
	printf("C8 sem_create kr=%d valid=%d\n", (int)kr, sem != MACH_PORT_NULL);
	mach_timespec_t ts = { .tv_sec = 0, .tv_nsec = 100 * 1000 * 1000 };
	mach_timebase_info_data_t tb;
	mach_timebase_info(&tb);
	uint64_t t0 = mach_absolute_time();
	kern_return_t tw = semaphore_timedwait(sem, ts);
	uint64_t t1 = mach_absolute_time();
	uint64_t ns = (t1 - t0) * tb.numer / tb.denom;
	kern_return_t sig = semaphore_signal(sem);
	kern_return_t w = semaphore_wait(sem);
	printf("C8 sem timedwait=%d elapsed_ge_50ms=%d signal=%d wait=%d\n",
	    (int)tw, ns >= 50ull * 1000 * 1000, (int)sig, (int)w);
	kern_return_t d = semaphore_destroy(mach_task_self(), sem);
	printf("C8 sem_destroy kr=%d\n", (int)d);
}

static void
section_time(void)
{
	mach_timebase_info_data_t tb = { 0, 0 };
	kern_return_t kr = mach_timebase_info(&tb);

	uint64_t a = mach_absolute_time();
	struct timespec m0;
	clock_gettime(CLOCK_MONOTONIC, &m0);
	volatile uint64_t spin = 0;
	for (uint64_t i = 0; i < 4000000; i++)
		spin += i;
	uint64_t b = mach_absolute_time();
	struct timespec m1;
	clock_gettime(CLOCK_MONOTONIC, &m1);
	uint64_t c = mach_continuous_time();
	uint64_t mach_ns = (b - a) * tb.numer / tb.denom;
	uint64_t mono_ns = ((uint64_t)m1.tv_sec - (uint64_t)m0.tv_sec) *
	    1000000000ull + (uint64_t)m1.tv_nsec - (uint64_t)m0.tv_nsec;
	int agree = mach_ns > 0 && mono_ns > 0 &&
	    mach_ns <= mono_ns * 2 && mono_ns <= mach_ns * 2;
	printf("C8 time timebase_kr=%d numer=%u denom=%u mono=%d cont_ge_abs=%d "
	    "delta_agree=%d\n", (int)kr, tb.numer, tb.denom, b >= a, c >= a,
	    agree);
}

static void
section_bootstrap(void)
{
	char name[BOOTSTRAP_MAX_NAME_LEN];
	char missing[BOOTSTRAP_MAX_NAME_LEN];
	mach_port_t svc = MACH_PORT_NULL, dup = MACH_PORT_NULL;
	mach_port_t cli = MACH_PORT_NULL, nope = MACH_PORT_NULL;

	snprintf(name, sizeof(name), "com.eden.c8.probe.%d", (int)getpid());
	snprintf(missing, sizeof(missing), "com.eden.c8.missing.%d",
	    (int)getpid());
	kern_return_t ci = bootstrap_check_in(bootstrap_port, name, &svc);
	kern_return_t ci2 = bootstrap_check_in(bootstrap_port, name, &dup);
	kern_return_t lu = bootstrap_look_up(bootstrap_port, name, &cli);
	kern_return_t lu2 = bootstrap_look_up(bootstrap_port, missing, &nope);
	printf("C8 boot checkin=%d checkin_dup=%d lookup=%d lookup_missing=%d\n",
	    (int)ci, (int)ci2, (int)lu, (int)lu2);
	if (cli != MACH_PORT_NULL && svc != MACH_PORT_NULL) {
		struct inline_msg *r = &rbuf.in;
		kern_return_t s = send_inline(cli, 0x4001, 0xee, 0,
		    MACH_MSG_TIMEOUT_NONE);
		kern_return_t g = recv_msg(svc, r, sizeof(rbuf), MACH_RCV_TIMEOUT,
		    500);
		printf("C8 boot_roundtrip send=%d recv=%d id_ok=%d\n", (int)s,
		    (int)g, r->h.msgh_id == 0x4001);
	}
	if (cli != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), cli);
	if (dup != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), dup);
	if (svc != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), svc);
}

static void
section_uname(void)
{
	struct utsname u;
	int rc = uname(&u);
	char rel[256] = "-";
	size_t len = sizeof(rel);
	int src = sysctlbyname("kern.osrelease", rel, &len, NULL, 0);
	char prod[256] = "";
	size_t plen = sizeof(prod);
	(void)sysctlbyname("kern.osproductversion", prod, &plen, NULL, 0);
	int major = rc == 0 ? atoi(u.release) : 0;
	printf("C8 uname rc=%d sysname=%s machine=%s release=%s\n", rc,
	    u.sysname, u.machine, u.release);
	printf("C8 uname osrelease_sysctl=%d value=%s osproductversion=%s "
	    "darwin_major=%d modern_gate=%d\n", src, rel, prod, major,
	    major >= 23);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, on_alarm);
	alarm(20);
	printf("C8 probe=begin\n");
	section_ports();
	section_ool();
	section_portdesc();
	section_notify();
	section_special();
	section_sem();
	section_time();
	section_bootstrap();
	section_uname();
	printf("C8 probe=end\n");
	return 0;
}
