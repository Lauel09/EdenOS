/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C102 differential probe 5: libsystem_c memory-stream edge cases
 * (open_memstream buffer/size update on fflush and after further
 * writes, seek holes, fmemopen "w"/"a"/"r+"/"w+" modes, fmemopen
 * past-the-end writes, fmemopen(NULL) and size-0 buffers, getdelim
 * delimiter/EOF/NUL edge cases).  Same source runs on the macOS host
 * and in the ravynOS guest; every line is deterministic (no pointers,
 * pids, times or locale-dependent text).
 *   C102-mprobe                   emit all check lines
 *   C102-mprobe --check <golden> [variants]
 * Guest output must equal the committed host golden. <2s.
 */
#include "C102-probe.h"

#include <limits.h>
#include <stdint.h>
#include <unistd.h>
#include <wchar.h>

/* ---------------- open_memstream ---------------- */

static void
memstream_section(void)
{
	char *buf = NULL;
	size_t size = 123;
	FILE *f;

	f = open_memstream(&buf, &size);
	line("ms.open", "%d:%d", f != NULL, size);
	fputs("hello", f);
	line("ms.before.flush", "%d", (int)size);
	line("ms.flush", "%d", fflush(f));
	line("ms.after.flush", "%zu:%s", size, buf ? buf : "(null)");
	fputs(" world", f);
	line("ms.write.more", "%d", fputc('!', f));
	line("ms.close", "%d", fclose(f));
	line("ms.final", "%zu:%s", size, buf ? buf : "(null)");
	free(buf);

	/* seek past the end: the hole must read back as NUL bytes */
	buf = NULL;
	size = 0;
	f = open_memstream(&buf, &size);
	fwrite("ab", 1, 2, f);
	line("ms.seek", "%ld", (long)fseek(f, 4, SEEK_SET));
	fwrite("cd", 1, 2, f);
	line("ms.hole.close", "%d", fclose(f));
	line("ms.hole", "%zu:%02x%02x%02x%02x%02x%02x", size,
	    (unsigned char)buf[0], (unsigned char)buf[1], (unsigned char)buf[2],
	    (unsigned char)buf[3], (unsigned char)buf[4], (unsigned char)buf[5]);
	free(buf);

	/* rewind and overwrite, no truncation on close */
	buf = NULL;
	size = 0;
	f = open_memstream(&buf, &size);
	fputs("abcdef", f);
	fseek(f, 1, SEEK_SET);
	fputs("XY", f);
	line("ms.rewrite.close", "%d", fclose(f));
	line("ms.rewrite", "%zu:%s", size, buf ? buf : "(null)");
	free(buf);

	/* a failed fflush keeps the stream usable */
	buf = NULL;
	size = 0;
	f = open_memstream(&buf, &size);
	fputs("q", f);
	line("ms.flush2", "%d", fflush(f));
	line("ms.flush2.size", "%zu:%s", size, buf ? buf : "(null)");
	line("ms.flush2.close", "%d", fclose(f));
	free(buf);
}

/* ---------------- fmemopen modes ---------------- */

