/*
 * C157: libsystem_info mbr_* pure-conversion parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice: the membership.subproj conversions that need no opendirectoryd
 * and no directory data:
 *   S  mbr_sid_to_string: formatting, authority widths, authcount limit
 *   P  mbr_string_to_sid: parsing, rejects, overflow, round trip
 *   U  mbr_uuid_to_string / mbr_string_to_uuid
 *   C  compatibility-UUID paths of mbr_identifier_translate for UID/GID 0
 *      and its argument validation
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.  Calls that may legitimately crash run in a forked child
 * so the probe always reports every remaining line.
 */
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <membership.h>
#include <ntsid.h>

extern int mbr_identifier_translate(int, const void *, size_t, int, void **, int *);
extern int mbr_uuid_to_string(const uuid_t, char *);
extern int mbr_string_to_uuid(const char *, uuid_t);

/* Private SPI values, from membershipPriv.h on both sides. */
#define ID_TYPE_UID_OR_GID 30

static char **lines;
static size_t nlines, alines;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C157: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

static void
emit_forked(const char *id, void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	char buf[512];
	ssize_t n;
	int status;

	if (pipe(fds) != 0) {
		emit("%s pipe-fail", id);
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(fds[1]);
	n = read(fds[0], buf, sizeof(buf) - 1);
	close(fds[0]);
	if (n < 0) n = 0;
	buf[n] = '\0';
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) emit("%s crash sig=%d", id, WTERMSIG(status));
	else emit("%s %s", id, buf);
}

static void
mksid(nt_sid_t *s, uint8_t kind, uint8_t count, unsigned long long auth,
    const uint32_t *subs)
{
	int i;

	memset(s, 0, sizeof(*s));
	s->sid_kind = kind;
	s->sid_authcount = count;
	for (i = 0; i < 6; i++)
		s->sid_authority[i] = (uint8_t)(auth >> (8 * (5 - i)));
	for (i = 0; i < count && i < NTSID_MAX_AUTHORITIES; i++)
		s->sid_authorities[i] = subs[i];
}

/*
 * S: SID to string.
 */

