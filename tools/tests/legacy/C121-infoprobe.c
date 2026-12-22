/*
 * C121: libsystem_info breadth 4 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Deterministic, machine-independent checks only: root-anchored identity,
 * membership/uuid round-trips for id 0, libinfo dispatch primitives, herror/
 * gai_strerror formats, getipnode/getnameinfo/getaddrinfo flag edges, pure
 * ether_line parsing and the getifmaddrs success path.  No DNS, no host user
 * database values, no interface or enumeration counts.
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <errno.h>
#include <grp.h>
#include <membership.h>
#include <netdb.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* libsystem_info dispatch API (Libinfo/si.h; opaque types). */
struct si_mod_s;
struct si_item_s;
struct si_list_s;
typedef struct si_mod_s si_mod_t;
typedef struct si_item_s si_item_t;
typedef struct si_list_s si_list_t;
extern si_mod_t *si_module_with_name(const char *);
extern const char *si_module_name(si_mod_t *);
extern int si_module_vers(si_mod_t *);
extern void si_module_release(si_mod_t *);
extern si_item_t *si_user_byname(si_mod_t *, const char *);
extern si_item_t *si_user_byuid(si_mod_t *, uid_t);
extern si_item_t *si_group_bygid(si_mod_t *, gid_t);
extern si_item_t *si_group_byname(si_mod_t *, const char *);
extern si_item_t *si_host_byname(si_mod_t *, const char *, int, const char *, unsigned *);
extern si_item_t *si_service_byname(si_mod_t *, const char *, const char *);
extern si_item_t *si_protocol_byname(si_mod_t *, const char *);
extern int si_item_is_valid(si_item_t *);
extern si_item_t *si_item_retain(si_item_t *);
extern void si_item_release(si_item_t *);
extern si_list_t *si_list_add(si_list_t *, si_item_t *);
extern si_item_t *si_list_next(si_list_t *);
extern void si_list_reset(si_list_t *);
extern void si_list_release(si_list_t *);
extern const char *si_standardize_mac_address(const char *);

/* membership API without a public header (membershipPriv.h). */
extern int mbr_identifier_translate(int, const void *, size_t, int, void **, int *);
extern int mbr_uuid_to_string(const uuid_t, char *);
extern int mbr_string_to_uuid(const char *, uuid_t);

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
		fprintf(stderr, "C121: out of memory\n");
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
u2s(const uuid_t u, char *b)
{
	uuid_unparse_upper(u, b);
}

static void
herror_line(const char *s, int err)
{
	char buf[256] = "";
	fflush(stderr);
	int saved = dup(2);
	FILE *tmp = tmpfile();
	if (tmp == NULL || saved < 0) exit(2);
	dup2(fileno(tmp), 2);
	h_errno = err;
	herror(s);
	fflush(stderr);
	dup2(saved, 2);
	close(saved);
	rewind(tmp);
	size_t n = fread(buf, 1, sizeof(buf) - 1, tmp);
	buf[n] = 0;
	fclose(tmp);
	for (size_t i = 0; i < n; i++)
		if (buf[i] == '\n') buf[i] = '$';
	emit("R herror s=%s err=%d out=[%s]",
	    s ? (s[0] ? s : "(empty)") : "(null)", err, buf);
}