static void
fmemopen_section(void)
{
	char b[16];
	FILE *f;
	size_t i;

	/* "w": write from the start, NUL-terminated result */
	memset(b, 0x5a, sizeof b);
	f = fmemopen(b, sizeof b, "w");
	line("fm.w.open", "%d", f != NULL);
	line("fm.w.write", "%d", fputs("abc", f) >= 0);
	line("fm.w.tell", "%ld", (long)ftell(f));
	line("fm.w.close", "%d", fclose(f));
	line("fm.w.buf", "%02x%02x%02x%02x", (unsigned char)b[0],
	    (unsigned char)b[1], (unsigned char)b[2], (unsigned char)b[3]);

	/* "a": append after the first NUL */
	memset(b, 0, sizeof b);
	memcpy(b, "ab", 2);
	f = fmemopen(b, sizeof b, "a");
	line("fm.a.tell", "%ld", (long)ftell(f));
	fputs("cd", f);
	line("fm.a.close", "%d", fclose(f));
	line("fm.a.buf", "%s", b);

	/* "r+": read then write at the current position */
	memcpy(b, "0123456789", 10);
	f = fmemopen(b, 10, "r+");
	line("fm.rp.getc", "%c", fgetc(f));
	line("fm.rp.putc", "%c", fputc('X', f));
	line("fm.rp.tell", "%ld", (long)ftell(f));
	line("fm.rp.close", "%d", fclose(f));
	line("fm.rp.buf", "%s", b);

	/* "w+": truncate, then read back after rewind */
	memset(b, 0x5a, sizeof b);
	f = fmemopen(b, 8, "w+");
	fputs("hello", f);
	line("fm.wp.flush", "%d", fflush(f));
	line("fm.wp.tell", "%ld", (long)ftell(f));
	line("fm.wp.rewind", "%ld", (long)fseek(f, 0, SEEK_SET));
	{
	char rb[16];
	size_t n = fread(rb, 1, sizeof rb - 1, f);
	rb[n] = 0;
	line("fm.wp.read", "%zu:%s", n, rb);
	}
	line("fm.wp.close", "%d", fclose(f));

	/* write past the end of the buffer: full writes stop at the size */
	memset(b, 0, sizeof b);
	f = fmemopen(b, 4, "w");
	line("fm.past.write", "%zu", fwrite("abcdef", 1, 6, f));
	line("fm.past.err", "%d", ferror(f) != 0);
	line("fm.past.close", "%d", fclose(f));
	line("fm.past.buf", "%02x%02x%02x%02x", (unsigned char)b[0],
	    (unsigned char)b[1], (unsigned char)b[2], (unsigned char)b[3]);

	/* fmemopen(NULL, n, "w") allocates its own buffer */
	f = fmemopen(NULL, 8, "w+");
	line("fm.null.open", "%d", f != NULL);
	if (f != NULL) {
		fputs("xy", f);
		fflush(f);
		fseek(f, 0, SEEK_SET);
		line("fm.null.read", "%d", fgetc(f));
		line("fm.null.close", "%d", fclose(f));
	}

	/* size 0 */
	errno = 0;
	f = fmemopen(b, 0, "w");
	line("fm.zero.open", "%d:%d", f != NULL, errno);
	if (f != NULL)
		fclose(f);

	/* mode without write permission */
	f = fmemopen(b, 4, "r");
	errno = 0;
	line("fm.r.putc", "%d:%d", fputc('x', f), errno);
	errno = 0;
	line("fm.r.write", "%zu:%d", fwrite("x", 1, 1, f), errno);
	fclose(f);

	/* ungetc pushback across the buffer start */
	memcpy(b, "ab", 3);
	f = fmemopen(b, 2, "r");
	line("fm.ug.first", "%c", fgetc(f));
	line("fm.ug.push", "%c", ungetc('z', f));
	line("fm.ug.again", "%c", fgetc(f));
	fclose(f);

	for (i = 0; i < sizeof b; i++)
		b[i] = 0;
}

/* ---------------- getdelim ---------------- */

static void
getdelim_section(void)
{
	char data[] = "a:b::c";
	char *buf = NULL;
	size_t n = 0;
	ssize_t r;
	int k = 0;
	FILE *f = fmemopen(data, sizeof data - 1, "r");

	while ((r = getdelim(&buf, &n, ':', f)) > 0) {
		char nm[32];

		snprintf(nm, sizeof nm, "gd.colon.%d", k++);
		line(nm, "%zd:%s", r, buf);
	}
	line("gd.eof", "%zd", r);
	free(buf);
	fclose(f);

	/* no delimiter at all, then a final delimiter */
	buf = NULL;
	n = 0;
	f = fmemopen((void *)"xyz", 3, "r");
	r = getdelim(&buf, &n, ':', f);
	line("gd.nodelim", "%zd:%s", r, buf);
	free(buf);
	fclose(f);

	/* delimiter as the very first byte */
	buf = NULL;
	n = 0;
	f = fmemopen((void *)":a", 2, "r");
	r = getdelim(&buf, &n, ':', f);
	line("gd.first", "%zd:%zu:%s", r, n, buf);
	free(buf);
	fclose(f);

	/* embedded NUL inside the record */
	buf = NULL;
	n = 0;
	f = fmemopen((void *)"a\0b\n", 4, "r");
	r = getdelim(&buf, &n, '\n', f);
	line("gd.nul", "%zd:%02x%02x%02x", r, (unsigned char)buf[0],
	    (unsigned char)buf[1], (unsigned char)buf[2]);
	free(buf);
	fclose(f);

	/* caller-provided malloc buffer, too small: getdelim grows it */
	{
	char *bp = malloc(1);
	size_t bn = 1;

	f = fmemopen((void *)"hello\n", 6, "r");
	r = getdelim(&bp, &bn, '\n', f);
	if (r > 0)
		bp[r - 1] = 0;
	line("gd.grow", "%zd:%zu:%s", r, bn, bp);
	free(bp);
	fclose(f);
	}

	/* two records from a one-byte stream */
	{
	char *bp = NULL;
	size_t bn = 0;
	FILE *ef = fmemopen((void *)"a", 1, "r");

	errno = 0;
	r = getdelim(&bp, &bn, ':', ef);
	line("gd.next1", "%zd:%s", r, bp ? bp : "(null)");
	errno = 0;
	r = getdelim(&bp, &bn, ':', ef);
	line("gd.next2", "%zd:%d", r, errno);
	free(bp);
	fclose(ef);
	}
}

int
main(int argc, char **argv)
{
	memstream_section();
	fmemopen_section();
	getdelim_section();
	return c102_finish(argc, argv, "C102M");
}
