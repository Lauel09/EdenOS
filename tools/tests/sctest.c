/*
 * A11 fd-passing probe, run in the guest.  The D10 daemon plists carry a
 * Sockets key, so launchctl passes bound socket fds to launchd with
 * SCM_RIGHTS; in the arm64 guest that load prints `launch_msg(): No such
 * file or directory` while the same plist without Sockets loads.  This
 * pins the kernel primitive: send/recv one fd over a socketpair and over
 * a connected listening socket (the shape launchd's socket has), and
 * check the received fd is a usable socket.  Arch-neutral; prints SCT-OK
 * only when both transfers succeed.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>

static int
send_fd(int sock, int fd)
{
	char byte = 'F';
	struct iovec iov = { &byte, 1 };
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct msghdr mh;
	struct cmsghdr *cm;

	memset(&mh, 0, sizeof(mh));
	memset(cbuf, 0, sizeof(cbuf));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);

	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	memcpy(CMSG_DATA(cm), &fd, sizeof(int));

	return sendmsg(sock, &mh, 0);
}

static int
recv_fd(int sock)
{
	char byte;
	struct iovec iov = { &byte, 1 };
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct msghdr mh;
	struct cmsghdr *cm;
	int fd = -1;

	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	if (recvmsg(sock, &mh, 0) <= 0)
		return -1;
	cm = CMSG_FIRSTHDR(&mh);
	if (cm != NULL && cm->cmsg_level == SOL_SOCKET &&
	    cm->cmsg_type == SCM_RIGHTS)
		memcpy(&fd, CMSG_DATA(cm), sizeof(int));
	return fd;
}

static int
useful(int fd)
{
	struct stat sb;

	return fd >= 0 && fstat(fd, &sb) == 0 && S_ISSOCK(sb.st_mode);
}

static int
test_socketpair(void)
{
	struct sockaddr_un sun;
	int sv[2], dg, got, sent, s_errno, ok;

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strcpy(sun.sun_path, "/tmp/sct1.sock");
	unlink(sun.sun_path);

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
		printf("SCT t1 socketpair_errno=%d\n", errno);
		return 0;
	}
	dg = socket(AF_UNIX, SOCK_DGRAM, 0);
	if (dg < 0 || bind(dg, (struct sockaddr *)&sun, sizeof(sun)) != 0) {
		printf("SCT t1 socket_bind_errno=%d\n", errno);
		return 0;
	}

	errno = 0;
	sent = send_fd(sv[0], dg);
	s_errno = errno;
	got = recv_fd(sv[1]);
	ok = sent == 1 && useful(got);
	printf("SCT t1 send=%d send_errno=%d recv_fd=%d usable=%d\n",
	    sent, s_errno, got, useful(got));

	close(got);
	close(dg);
	close(sv[0]);
	close(sv[1]);
	return ok;
}

static int
test_listener(void)
{
	struct sockaddr_un sun;
	int lfd, cfd, dg, got, s_errno, ok, st;
	pid_t pid;

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strcpy(sun.sun_path, "/tmp/sct2.srv");
	unlink(sun.sun_path);

	lfd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (lfd < 0 || bind(lfd, (struct sockaddr *)&sun, sizeof(sun)) != 0 ||
	    listen(lfd, 1) != 0) {
		printf("SCT t2 listen_errno=%d\n", errno);
		return 0;
	}

	pid = fork();
	if (pid == 0) {
		int c = socket(AF_UNIX, SOCK_STREAM, 0);

		if (c < 0 ||
		    connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0)
			_exit(1);
		memset(&sun, 0, sizeof(sun));
		sun.sun_family = AF_UNIX;
		strcpy(sun.sun_path, "/tmp/sct2.sock");
		unlink(sun.sun_path);
		dg = socket(AF_UNIX, SOCK_DGRAM, 0);
		if (dg < 0 ||
		    bind(dg, (struct sockaddr *)&sun, sizeof(sun)) != 0)
			_exit(2);
		if (send_fd(c, dg) != 1)
			_exit(3);
		_exit(0);
	}

	cfd = accept(lfd, NULL, NULL);
	if (cfd < 0) {
		printf("SCT t2 accept_errno=%d\n", errno);
		waitpid(pid, NULL, 0);
		return 0;
	}
	errno = 0;
	got = recv_fd(cfd);
	s_errno = errno;
	ok = useful(got);
	printf("SCT t2 recv_fd=%d usable=%d recv_errno=%d child=%d\n",
	    got, ok, s_errno, (waitpid(pid, &st, 0) == pid) ? WEXITSTATUS(st) : -1);

	close(got);
	close(cfd);
	close(lfd);
	return ok;
}

int
main(void)
{
	int ok1 = test_socketpair();
	int ok2 = test_listener();

	printf(ok1 && ok2 ? "SCT-OK\n" : "SCT-FAIL\n");
	return ok1 && ok2 ? 0 : 1;
}