static void
probe_sid_to_string(void)
{
	nt_sid_t s;
	char buf[256];
	uint32_t subs[17];
	int i, rc;

	for (i = 0; i < 17; i++) subs[i] = (uint32_t)(i + 1);

	mksid(&s, 1, 3, 5, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S1 basic rc=%d s=%s", rc, buf);

	mksid(&s, 1, 0, 0, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S2 noauth rc=%d s=%s", rc, buf);

	mksid(&s, 1, 2, 0xffffffffffffULL, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S3 authmax rc=%d s=%s", rc, buf);

	mksid(&s, 1, 2, 0x000000000123ULL, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S4 authsmall rc=%d s=%s", rc, buf);

	mksid(&s, 7, 16, 5, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S5 count16 rc=%d s=%s", rc, buf);

	mksid(&s, 1, 17, 5, subs);
	strcpy(buf, "sentinel");
	rc = mbr_sid_to_string(&s, buf);
	emit("S6 count17 rc=%d untouched=%d", rc, strcmp(buf, "sentinel") == 0);

	subs[0] = 0xffffffffu;
	subs[1] = 0;
	mksid(&s, 1, 2, 5, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S7 submax rc=%d s=%s", rc, buf);

	mksid(&s, 255, 1, 255, subs);
	memset(buf, 0, sizeof(buf));
	rc = mbr_sid_to_string(&s, buf);
	emit("S8 kind255 rc=%d s=%s", rc, buf);
}

/*
 * P: string to SID.  Prints the fields, never pointers.
 */

static void
emit_sid(const char *id, int rc, const nt_sid_t *s)
{
	unsigned long long auth = 0;
	int i;

	for (i = 0; i < 6; i++) auth = (auth << 8) | s->sid_authority[i];
	emit("%s rc=%d kind=%u count=%u auth=%llu a0=%u a1=%u a15=%u", id, rc,
	    s->sid_kind, s->sid_authcount, auth, s->sid_authorities[0],
	    s->sid_authorities[1], s->sid_authorities[15]);
}

static void
do_parse(const char *id, const char *str)
{
	nt_sid_t s;
	int rc;

	memset(&s, 0, sizeof(s));
	rc = mbr_string_to_sid(str, &s);
	emit_sid(id, rc, &s);
}

static void
child_parse_null(void)
{
	nt_sid_t s;
	int rc;

	memset(&s, 0, sizeof(s));
	rc = mbr_string_to_sid(NULL, &s);
	printf("rc=%d kind=%u count=%u", rc, s.sid_kind, s.sid_authcount);
}

static void
do_roundtrip(void)
{
	nt_sid_t a, b;
	char buf[256];
	uint32_t subs[3] = { 21, 4294967295u, 0 };
	int rc;

	mksid(&a, 1, 3, 5, subs);
	rc = mbr_sid_to_string(&a, buf);
	if (rc == 0) rc = mbr_string_to_sid(buf, &b);
	emit("P12 roundtrip rc=%d equal=%d s=%s", rc,
	    rc == 0 && memcmp(&a, &b, sizeof(a)) == 0, buf);
}

static void
probe_string_to_sid(void)
{
	do_parse("P1 basic", "S-1-5-21-1234-5678-9012");
	do_parse("P2 noauth", "S-1-5");
	emit_forked("P3 NULL", child_parse_null);
	do_parse("P4 empty", "");
	do_parse("P5 bare S", "S");
	do_parse("P6 wrong prefix", "X-1-5");
	do_parse("P7 junk sub", "S-1-5-21-abc");
	do_parse("P8 17 subs", "S-1-5-1-2-3-4-5-6-7-8-9-10-11-12-13-14-15-16-17");
	do_parse("P9 trailing", "S-1-5-21-1x");
	do_parse("P10 negative", "S-1-5--1");
	do_parse("P11 overflow", "S-1-5-4294967296");
	do_roundtrip();
}

/*
 * U: UUID string conversions.
 */

static void
probe_uuid(void)
{
	uuid_t v, z;
	char buf[64];
	int rc;

	memset(z, 0, sizeof(z));
	rc = mbr_uuid_to_string(z, buf);
	emit("U1 zero rc=%d s=%s", rc, buf);

	memset(z, 0xff, sizeof(z));
	rc = mbr_uuid_to_string(z, buf);
	emit("U2 ff rc=%d s=%s", rc, buf);

	{
		static const uuid_t mixed = { 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc,
		    0xde, 0xf0, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef };
		memcpy(z, mixed, sizeof(z));
	}
	rc = mbr_uuid_to_string(z, buf);
	emit("U3 mixed rc=%d s=%s", rc, buf);

	memset(v, 0, sizeof(v));
	rc = mbr_string_to_uuid("12345678-9abc-def0-0123-456789abcdef", v);
	mbr_uuid_to_string(v, buf);
	emit("U4 lower rc=%d s=%s", rc, buf);

	memset(v, 0, sizeof(v));
	rc = mbr_string_to_uuid("12345678-9ABC-DEF0-0123-456789ABCDEF", v);
	mbr_uuid_to_string(v, buf);
	emit("U5 upper rc=%d s=%s", rc, buf);

	memset(v, 0x5a, sizeof(v));
	rc = mbr_string_to_uuid("", v);
	emit("U6 empty rc=%d unchanged=%d", rc, v[0] == 0x5a && v[15] == 0x5a);

	memset(v, 0x5a, sizeof(v));
	rc = mbr_string_to_uuid("12345678-9abc-def0-0123-456789abcde", v);
	emit("U7 short rc=%d unchanged=%d", rc, v[0] == 0x5a && v[15] == 0x5a);

	memset(v, 0x5a, sizeof(v));
	rc = mbr_string_to_uuid("{12345678-9abc-def0-0123-456789abcdef}", v);
	emit("U8 braced rc=%d unchanged=%d", rc, v[0] == 0x5a && v[15] == 0x5a);

	memset(v, 0x5a, sizeof(v));
	rc = mbr_string_to_uuid("zzzzzzzz-9abc-def0-0123-456789abcdef", v);
	emit("U9 junk rc=%d unchanged=%d", rc, v[0] == 0x5a && v[15] == 0x5a);
}

/*
 * C: compatibility-UUID paths and argument validation, all daemon-free.
 */

static void
probe_compat(void)
{
	uuid_t u, g, back;
	char ubuf[64], gbuf[64];
	uid_t zero = 0;
	gid_t gzero = 0;
	id_t id;
	int type, rc;
	void *res;

	rc = mbr_uid_to_uuid(0, u);
	mbr_uuid_to_string(u, ubuf);
	emit("C1 uid0 rc=%d uuid=%s", rc, ubuf);

	rc = mbr_gid_to_uuid(0, g);
	mbr_uuid_to_string(g, gbuf);
	emit("C2 gid0 rc=%d uuid=%s", rc, gbuf);

	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(u, &id, &type);
	emit("C3 uid0_to_id rc=%d id=%d type=%d", rc, (int)id, type);

	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(g, &id, &type);
	emit("C4 gid0_to_id rc=%d id=%d type=%d", rc, (int)id, type);

	memset(back, 0, sizeof(back));
	rc = mbr_identifier_to_uuid(ID_TYPE_UID, &zero, sizeof(zero), back);
	mbr_uuid_to_string(back, ubuf);
	emit("C5 ident_to_uuid rc=%d uuid=%s", rc, ubuf);

	res = NULL;
	type = -1;
	rc = mbr_identifier_translate(ID_TYPE_UID, &zero, sizeof(zero),
	    ID_TYPE_UUID, &res, &type);
	if (res != NULL) {
		mbr_uuid_to_string(res, ubuf);
		free(res);
	} else {
		strcpy(ubuf, "-");
	}
	emit("C6 translate rc=%d type=%d uuid=%s", rc, type, ubuf);

	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UID, NULL, sizeof(zero),
	    ID_TYPE_UUID, &res, &type);
	emit("C7 null ident rc=%d", rc);

	rc = mbr_identifier_translate(ID_TYPE_UID, &zero, sizeof(zero),
	    ID_TYPE_UUID, NULL, &type);
	emit("C8 null result rc=%d", rc);

	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UID, &zero, 0,
	    ID_TYPE_UUID, &res, &type);
	emit("C9 size0 rc=%d", rc);

	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UUID, u, sizeof(uuid_t) - 1,
	    ID_TYPE_UID_OR_GID, &res, &type);
	emit("C10 uuid short rc=%d", rc);

	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UID, &zero, sizeof(zero) - 1,
	    ID_TYPE_UUID, &res, &type);
	emit("C11 uid short rc=%d", rc);

	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_GID, &gzero, sizeof(gzero),
	    ID_TYPE_UUID, &res, &type);
	if (res != NULL) {
		mbr_uuid_to_string(res, gbuf);
		free(res);
	} else {
		strcpy(gbuf, "-");
	}
	emit("C12 gid0 translate rc=%d type=%d uuid=%s", rc, type, gbuf);
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_sid_to_string();
	probe_string_to_sid();
	probe_uuid();
	probe_compat();

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}

	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0;

		if (f == NULL) {
			fprintf(stderr, "C157: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);
			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (bad < 20)
					fprintf(stderr, "C157-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C157-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C157-CHECK PASS %zu\n", n);
	}
	return 0;
}