int
main(int argc, char **argv)
{
	uuid_t u;
	char us[64], sb[64];
	uid_t zu = 0;
	id_t rid;
	int rc, rc2, t;

	/* I: identity, root-anchored (no per-user database values). */
	struct passwd *pr = getpwnam("root");
	struct passwd *p0 = getpwuid(0);
	emit("I pw_root nonnull=%d uid0=%d gid0=%d",
	    pr != NULL, pr != NULL && pr->pw_uid == 0, pr != NULL && pr->pw_gid == 0);
	emit("I pw_byid nonnull=%d same_name=%d uid0=%d",
	    p0 != NULL, pr != NULL && p0 != NULL && !strcmp(pr->pw_name, p0->pw_name),
	    p0 != NULL && p0->pw_uid == 0);
	struct group *g0 = getgrgid(0);
	struct group *gn = g0 ? getgrnam(g0->gr_name) : NULL;
	emit("I gr_byid nonnull=%d roundtrip_gid0=%d gid0=%d",
	    g0 != NULL, gn != NULL && gn->gr_gid == 0, g0 != NULL && g0->gr_gid == 0);

	/* M: membership/uuid, id 0 only (id 0 uses the compatibility prefix on
	 * every system, so the values do not depend on DirectoryService). */
	rc = mbr_uid_to_uuid(0, u);
	u2s(u, us);
	emit("M uid0_to_uuid rc=%d uuid=%s", rc, us);
	rid = -1; t = -1;
	rc2 = mbr_uuid_to_id(u, &rid, &t);
	emit("M uid0_uuid_to_id rc=%d id=%d type=%d", rc2, (int)rid, t);
	rc = mbr_gid_to_uuid(0, u);
	u2s(u, us);
	emit("M gid0_to_uuid rc=%d uuid=%s", rc, us);
	rid = -1; t = -1;
	rc2 = mbr_uuid_to_id(u, &rid, &t);
	emit("M gid0_uuid_to_id rc=%d id=%d type=%d", rc2, (int)rid, t);
	memset(u, 0, sizeof(u));
	rc = mbr_uuid_to_string(u, sb);
	emit("M uuid_to_string_zero rc=%d str=%s", rc, sb);
	memset(u, 0, sizeof(u));
	rc = mbr_string_to_uuid("12345678-abcd-ef01-2345-6789abcdef01", u);
	rc2 = mbr_uuid_to_string(u, sb);
	emit("M string_to_uuid rc=%d canon_rc=%d str=%s", rc, rc2, sb);
	rc = mbr_string_to_uuid("not-a-uuid", u);
	emit("M string_to_uuid_bad rc=%d", rc);
	void *res = NULL;
	int rtype = -1;
	rc = mbr_identifier_translate(ID_TYPE_UID, NULL, sizeof(zu),
	    ID_TYPE_USERNAME, &res, &rtype);
	emit("M translate_null_ident rc=%d", rc);
	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UID, &zu, sizeof(zu),
	    ID_TYPE_USERNAME, NULL, &rtype);
	emit("M translate_null_result rc=%d", rc);
	res = NULL;
	rc = mbr_identifier_translate(ID_TYPE_UID, &zu, 0,
	    ID_TYPE_USERNAME, &res, &rtype);
	emit("M translate_size0 rc=%d", rc);

	/* S: dispatch primitives on the built-in file module. */
	si_mod_t *file = si_module_with_name("file");
	emit("S module_file nonnull=%d name_file=%d vers=%d",
	    file != NULL,
	    file != NULL && si_module_name(file) != NULL &&
	    !strcmp(si_module_name(file), "file"),
	    file != NULL ? si_module_vers(file) : -1);
	emit("S item_valid_null valid=%d", si_item_is_valid(NULL));
	si_item_t *iu = si_user_byname(file, "root");
	emit("S user_root nonnull=%d valid=%d", iu != NULL, si_item_is_valid(iu));
	si_item_t *ir = si_item_retain(iu);
	emit("S item_retain same=%d", ir == iu);
	si_item_release(ir);
	si_item_release(iu);
	si_item_t *i0 = si_user_byuid(file, 0);
	emit("S user_uid0 nonnull=%d valid=%d", i0 != NULL, si_item_is_valid(i0));
	si_item_release(i0);
	emit("S user_missing null=%d",
	    si_user_byname(file, "no-such-user-c121") == NULL);
	si_item_t *ig = si_group_bygid(file, 0);
	si_item_t *ign = g0 ? si_group_byname(file, g0->gr_name) : NULL;
	emit("S group nonnull=%d valid=%d byname_valid=%d",
	    ig != NULL, si_item_is_valid(ig), si_item_is_valid(ign));
	si_item_release(ig);
	si_item_release(ign);
	/* host/service/protocol valid is host cache state (file_module.c:2398
	 * uses notify validation for them, whose token state differs per
	 * machine), so only the nonnull result is pinned. */
	unsigned herr_file = 0;
	si_item_t *ih = si_host_byname(file, "localhost", AF_INET, NULL, &herr_file);
	emit("S host_localhost nonnull=%d herr=%u", ih != NULL, herr_file);
	si_item_release(ih);
	si_item_t *is = si_service_byname(file, "http", "tcp");
	emit("S service_http_tcp nonnull=%d", is != NULL);
	si_item_release(is);
	si_item_t *ip = si_protocol_byname(file, "tcp");
	emit("S protocol_tcp nonnull=%d", ip != NULL);
	si_item_release(ip);
	si_item_t *il = si_user_byname(file, "root");
	si_list_t *l = si_list_add(NULL, il);
	emit("S list_add nonnull=%d next_same=%d next_end=%d",
	    l != NULL, si_list_next(l) == il, si_list_next(l) == NULL);
	si_list_reset(l);
	emit("S list_reset next_same=%d", si_list_next(l) == il);
	si_list_release(l);
	si_item_release(il);
	emit("S stdmac_colon=[%s]", si_standardize_mac_address("aa:bb:cc:dd:ee:ff"));
	emit("S stdmac_dash_null=%d",
	    si_standardize_mac_address("AA-BB-CC-DD-EE-FF") == NULL);
	emit("S stdmac_dot_null=%d",
	    si_standardize_mac_address("aabb.ccdd.eeff") == NULL);
	emit("S stdmac_bad_null=%d",
	    si_standardize_mac_address("not-a-mac") == NULL);
	si_module_release(file);

	/* R: resolver semantics that do not need DNS. */
	herror_line("prog", 0);
	herror_line("prog", 1);
	herror_line("prog", 2);
	herror_line("prog", 3);
	herror_line("prog", 4);
	herror_line("prog", 5);
	herror_line("prog", 100);
	herror_line("prog", -1);
	herror_line("", 1);
	herror_line(NULL, 1);
	emit("R hstrerror_neg=[%s]", hstrerror(-1));
	emit("R hstrerror_5=[%s]", hstrerror(5));
	emit("R hstrerror_100=[%s]", hstrerror(100));
	int gvals[] = { -12, -8, -1, 15, 100 };
	for (size_t i = 0; i < sizeof(gvals) / sizeof(gvals[0]); i++)
		emit("R gai_strerror_%d=[%s]", gvals[i], gai_strerror(gvals[i]));
	int herr = 0;
	struct hostent *he = getipnodebyname("localhost", AF_INET, AI_DEFAULT, &herr);
	emit("R ipnode_byname nonnull=%d hname_localhost=%d",
	    he != NULL, he != NULL && he->h_name != NULL && !strcmp(he->h_name, "localhost"));
	if (he) freehostent(he);
	struct in_addr a4;
	inet_pton(AF_INET, "127.0.0.1", &a4);
	he = getipnodebyaddr(&a4, sizeof(a4), AF_INET, &herr);
	emit("R ipnode_byaddr nonnull=%d hname_localhost=%d",
	    he != NULL, he != NULL && he->h_name != NULL && !strcmp(he->h_name, "localhost"));
	if (he) freehostent(he);
	char host[NI_MAXHOST], serv[NI_MAXSERV];
	struct sockaddr_in sin;
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NOFQDN | NI_NUMERICSERV);
	emit("R nameinfo_nofqdn rc=%d host_localhost=%d serv_80=%d",
	    rc, !strcmp(host, "localhost"), !strcmp(serv, "80"));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), 0x80000000 | NI_NUMERICSERV);
	emit("R nameinfo_unknown_flag rc=%d host_localhost=%d serv_80=%d",
	    rc, !strcmp(host, "localhost"), !strcmp(serv, "80"));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NAMEREQD | NI_NUMERICSERV);
	emit("R nameinfo_namereqd rc=%d host_localhost=%d",
	    rc, !strcmp(host, "localhost"));
	struct addrinfo hints, *aiout = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_flags = AI_NUMERICSERV;
	hints.ai_family = AF_INET;
	rc = getaddrinfo("localhost", "http", &hints, &aiout);
	emit("R gai_numericserv_http rc=%d", rc);
	if (aiout) freeaddrinfo(aiout);
	aiout = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_flags = AI_NUMERICHOST;
	hints.ai_family = AF_INET;
	rc = getaddrinfo("127.0.0.1", NULL, &hints, &aiout);
	emit("R gai_numerichost rc=%d", rc);
	if (aiout) freeaddrinfo(aiout);
	aiout = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_flags = AI_NUMERICHOST;
	rc = getaddrinfo("localhost", NULL, &hints, &aiout);
	emit("R gai_numerichost_name rc=%d", rc);
	if (aiout) freeaddrinfo(aiout);

	/* E: pure ether_line parsing. */
	struct ether_addr ea;
	char hn[128];
	rc = ether_line("0:1:2:3:4:5 alpha.example", &ea, hn);
	emit("E ether_line rc=%d ntoa=%s host_same=%d", rc,
	    ether_ntoa(&ea), !strcmp(hn, "alpha.example"));
	rc = ether_line("bad", &ea, hn);
	emit("E ether_line_bad rc=%d", rc);

	/* F: multicast-address iterator success path (no counts). */
	struct ifmaddrs *ifm = NULL;
	rc = getifmaddrs(&ifm);
	emit("F getifmaddrs rc=%d", rc);
	freeifmaddrs(ifm);

	if (argc > 2 && !strcmp(argv[1], "--check")) {
		FILE *f = fopen(argv[2], "r");
		if (f == NULL) {
			fprintf(stderr, "C121: cannot open golden %s\n", argv[2]);
			return 2;
		}
		char *want = NULL;
		size_t wcap = 0;
		ssize_t wlen;
		size_t i = 0;
		int bad = 0;
		while ((wlen = getline(&want, &wcap, f)) >= 0) {
			if (wlen > 0 && want[wlen - 1] == '\n') want[--wlen] = 0;
			if (i >= nlines) {
				printf("C121-CHECK FAIL line %zu missing: want=[%s]\n", i + 1, want);
				bad = 1;
				break;
			}
			if (strcmp(lines[i], want) != 0) {
				printf("C121-CHECK FAIL line %zu\n  want=[%s]\n  got =[%s]\n",
				    i + 1, want, lines[i]);
				bad = 1;
			}
			i++;
		}
		free(want);
		fclose(f);
		while (i < nlines) {
			printf("C121-CHECK FAIL extra line %zu: got=[%s]\n", i + 1, lines[i]);
			bad = 1;
			i++;
		}
		if (bad) return 1;
		printf("C121-CHECK PASS %zu\n", nlines);
		return 0;
	}

	for (size_t i = 0; i < nlines; i++) printf("%s\n", lines[i]);
	printf("[end] lines=%zu\n", nlines);
	return 0;
}
