/*
 * C8-launchd.c - on-demand MachServices differential helper (CANON Phase 1).
 *
 * Built once with the host SDK and run unmodified on the macOS host and in
 * the guest. "server" checks a Mach service in through launchd bootstrap
 * and receives one message; "client" looks the service up (which must make
 * launchd start the server on demand) and sends it one message.
 */
#include <mach/mach.h>
#include <mach/message.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <string.h>

struct req_msg {
	mach_msg_header_t h;
	mach_msg_body_t b;
	uint64_t x;
};

int
main(int argc, char **argv)
{
	const char *mode, *service;
	mach_port_t p = MACH_PORT_NULL;
	struct req_msg m;
	kern_return_t kr;

	if (argc < 3)
		return 2;
	mode = argv[1];
	service = argv[2];

	if (strcmp(mode, "server") == 0) {
		struct {
			struct req_msg m;
			char pad[128];
		} r;

		kr = bootstrap_check_in(bootstrap_port, (char *)service, &p);
		printf("C8LD-SERVER checkin=%d valid=%d\n", (int)kr,
		    p != MACH_PORT_NULL);
		if (kr != 0)
			return 1;
		memset(&r, 0, sizeof(r));
		r.m.h.msgh_size = sizeof(r);
		kr = mach_msg(&r.m.h, MACH_RCV_MSG, 0, sizeof(r), p,
		    MACH_RCV_TIMEOUT, 5000);
		printf("C8LD-SERVER recv=%d id=%d x_ok=%d\n", (int)kr,
		    (int)r.m.h.msgh_id, r.m.x == 0x77);
		return kr == 0 ? 0 : 1;
	}

	if (strcmp(mode, "client") == 0) {
		kr = bootstrap_look_up(bootstrap_port, (char *)service, &p);
		printf("C8LD-CLIENT lookup=%d valid=%d\n", (int)kr,
		    p != MACH_PORT_NULL);
		if (kr != 0)
			return 1;
		memset(&m, 0, sizeof(m));
		m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		m.h.msgh_size = sizeof(m);
		m.h.msgh_remote_port = p;
		m.h.msgh_id = 0x5001;
		m.x = 0x77;
		kr = mach_msg(&m.h, MACH_SEND_MSG, sizeof(m), 0, MACH_PORT_NULL,
		    0, MACH_PORT_NULL);
		printf("C8LD-CLIENT send=%d\n", (int)kr);
		mach_port_deallocate(mach_task_self(), p);
		return kr == 0 ? 0 : 1;
	}

	return 2;
}
