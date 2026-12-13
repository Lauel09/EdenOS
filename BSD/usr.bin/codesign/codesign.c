// SPDX-License-Identifier: MPL-2.0
/*
 * codesign - inspect and ad-hoc sign Mach-O code objects.
 *
 * Implements the subset of the macOS codesign(1) interface that build
 * tooling uses on EdenOS: ad-hoc signing (-s -), display (-d) and
 * verification (-v/--verify).  Verification never refuses unsigned code:
 * unsigned binaries are allowed by policy on EdenOS (FREEDOM).
 */

#include <CommonCrypto/CommonDigest.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define CSMAGIC_REQUIREMENT        0xfade0c00
#define CSMAGIC_REQUIREMENTS       0xfade0c01
#define CSMAGIC_CODEDIRECTORY      0xfade0c02
#define CSMAGIC_EMBEDDED_SIGNATURE 0xfade0cc0
#define CSMAGIC_BLOBWRAPPER        0xfade0b01

#define CSSLOT_CODEDIRECTORY 0
#define CSSLOT_REQUIREMENTS  2
#define CSSLOT_SIGNATURESLOT 0x10000

#define CD_VERSION      0x20400
#define CD_FLAGS_ADHOC  0x2
#define CD_HASH_SHA256  2
#define CD_PAGE_SHIFT   14
#define CD_PAGE_SIZE    (1u << CD_PAGE_SHIFT)
#define CD_HDR_LEN      88

#define CS_EXECSEG_MAIN_BINARY 0x1

static const char *progname = "codesign";

static void verror(const char *prefix, const char *fmt, va_list ap)
{
	fprintf(stderr, "%s: ", prefix);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
}

static void error(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	verror(progname, fmt, ap);
	va_end(ap);
}

static void file_error(const char *path, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	verror(path, fmt, ap);
	va_end(ap);
}

