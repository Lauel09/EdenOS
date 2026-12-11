/*
 * A11 diagnostic: localize the arm64 legacy-IPC fd-passing failure
 * (`launchctl load` of a job with Sockets -> `launch_msg(): No such file
 * or directory` while a Sockets-less job loads fine).
 *
 * Built against OUR liblaunch sources plus the MIG user stub of job.defs,
 * so it can inspect what launch_msg() hides: the kern_return_t of
 * vproc_mig_ipc_request and the exact OOL-ports count sent.
 *
 * Each mode runs in its own process (the launch connection is per-process):
 *   fileport   kernel fileport_makeport/makefd round-trip + fd usability
 *   raw-nofd   SubmitJob without Sockets
 *   raw-empty  SubmitJob with an empty Sockets array
 *   raw-fd1    SubmitJob with one bound dgram fd, count n (elements: the
 *              unit ipc_kmsg copies and jobServer consumes; fixed liblaunch)
 *   raw-fd4    same, count n*4 (the old byte-count convention)
 *   raw-fd8    same, count n*8 (the pre-fix liblaunch line)
 *   msg-fd     public launch_msg() with the fd (launchctl's path)
 * Prints LT lines; the d9d11 driver logs them as A11-DIAG.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/fileport.h>

#include <mach/mach.h>
#include <servers/bootstrap.h>

#include "launch.h"
#include "launch_priv.h"
#include "launch_internal.h"
#include "job.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

static int
make_bound_socket(const char *path)
{
	int s = socket(AF_UNIX, SOCK_DGRAM, 0);
	struct sockaddr_un sun;

	if (s == -1) {
		return -1;
	}
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strncpy(sun.sun_path, path, sizeof(sun.sun_path) - 1);
	unlink(path);
	if (bind(s, (struct sockaddr *)&sun, sizeof(sun)) == -1) {
		close(s);
		return -1;
	}
	return s;
}

static launch_data_t
make_submit_msg(const char *label, int fd, int with_sockets)
{
	launch_data_t job = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
	launch_data_t args = launch_data_alloc(LAUNCH_DATA_ARRAY);
	launch_data_t jobs = launch_data_alloc(LAUNCH_DATA_ARRAY);
	launch_data_t msg = launch_data_alloc(LAUNCH_DATA_DICTIONARY);

	launch_data_dict_insert(job, launch_data_new_string(label), LAUNCH_JOBKEY_LABEL);
	launch_data_array_set_index(args, launch_data_new_string("/bin/sleep"), 0);
	launch_data_array_set_index(args, launch_data_new_string("20"), 1);
	launch_data_dict_insert(job, args, LAUNCH_JOBKEY_PROGRAMARGUMENTS);
	if (with_sockets) {
		launch_data_t socks = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
		launch_data_t arr = launch_data_alloc(LAUNCH_DATA_ARRAY);
		if (fd >= 0) {
			launch_data_array_set_index(arr, launch_data_new_fd(fd), 0);
		}
		launch_data_dict_insert(socks, arr, "Probe");
		launch_data_dict_insert(job, socks, LAUNCH_JOBKEY_SOCKETS);
	}
	launch_data_array_set_index(jobs, job, 0);
	launch_data_dict_insert(msg, jobs, LAUNCH_KEY_SUBMITJOB);
	return msg;
}

static int
do_fileport(void)
{
	int s = make_bound_socket("/tmp/a11lt.sock");
	fileport_t port = MACH_PORT_NULL;
	int fd2 = -1;
	int r;

	if (s == -1) {
		printf("LT fileport FAILED socket/bind errno=%d (%s)\n", errno, strerror(errno));
		return 1;
	}
	errno = 0;
	r = fileport_makeport(s, &port);
	printf("LT fileport makeport r=%d errno=%d port=%u\n", r, errno, port);
	if (r != 0) {
		return 1;
	}
	errno = 0;
	fd2 = fileport_makefd(port);
	printf("LT fileport makefd fd=%d errno=%d\n", fd2, errno);
	if (fd2 == -1) {
		return 1;
	}
	/* A bound but unconnected dgram socket cannot send(); "usable" means
	 * the fd refers to the same socket, so check its bound name. */
	struct sockaddr_un sun2;
	socklen_t sun2len = sizeof(sun2);
	memset(&sun2, 0, sizeof(sun2));
	errno = 0;
	r = getsockname(fd2, (struct sockaddr *)&sun2, &sun2len);
	printf("LT fileport usable getsockname=%d errno=%d path=%s\n",
	    r, errno, r == 0 ? sun2.sun_path : "?");
	return (r == 0 && strcmp(sun2.sun_path, "/tmp/a11lt.sock") == 0) ? 0 : 1;
}

