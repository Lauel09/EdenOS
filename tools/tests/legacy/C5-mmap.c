/*
 * C5-mmap.c - CANON Phase 1 host/guest differential probe for mmap:
 * anonymous/file mappings, MAP_FIXED, mprotect/madvise/mincore/msync,
 * munmap and bad-argument errno values. Fixed output only. <2s.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int
main(void)
{
	long ps;
	char *a, *f1, *f2, *f3, *fixed;
	int fd, rc, err;
	char path[] = "/tmp/c5mmap.XXXXXX";
	char filebuf[8];
	unsigned char vec[16];

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5MMAP-BEGIN\n");
	ps = sysconf(_SC_PAGESIZE);

	a = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	printf("C5MMAP anon ok=%d\n", a != MAP_FAILED);
	a[0] = 'A';
	printf("C5MMAP anon-rw value=%c\n", a[0]);
	rc = munmap(a, (size_t)ps);
	printf("C5MMAP anon-munmap rc=%d\n", rc);

	errno = 0;
	a = mmap(NULL, 0, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	printf("C5MMAP len0 failed=%d errno=%d einval=%d\n", a == MAP_FAILED,
	    errno, errno == EINVAL);
	errno = 0;
	a = mmap(NULL, (size_t)ps, PROT_READ, MAP_PRIVATE, -1, 0);
	printf("C5MMAP badfd failed=%d errno=%d ebadf=%d\n", a == MAP_FAILED,
	    errno, errno == EBADF);
	errno = 0;
	a = mmap(NULL, (size_t)ps, PROT_READ, MAP_SHARED | MAP_ANON, -1, 0);
	printf("C5MMAP shared-anon ok=%d errno=%d\n", a != MAP_FAILED, errno);
	if (a != MAP_FAILED)
		munmap(a, (size_t)ps);

	fd = mkstemp(path);
	printf("C5MMAP tmpfile fd_ok=%d\n", fd >= 0);
	if (fd < 0)
		goto mmap_file_done;
	ftruncate(fd, ps * 2);
	write(fd, "hello", 5);
	f1 = mmap(NULL, (size_t)ps, PROT_READ, MAP_SHARED, fd, 0);
	printf("C5MMAP file-ro ok=%d match=%d\n", f1 != MAP_FAILED,
	    f1 != MAP_FAILED && memcmp(f1, "hello", 5) == 0);
	f2 = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	f2[0] = 'Z';
	pread(fd, filebuf, 1, 0);
	printf("C5MMAP private-no-writeback file0=%c\n", filebuf[0]);
	f3 = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	f3[1] = 'Y';
	rc = msync(f3, (size_t)ps, MS_SYNC);
	pread(fd, filebuf, 1, 1);
	printf("C5MMAP shared-writeback msync=%d file1=%c\n", rc, filebuf[0]);
	rc = mprotect(f3, (size_t)ps, PROT_READ);
	printf("C5MMAP mprotect-ro rc=%d\n", rc);
	errno = 0;
	rc = mprotect(f3 + 1, (size_t)ps, PROT_READ);
	printf("C5MMAP mprotect-unaligned rc=%d errno=%d einval=%d\n", rc,
	    errno, errno == EINVAL);
	rc = madvise(f1, (size_t)ps, MADV_DONTNEED);
	printf("C5MMAP madvise rc=%d\n", rc);
	memset(vec, 0, sizeof(vec));
	rc = mincore(f1, (size_t)ps, (char *)vec);
	printf("C5MMAP mincore rc=%d resident=%d\n", rc, (vec[0] & 1) != 0);
	errno = 0;
	rc = mmap(NULL, (size_t)ps, PROT_READ, MAP_SHARED, fd, 1)
	    == MAP_FAILED ? -1 : 0;
	printf("C5MMAP offset-unaligned rc=%d errno=%d einval=%d\n", rc,
	    errno, errno == EINVAL);
	munmap(f1, (size_t)ps);
	munmap(f2, (size_t)ps);
	munmap(f3, (size_t)ps);
	close(fd);
	unlink(path);
mmap_file_done:

	a = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	fixed = a;
	munmap(a, (size_t)ps);
	a = mmap(fixed, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0);
	printf("C5MMAP fixed same=%d\n", a == fixed);
	munmap(a, (size_t)ps);

	errno = 0;
	rc = munmap((void *)0x10000000, (size_t)ps);
	err = errno;
	printf("C5MMAP munmap-unmapped rc=%d errno=%d einval=%d\n", rc, err,
	    err == EINVAL);
	errno = 0;
	rc = munmap((void *)1, (size_t)ps);
	printf("C5MMAP munmap-unaligned rc=%d errno=%d einval=%d\n", rc,
	    errno, errno == EINVAL);

	a = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	errno = 0;
	rc = msync(a, (size_t)ps, MS_SYNC);
	printf("C5MMAP msync-anon rc=%d errno=%d\n", rc, errno);
	munmap(a, (size_t)ps);

	printf("C5MMAP-END\n");
	return 0;
}