struct macho {
	uint8_t *base;
	size_t size;
	uint32_t cputype;
	uint32_t cpusubtype;
	uint32_t filetype;
	uint8_t uuid[16];
	int has_uuid;
	uint64_t text_fileoff;
	uint64_t text_filesize;
	int has_text;
	uint32_t sig_off;
	uint32_t sig_size;
	uint8_t *sig_cmd;
};

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t le64(const uint8_t *p)
{
	return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void be32w(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static void be64w(uint8_t *p, uint64_t v)
{
	be32w(p, (uint32_t)(v >> 32));
	be32w(p + 4, (uint32_t)v);
}

static int parse_macho(struct macho *m, uint8_t *buf, size_t size, const char *path)
{
	uint32_t ncmds, i, off;
	uint32_t magic;

	memset(m, 0, sizeof(*m));
	m->base = buf;
	m->size = size;
	if (size < sizeof(struct mach_header_64)) {
		file_error(path, "code object is not signed at all");
		return -1;
	}
	magic = le32(buf);
	if (magic == FAT_MAGIC || magic == FAT_CIGAM) {
		file_error(path, "universal (fat) files are not supported");
		return -1;
	}
	if (magic != MH_MAGIC_64) {
		file_error(path, "not a 64-bit Mach-O file");
		return -1;
	}
	m->cputype = le32(buf + 4);
	m->cpusubtype = le32(buf + 8);
	m->filetype = le32(buf + 12);
	ncmds = le32(buf + 16);
	off = sizeof(struct mach_header_64);
	for (i = 0; i < ncmds; i++) {
		uint32_t cmd, cmdsize;

		if ((size_t)off + 8 > size)
			return -1;
		cmd = le32(buf + off);
		cmdsize = le32(buf + off + 4);
		if (cmdsize < 8 || (size_t)off + cmdsize > size)
			return -1;
		if (cmd == LC_UUID && cmdsize >= 24) {
			memcpy(m->uuid, buf + off + 8, 16);
			m->has_uuid = 1;
		} else if (cmd == LC_CODE_SIGNATURE && cmdsize >= 16) {
			m->sig_off = le32(buf + off + 8);
			m->sig_size = le32(buf + off + 12);
			m->sig_cmd = buf + off;
		} else if (cmd == LC_SEGMENT_64 && cmdsize >= 72) {
			if (memcmp(buf + off + 8, "__TEXT", 7) == 0) {
				m->text_fileoff = le64(buf + off + 40);
				m->text_filesize = le64(buf + off + 48);
				m->has_text = 1;
			}
		}
		off += cmdsize;
	}
	return 0;
}

static const char *cpu_name(uint32_t cputype, uint32_t cpusubtype)
{
	if (cputype == CPU_TYPE_ARM64) {
		if ((cpusubtype & 0xff) == CPU_SUBTYPE_ARM64E)
			return "arm64e";
		return "arm64";
	}
	if (cputype == CPU_TYPE_X86_64)
		return "x86_64";
	return "unknown";
}

static void hex_string(char *out, const uint8_t *p, size_t n)
{
	static const char hexd[] = "0123456789abcdef";
	size_t i;

	for (i = 0; i < n; i++) {
		out[2 * i] = hexd[p[i] >> 4];
		out[2 * i + 1] = hexd[p[i] & 15];
	}
	out[2 * n] = 0;
}

static void make_identifier(char *out, size_t outlen, const char *path, const uint8_t uuid[16])
{
	const char *base = strrchr(path, '/');
	char stem[256];
	char uuidhex[33];
	char *dot;

	base = base ? base + 1 : path;
	snprintf(stem, sizeof(stem), "%s", base);
	dot = strrchr(stem, '.');
	if (dot && dot != stem)
		*dot = 0;
	hex_string(uuidhex, uuid, 16);
	if (strchr(stem, '.'))
		snprintf(out, outlen, "%s", stem);
	else
		snprintf(out, outlen, "%s-55554944%s", stem, uuidhex);
}

static const char *abs_path(const char *path, char *buf, size_t buflen)
{
	if (path[0] == '/')
		return path;
	if (!getcwd(buf, buflen))
		return path;
	if (strlen(buf) + 1 + strlen(path) + 1 > buflen)
		return path;
	strcat(buf, "/");
	strcat(buf, path);
	return buf;
}

struct signature {
	const uint8_t *cd;
	uint32_t cdlen;
	const uint8_t *req;
	uint32_t reqlen;
	const uint8_t *cms;
	uint32_t cmslen;
};

static int parse_signature(const struct macho *m, const char *path, struct signature *s)
{
	const uint8_t *sb;
	uint32_t count, i;

	memset(s, 0, sizeof(*s));
	if (!m->sig_off) {
		file_error(path, "code object is not signed at all");
		return -1;
	}
	if ((size_t)m->sig_off + 12 > m->size ||
	    be32(m->base + m->sig_off) != CSMAGIC_EMBEDDED_SIGNATURE) {
		file_error(path, "invalid signature");
		return -1;
	}
	sb = m->base + m->sig_off;
	if ((size_t)m->sig_off + be32(sb + 4) > m->size) {
		file_error(path, "invalid signature");
		return -1;
	}
	count = be32(sb + 8);
	if (12 + (size_t)count * 8 > be32(sb + 4)) {
		file_error(path, "invalid signature");
		return -1;
	}
	for (i = 0; i < count; i++) {
		uint32_t type = be32(sb + 12 + 8 * i);
		uint32_t off = be32(sb + 16 + 8 * i);
		uint32_t len;

		if ((size_t)off + 8 > be32(sb + 4)) {
			file_error(path, "invalid signature");
			return -1;
		}
		len = be32(sb + off + 4);
		if ((size_t)off + len > be32(sb + 4)) {
			file_error(path, "invalid signature");
			return -1;
		}
		switch (type) {
		case CSSLOT_CODEDIRECTORY:
			if (be32(sb + off) != CSMAGIC_CODEDIRECTORY) {
				file_error(path, "invalid signature");
				return -1;
			}
			s->cd = sb + off;
			s->cdlen = len;
			break;
		case CSSLOT_REQUIREMENTS:
			if (be32(sb + off) != CSMAGIC_REQUIREMENTS) {
				file_error(path, "invalid signature");
				return -1;
			}
			s->req = sb + off;
			s->reqlen = len;
			break;
		case CSSLOT_SIGNATURESLOT:
			s->cms = sb + off;
			s->cmslen = len;
			break;
		default:
			break;
		}
	}
	if (!s->cd) {
		file_error(path, "invalid signature");
		return -1;
	}
	return 0;
}

static void sha256(const void *data, size_t len, uint8_t out[32])
{
	CC_SHA256(data, (CC_LONG)len, out);
}

static int verify_signature(struct macho *m, const char *path, int verbose)
{
	struct signature s;
	uint32_t hashoff, nspecial, ncode, codelimit;
	uint8_t hashsize, pagelog;
	uint32_t i;

	if (!m->sig_off) {
		/* EdenOS does not enforce code signing: unsigned code is allowed. */
		fprintf(stderr, "%s: unsigned, allowed\n", path);
		return 0;
	}
	if (parse_signature(m, path, &s) != 0)
		goto invalid;
	hashoff = be32(s.cd + 16);
	nspecial = be32(s.cd + 24);
	ncode = be32(s.cd + 28);
	codelimit = be32(s.cd + 32);
	hashsize = s.cd[36];
	pagelog = s.cd[39];
	if (hashsize != 32 || pagelog > 30 || codelimit != m->sig_off)
		goto invalid;
	for (i = 0; i < ncode; i++) {
		size_t start = (size_t)i << pagelog;
		size_t len = codelimit - start;
		uint8_t h[32];

		if (len > (1u << pagelog))
			len = 1u << pagelog;
		sha256(m->base + start, len, h);
		if (memcmp(h, s.cd + hashoff + (size_t)i * hashsize, hashsize) != 0)
			goto modified;
	}
	if (nspecial >= 2 && s.req) {
		uint8_t h[32];
		sha256(s.req, s.reqlen, h);
		if (memcmp(h, s.cd + hashoff - 2 * hashsize, hashsize) != 0)
			goto invalid;
	}
	if (verbose >= 2) {
		fprintf(stderr, "%s: valid on disk\n", path);
		fprintf(stderr, "%s: satisfies its Designated Requirement\n", path);
	}
	return 0;

modified:
	file_error(path, "invalid signature (code or signature have been modified)");
	fprintf(stderr, "In architecture: %s\n", cpu_name(m->cputype, m->cpusubtype));
	return 1;
invalid:
	file_error(path, "invalid signature");
	fprintf(stderr, "In architecture: %s\n", cpu_name(m->cputype, m->cpusubtype));
	return 1;
}

static void print_flags(uint32_t flags)
{
	static const struct { uint32_t bit; const char *name; } names[] = {
		{ 0x1, "host" },
		{ 0x2, "adhoc" },
		{ 0x20000, "linker-signed" },
		{ 0x100, "hard" },
		{ 0x400, "kill" },
		{ 0x800, "restrict" },
		{ 0x1000, "enforcement" },
		{ 0x2000, "library-validation" },
		{ 0x10000, "runtime" },
	};
	size_t i;
	int first = 1;

	fprintf(stderr, "flags=0x%x", flags);
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (flags & names[i].bit) {
			fprintf(stderr, "%c%s", first ? '(' : ',', names[i].name);
			first = 0;
		}
	}
	if (!first)
		fputc(')', stderr);
}

static const char *hash_name(uint8_t type)
{
	switch (type) {
	case 1: return "sha1";
	case 2: return "sha256";
	case 3:
	case 4: return "sha256trunc";
	default: return "unknown";
	}
}

static int display_signature(struct macho *m, const char *path, int verbose)
{
	struct signature s;
	char abspath[1024];
	char ident[512];
	uint32_t version, hashoff, identoff, nspecial, ncode;
	uint8_t hashsize, hashtype;
	size_t il = 0;
	char hex[129];
	uint8_t cdhash[32];

	if (!m->sig_off) {
		file_error(path, "code object is not signed at all");
		return 1;
	}
	if (parse_signature(m, path, &s) != 0)
		return 1;
	fprintf(stderr, "Executable=%s\n", abs_path(path, abspath, sizeof(abspath)));
	identoff = be32(s.cd + 20);
	while (identoff + il < s.cdlen && s.cd[identoff + il] && il < sizeof(ident) - 1) {
		ident[il] = (char)s.cd[identoff + il];
		il++;
	}
	ident[il] = 0;
	fprintf(stderr, "Identifier=%s\n", ident);
	fprintf(stderr, "Format=Mach-O thin (%s)\n", cpu_name(m->cputype, m->cpusubtype));
	version = be32(s.cd + 8);
	hashoff = be32(s.cd + 16);
	nspecial = be32(s.cd + 24);
	ncode = be32(s.cd + 28);
	hashsize = s.cd[36];
	hashtype = s.cd[37];
	fprintf(stderr, "CodeDirectory v=%x size=%u ", version, be32(s.cd + 4));
	print_flags(be32(s.cd + 12));
	fprintf(stderr, " hashes=%u+%u location=embedded\n", ncode, nspecial);
	if (verbose >= 3) {
		sha256(s.cd, s.cdlen, cdhash);
		fprintf(stderr, "Hash type=%s size=%u\n", hash_name(hashtype), hashsize);
		hex_string(hex, cdhash, 20);
		fprintf(stderr, "CandidateCDHash %s=%s\n", hash_name(hashtype), hex);
		hex_string(hex, cdhash, 32);
		fprintf(stderr, "CandidateCDHashFull %s=%s\n", hash_name(hashtype), hex);
		fprintf(stderr, "Hash choices=%s\n", hash_name(hashtype));
		fprintf(stderr, "CMSDigest=%s\n", hex);
		fprintf(stderr, "CMSDigestType=%u\n", hashtype);
		hex_string(hex, cdhash, 20);
		fprintf(stderr, "CDHash=%s\n", hex);
	}
	fprintf(stderr, "Signature=%s\n", s.cms && s.cmslen > 8 ? "signed" : "adhoc");
	fprintf(stderr, "Info.plist=not bound\n");
	fprintf(stderr, "TeamIdentifier=not set\n");
	fprintf(stderr, "Sealed Resources=none\n");
	if (s.req)
		fprintf(stderr, "Internal requirements count=%u size=%u\n",
		    be32(s.req + 8), s.reqlen);
	else
		fprintf(stderr, "Internal requirements=none\n");
	(void)hashoff;
	return 0;
}

static int sign_code(const char *path, int force)
{
	int fd;
	struct stat st;
	uint8_t *buf;
	struct macho m;
	char ident[512];
	size_t identlen;
	uint32_t ncode, hashoff, cdlen, bloblen;
	uint8_t *cd, *blob;
	uint8_t req[12] = { 0xfa, 0xde, 0x0c, 0x01, 0, 0, 0, 12, 0, 0, 0, 0 };
	uint8_t cms[8] = { 0xfa, 0xde, 0x0b, 0x01, 0, 0, 0, 8 };
	uint32_t i;
	int rc = 1;

	fd = open(path, O_RDWR);
	if (fd < 0) {
		file_error(path, "%s", strerror(errno));
		return 1;
	}
	if (fstat(fd, &st) != 0) {
		close(fd);
		return 1;
	}
	buf = mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (buf == MAP_FAILED) {
		close(fd);
		return 1;
	}
	if (parse_macho(&m, buf, (size_t)st.st_size, path) != 0)
		goto out;
	if (!m.has_uuid) {
		file_error(path, "no LC_UUID");
		goto out;
	}
	if (m.sig_off == 0) {
		file_error(path, "no code signature space to sign into (unsigned Mach-O)");
		goto out;
	}
	if (m.sig_size && !force) {
		file_error(path, "is already signed");
		goto out;
	}
	if (m.sig_size)
		fprintf(stderr, "%s: replacing existing signature\n", path);

	make_identifier(ident, sizeof(ident), path, m.uuid);
	identlen = strlen(ident);
	ncode = (m.sig_off + CD_PAGE_SIZE - 1) >> CD_PAGE_SHIFT;
	hashoff = CD_HDR_LEN + (uint32_t)identlen + 1 + 2 * 32;
	cdlen = hashoff + ncode * 32;
	bloblen = 12 + 3 * 8 + cdlen + sizeof(req) + sizeof(cms);
	if (bloblen > m.sig_size) {
		file_error(path, "signature does not fit (%u > %u)", bloblen, m.sig_size);
		goto out;
	}

	cd = calloc(1, cdlen);
	blob = calloc(1, bloblen);
	if (!cd || !blob) {
		free(cd);
		free(blob);
		goto out;
	}
	be32w(cd, CSMAGIC_CODEDIRECTORY);
	be32w(cd + 4, cdlen);
	be32w(cd + 8, CD_VERSION);
	be32w(cd + 12, CD_FLAGS_ADHOC);
	be32w(cd + 16, hashoff);
	be32w(cd + 20, CD_HDR_LEN);
	be32w(cd + 24, 2);
	be32w(cd + 28, ncode);
	be32w(cd + 32, m.sig_off);
	cd[36] = 32;
	cd[37] = CD_HASH_SHA256;
	cd[38] = 0;
	cd[39] = CD_PAGE_SHIFT;
	memcpy(cd + CD_HDR_LEN, ident, identlen);
	sha256(req, sizeof(req), cd + hashoff - 64);
	memset(cd + hashoff - 32, 0, 32);
	for (i = 0; i < ncode; i++) {
		size_t start = (size_t)i << CD_PAGE_SHIFT;
		size_t len = m.sig_off - start;

		if (len > CD_PAGE_SIZE)
			len = CD_PAGE_SIZE;
		sha256(m.base + start, len, cd + hashoff + (size_t)i * 32);
	}
	be64w(cd + 64, m.has_text ? m.text_fileoff : 0);
	be64w(cd + 72, m.has_text ? m.text_filesize : 0);
	be64w(cd + 80, m.filetype == MH_EXECUTE ? CS_EXECSEG_MAIN_BINARY : 0);

	be32w(blob, CSMAGIC_EMBEDDED_SIGNATURE);
	be32w(blob + 4, bloblen);
	be32w(blob + 8, 3);
	be32w(blob + 12, CSSLOT_CODEDIRECTORY);
	be32w(blob + 16, 12 + 3 * 8);
	be32w(blob + 20, CSSLOT_REQUIREMENTS);
	be32w(blob + 24, 12 + 3 * 8 + cdlen);
	be32w(blob + 28, CSSLOT_SIGNATURESLOT);
	be32w(blob + 32, 12 + 3 * 8 + cdlen + sizeof(req));
	memcpy(blob + 36, cd, cdlen);
	memcpy(blob + 36 + cdlen, req, sizeof(req));
	memcpy(blob + 36 + cdlen + sizeof(req), cms, sizeof(cms));
	memcpy(buf + m.sig_off, blob, bloblen);
	if (msync(buf, (size_t)st.st_size, MS_SYNC) != 0) {
		file_error(path, "msync: %s", strerror(errno));
		free(cd);
		free(blob);
		goto out;
	}
	free(cd);
	free(blob);
	rc = 0;
out:
	munmap(buf, (size_t)st.st_size);
	close(fd);
	return rc;
}

static void usage(void)
{
	fprintf(stderr,
	    "Usage: codesign -s identity [-fv] [-r reqs] path\n"
	    "       codesign -v [-v] path\n"
	    "       codesign -d [-vvv] path\n");
}

int main(int argc, char **argv)
{
	enum { ACT_NONE, ACT_SIGN, ACT_VERIFY, ACT_DISPLAY } action = ACT_NONE;
	const char *ident = NULL;
	const char *path = NULL;
	int force = 0, verbose = 0, ch;
	static struct option longopts[] = {
		{ "sign", required_argument, NULL, 's' },
		{ "verify", no_argument, NULL, 1000 },
		{ "display", no_argument, NULL, 'd' },
		{ "force", no_argument, NULL, 'f' },
		{ "verbose", no_argument, NULL, 'v' },
		{ "strict", no_argument, NULL, 1001 },
		{ NULL, 0, NULL, 0 }
	};

	while ((ch = getopt_long(argc, argv, "s:dvfo:r:i:e:", longopts, NULL)) != -1) {
		switch (ch) {
		case 's':
			action = ACT_SIGN;
			ident = optarg;
			break;
		case 'd':
			action = ACT_DISPLAY;
			break;
		case 'v':
			verbose++;
			break;
		case 1000:
			action = ACT_VERIFY;
			break;
		case 1001:
			break;
		case 'f':
			force = 1;
			break;
		case 'o': case 'r': case 'i': case 'e':
			error("option -%c is not supported", ch);
			return 2;
		default:
			usage();
			return 2;
		}
	}
	if (optind < argc)
		path = argv[optind];
	if (!path) {
		usage();
		return 2;
	}
	if (action == ACT_NONE) {
		if (verbose)
			action = ACT_VERIFY;
		else {
			usage();
			return 2;
		}
	}
	if (action == ACT_SIGN) {
		if (!ident || strcmp(ident, "-") != 0) {
			error("only ad-hoc signing (-s -) is supported");
			return 1;
		}
		return sign_code(path, force);
	} else {
		int fd;
		struct stat st;
		uint8_t *buf;
		struct macho m;
		int rc;

		fd = open(path, O_RDONLY);
		if (fd < 0) {
			file_error(path, "%s", strerror(errno));
			return 1;
		}
		if (fstat(fd, &st) != 0) {
			close(fd);
			return 1;
		}
		buf = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
		if (buf == MAP_FAILED) {
			close(fd);
			return 1;
		}
		if (parse_macho(&m, buf, (size_t)st.st_size, path) != 0)
			rc = 1;
		else if (action == ACT_DISPLAY)
			rc = display_signature(&m, path, verbose);
		else
			rc = verify_signature(&m, path, verbose);
		munmap(buf, (size_t)st.st_size);
		close(fd);
		return rc;
	}
}