static int
do_raw(const char *tag, int fd, int with_sockets, size_t fdcnt_mul, mach_port_t dest)
{
	size_t bufsz = 1024 * 1024;
	vm_offset_t request = 0;
	vm_offset_t reply = 0;
	mach_msg_type_number_t replyCnt = 0;
	mach_port_array_t reply_fds = NULL;
	mach_msg_type_number_t reply_fdsCnt = 0;
	mach_port_array_t req_fds = NULL;
	mach_msg_type_number_t req_fdsCnt = 0;
	int out_fds[8];
	size_t nout = 0;
	size_t sz, i;
	kern_return_t kr;
	int r;

	if (mig_allocate(&request, bufsz), request == 0) {
		printf("LT %s FAILED mig_allocate\n", tag);
		return 1;
	}
	launch_data_t msg = make_submit_msg("org.ravyn.a11lt", fd, with_sockets);
	sz = launch_data_pack(msg, (void *)request, bufsz, out_fds, &nout);
	if (sz == 0) {
		printf("LT %s FAILED launch_data_pack\n", tag);
		return 1;
	}
	if (nout) {
		req_fdsCnt = (mach_msg_type_number_t)(nout * fdcnt_mul);
		mig_allocate((vm_address_t *)&req_fds, req_fdsCnt);
		for (i = 0; i < nout; i++) {
			mach_port_t fp = MACH_PORT_NULL;
			errno = 0;
			r = fileport_makeport(out_fds[i], &fp);
			printf("LT %s fileport[%zu] r=%d errno=%d port=%u\n", tag, i, r, errno, fp);
			req_fds[i] = fp;
		}
	}
	errno = 0;
	kr = vproc_mig_ipc_request(dest ? dest : bootstrap_port, request, (mach_msg_type_number_t)bufsz,
	    req_fds, req_fdsCnt, &reply, &replyCnt, &reply_fds, &reply_fdsCnt, 0);
	printf("LT %s kr=%d errno=%d replyCnt=%u reply_fdsCnt=%u\n",
	    tag, kr, errno, replyCnt, reply_fdsCnt);
	if (kr == KERN_SUCCESS && replyCnt) {
		size_t dataoff = 0, fdoff = 0;
		int in_fds[8];
		size_t nfds = reply_fdsCnt;
		for (i = 0; i < nfds && i < 8; i++) {
			in_fds[i] = fileport_makefd(reply_fds[i]);
		}
		launch_data_t resp = launch_data_unpack((void *)reply, replyCnt, in_fds, nfds, &dataoff, &fdoff);
		if (!resp) {
			printf("LT %s FAILED unpack\n", tag);
			return 1;
		}
		printf("LT %s resp_type=%d", tag, launch_data_get_type(resp));
		if (launch_data_get_type(resp) == LAUNCH_DATA_ERRNO) {
			printf(" resp_errno=%d", launch_data_get_errno(resp));
		}
		printf("\n");
		launch_data_free(resp);
	}
	return kr == KERN_SUCCESS ? 0 : 1;
}

static int
do_msg_fd(void)
{
	int s = make_bound_socket("/tmp/a11lt.sock");
	launch_data_t msg, resp;

	if (s == -1) {
		printf("LT msg-fd FAILED socket/bind errno=%d (%s)\n", errno, strerror(errno));
		return 1;
	}
	msg = make_submit_msg("org.ravyn.a11lt", s, 1);
	errno = 0;
	resp = launch_msg(msg);
	printf("LT msg-fd resp=%p errno=%d (%s)\n", (void *)resp, errno, strerror(errno));
	if (resp) {
		printf("LT msg-fd resp_type=%d", launch_data_get_type(resp));
		if (launch_data_get_type(resp) == LAUNCH_DATA_ERRNO) {
			printf(" resp_errno=%d", launch_data_get_errno(resp));
		}
		printf("\n");
		launch_data_free(resp);
	}
	launch_data_free(msg);
	return resp ? 0 : 1;
}

int
main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "fileport";

	printf("LT mode=%s bootstrap_port=0x%x\n", mode, bootstrap_port);
	setvbuf(stdout, NULL, _IONBF, 0);
	/* A failed reply path can block MIG forever; the shell still runs its
	 * `echo A11-LT-RC-$?` terminator after the alarm kills us. */
	alarm(30);
	if (strcmp(mode, "fileport") == 0) {
		return do_fileport();
	} else if (strcmp(mode, "raw-nofd") == 0) {
		return do_raw(mode, -1, 0, sizeof(mach_port_t), 0);
	} else if (strcmp(mode, "raw-empty") == 0) {
		return do_raw(mode, -1, 1, sizeof(mach_port_t), 0);
	} else if (strcmp(mode, "raw-fd1") == 0) {
		return do_raw(mode, make_bound_socket("/tmp/a11lt.sock"), 1, 1, 0);
	} else if (strcmp(mode, "raw-fd8") == 0) {
		return do_raw(mode, make_bound_socket("/tmp/a11lt.sock"), 1, 8, 0);
	} else if (strcmp(mode, "raw-fd4") == 0) {
		return do_raw(mode, make_bound_socket("/tmp/a11lt.sock"), 1, sizeof(mach_port_t), 0);
	} else if (strcmp(mode, "msg-fd") == 0) {
		return do_msg_fd();
	}
	printf("LT unknown mode\n");
	return 2;
}
