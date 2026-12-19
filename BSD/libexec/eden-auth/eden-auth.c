/* SPDX-License-Identifier: MPL-2.0
 *
 * eden-auth — local password verification & atomic password update helper
 * for EdenOS (shared by loginwindow, System Settings -> Users, and CLI).
 *
 * Links against EdenOS CommonCrypto (CCKeyDerivationPBKDF / CC_SHA512 /
 * CCRandomGenerateBytes) and libSystem crypt(3). Honors EdenOS FREEDOM
 * policy (standard UNIX user/root auth, zero TCC/Gatekeeper/SIP gates).
 */

#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonRandom.h>

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEFAULT_EDEN_PASSWD   "/etc/eden-passwd"
#define FALLBACK_MASTER_PASSWD "/etc/master.passwd"

#define PBKDF2_PREFIX         "$pbkdf2-sha512$"
#define PBKDF2_ITERATIONS     100000U
#define PBKDF2_SALT_BYTES     16U
#define PBKDF2_DK_BYTES       32U

/* Constant-time byte comparison to prevent timing side-channels. */
static bool
ct_memeq(const void *a, const void *b, size_t n)
{
	const volatile uint8_t *pa = (const volatile uint8_t *)a;
	const volatile uint8_t *pb = (const volatile uint8_t *)b;
	uint8_t diff = 0;

	for (size_t i = 0; i < n; i++) {
		diff |= (uint8_t)(pa[i] ^ pb[i]);
	}
	return diff == 0;
}

static void
bytes_to_hex(const uint8_t *src, size_t n, char *dst)
{
	static const char hex[] = "0123456789abcdef";
	for (size_t i = 0; i < n; i++) {
		dst[i * 2]     = hex[(src[i] >> 4) & 0x0f];
		dst[i * 2 + 1] = hex[src[i] & 0x0f];
	}
	dst[n * 2] = '\0';
}

static int
hex_nibble(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static bool
hex_to_bytes(const char *hex, uint8_t *out, size_t max_out, size_t *out_len)
{
	size_t slen = strlen(hex);
	if (slen == 0 || (slen % 2) != 0 || (slen / 2) > max_out) {
		return false;
	}
	for (size_t i = 0; i < slen / 2; i++) {
		int hi = hex_nibble(hex[i * 2]);
		int lo = hex_nibble(hex[i * 2 + 1]);
		if (hi < 0 || lo < 0) {
			return false;
		}
		out[i] = (uint8_t)((hi << 4) | lo);
	}
	*out_len = slen / 2;
	return true;
}

static void
secure_zero(void *p, size_t n)
{
	volatile uint8_t *vp = (volatile uint8_t *)p;
	while (n--) {
		*vp++ = 0;
	}
}

/* Format: $pbkdf2-sha512$<iterations>$<hex-salt>$<hex-dk> */
static bool
verify_pbkdf2_sha512(const char *password, const char *stored)
{
	const char *p = stored + strlen(PBKDF2_PREFIX);
	char *endp = NULL;
	unsigned long iters = strtoul(p, &endp, 10);
	if (endp == p || *endp != '$' || iters < 1000UL || iters > 10000000UL) {
		return false;
	}
	const char *salt_start = endp + 1;
	const char *salt_end = strchr(salt_start, '$');
	if (salt_end == NULL || salt_end == salt_start) {
		return false;
	}
	const char *dk_hex = salt_end + 1;

	char salt_hex[129];
	size_t salt_hex_len = (size_t)(salt_end - salt_start);
	if (salt_hex_len >= sizeof(salt_hex)) {
		return false;
	}
	memcpy(salt_hex, salt_start, salt_hex_len);
	salt_hex[salt_hex_len] = '\0';

	uint8_t salt[64];
	uint8_t expected_dk[64];
	uint8_t derived_dk[64];
	size_t salt_len = 0, expected_len = 0;

	if (!hex_to_bytes(salt_hex, salt, sizeof(salt), &salt_len)) {
		return false;
	}
	if (!hex_to_bytes(dk_hex, expected_dk, sizeof(expected_dk), &expected_len)) {
		return false;
	}
	if (expected_len == 0 || expected_len > sizeof(derived_dk)) {
		return false;
	}

	int rc = CCKeyDerivationPBKDF(
	    kCCPBKDF2,
	    password, strlen(password),
	    salt, salt_len,
	    kCCPRFHmacAlgSHA512,
	    (uint)iters,
	    derived_dk, expected_len);
	if (rc != kCCSuccess) {
		secure_zero(derived_dk, sizeof(derived_dk));
		return false;
	}
	bool ok = ct_memeq(derived_dk, expected_dk, expected_len);
	secure_zero(derived_dk, sizeof(derived_dk));
	return ok;
}

static bool
verify_password_hash(const char *password, const char *stored)
{
	if (password == NULL || password[0] == '\0' || stored == NULL || stored[0] == '\0') {
		return false;
	}
	/* Locked / disabled account markers */
	if (stored[0] == '*' || stored[0] == '!') {
		return false;
	}
	if (strncmp(stored, PBKDF2_PREFIX, strlen(PBKDF2_PREFIX)) == 0) {
		return verify_pbkdf2_sha512(password, stored);
	}
	/* Legacy crypt(3) hash (e.g. DES / SHA-crypt in /etc/eden-passwd or /etc/master.passwd) */
	const char *computed = crypt(password, stored);
	if (computed == NULL) {
		return false;
	}
	size_t slen = strlen(stored);
	size_t clen = strlen(computed);
	if (slen == 0 || slen != clen) {
		return false;
	}
	return ct_memeq(computed, stored, slen);
}

static bool
make_pbkdf2_hash(const char *password, char *out, size_t out_cap)
{
	uint8_t salt[PBKDF2_SALT_BYTES];
	uint8_t dk[PBKDF2_DK_BYTES];
	char salt_hex[PBKDF2_SALT_BYTES * 2 + 1];
	char dk_hex[PBKDF2_DK_BYTES * 2 + 1];

	if (CCRandomGenerateBytes(salt, sizeof(salt)) != kCCSuccess) {
		return false;
	}
	if (CCKeyDerivationPBKDF(
	    kCCPBKDF2,
	    password, strlen(password),
	    salt, sizeof(salt),
	    kCCPRFHmacAlgSHA512,
	    PBKDF2_ITERATIONS,
	    dk, sizeof(dk)) != kCCSuccess) {
		secure_zero(dk, sizeof(dk));
		return false;
	}
	bytes_to_hex(salt, sizeof(salt), salt_hex);
	bytes_to_hex(dk, sizeof(dk), dk_hex);
	secure_zero(dk, sizeof(dk));

	int n = snprintf(out, out_cap, "%s%u$%s$%s",
	    PBKDF2_PREFIX, PBKDF2_ITERATIONS, salt_hex, dk_hex);
	return (n > 0 && (size_t)n < out_cap);
}

/* Looks up `user` in a colon-delimited passwd/master.passwd file and extracts field 2 (hash). */
static bool
lookup_hash_in_file(const char *path, const char *user, char *hash_out, size_t hash_cap)
{
	FILE *fp = fopen(path, "r");
	if (fp == NULL) {
		return false;
	}
	char line[2048];
	size_t ulen = strlen(user);
	bool found = false;

	while (fgets(line, sizeof(line), fp) != NULL) {
		if (line[0] == '#' || line[0] == '\n' || line[0] == '\0') {
			continue;
		}
		if (strncmp(line, user, ulen) == 0 && line[ulen] == ':') {
			const char *hstart = line + ulen + 1;
			const char *hend = strchr(hstart, ':');
			if (hend == NULL) {
				hend = hstart + strcspn(hstart, "\r\n");
			}
			size_t hlen = (size_t)(hend - hstart);
			if (hlen < hash_cap) {
				memcpy(hash_out, hstart, hlen);
				hash_out[hlen] = '\0';
				found = true;
			}
			break;
		}
	}
	fclose(fp);
	return found;
}

static bool
read_password_stdin(char *buf, size_t cap)
{
	if (fgets(buf, (int)cap, stdin) == NULL) {
		return false;
	}
	size_t len = strlen(buf);
	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
		buf[--len] = '\0';
	}
	return len > 0;
}

static int
do_set_password(const char *passwd_path, const char *user, const char *new_password)
{
	if (geteuid() != 0) {
		fprintf(stderr, "eden-auth: --set-password requires root privileges\n");
		return EPERM;
	}
	if (user == NULL || user[0] == '\0' || strchr(user, ':') != NULL || strchr(user, '\n') != NULL) {
		fprintf(stderr, "eden-auth: invalid username\n");
		return EINVAL;
	}
	if (new_password == NULL || new_password[0] == '\0') {
		fprintf(stderr, "eden-auth: password cannot be empty\n");
		return EINVAL;
	}

	char new_hash[512];
	if (!make_pbkdf2_hash(new_password, new_hash, sizeof(new_hash))) {
		fprintf(stderr, "eden-auth: failed to derive password hash\n");
		return EIO;
	}

	/* Preserve existing permissions/ownership if target exists, else default 0600 root:wheel. */
	struct stat st;
	bool has_existing = (stat(passwd_path, &st) == 0);
	mode_t target_mode = has_existing ? (st.st_mode & 07777) : 0600;
	uid_t target_uid = has_existing ? st.st_uid : 0;
	gid_t target_gid = has_existing ? st.st_gid : 0;

	/* Create atomic temp file in the same directory as passwd_path. */
	char tmp_path[1024];
	const char *slash = strrchr(passwd_path, '/');
	if (slash != NULL) {
		size_t dir_len = (size_t)(slash - passwd_path);
		if (dir_len == 0) {
			snprintf(tmp_path, sizeof(tmp_path), "/.eden-passwd.XXXXXX");
		} else {
			snprintf(tmp_path, sizeof(tmp_path), "%.*s/.eden-passwd.XXXXXX", (int)dir_len, passwd_path);
		}
	} else {
		snprintf(tmp_path, sizeof(tmp_path), ".eden-passwd.XXXXXX");
	}

	int tfd = mkstemp(tmp_path);
	if (tfd < 0) {
		fprintf(stderr, "eden-auth: mkstemp(%s) failed: %s\n", tmp_path, strerror(errno));
		return errno;
	}
	FILE *out = fdopen(tfd, "w");
	if (out == NULL) {
		int e = errno;
		close(tfd);
		unlink(tmp_path);
		return e;
	}

	bool updated = false;
	size_t ulen = strlen(user);
	FILE *in = fopen(passwd_path, "r");
	if (in != NULL) {
		char line[2048];
		while (fgets(line, sizeof(line), in) != NULL) {
			if (!updated && strncmp(line, user, ulen) == 0 && line[ulen] == ':') {
				const char *hstart = line + ulen + 1;
				const char *rest = strchr(hstart, ':');
				if (rest != NULL) {
					fprintf(out, "%s:%s%s", user, new_hash, rest);
					/* Ensure trailing newline */
					size_t rlen = strlen(rest);
					if (rlen == 0 || rest[rlen - 1] != '\n') {
						fputc('\n', out);
					}
				} else {
					fprintf(out, "%s:%s:501:20::0:0:%s:/var/root:/bin/zsh\n",
					    user, new_hash, user);
				}
				updated = true;
			} else {
				fputs(line, out);
			}
		}
		fclose(in);
	}

	if (!updated) {
		fprintf(out, "%s:%s:501:20::0:0:%s:/var/root:/bin/zsh\n",
		    user, new_hash, user);
	}

	if (fflush(out) != 0 || ferror(out)) {
		int e = errno ? errno : EIO;
		fclose(out);
		unlink(tmp_path);
		return e;
	}
	(void)fchmod(fileno(out), target_mode);
	(void)fchown(fileno(out), target_uid, target_gid);
	(void)fsync(fileno(out));
	if (fclose(out) != 0) {
		int e = errno;
		unlink(tmp_path);
		return e;
	}

	if (rename(tmp_path, passwd_path) != 0) {
		int e = errno;
		unlink(tmp_path);
		fprintf(stderr, "eden-auth: rename failed: %s\n", strerror(e));
		return e;
	}
	return 0;
}

static void
usage(void)
{
	fprintf(stderr,
	    "usage: eden-auth [--passwd-file <path>] [--password <pw>] <username>\n"
	    "       eden-auth [--passwd-file <path>] [--password <pw>] --set-password <username>\n");
}

int
main(int argc, char *argv[])
{
	const char *passwd_path = DEFAULT_EDEN_PASSWD;
	const char *cli_password = NULL;
	const char *username = NULL;
	bool set_password = false;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--set-password") == 0 && i + 1 < argc) {
			set_password = true;
			username = argv[++i];
		} else if (strcmp(argv[i], "--verify") == 0 && i + 1 < argc) {
			set_password = false;
			username = argv[++i];
		} else if (strcmp(argv[i], "--password") == 0 && i + 1 < argc) {
			cli_password = argv[++i];
		} else if (strcmp(argv[i], "--passwd-file") == 0 && i + 1 < argc) {
			passwd_path = argv[++i];
		} else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
			usage();
			return 0;
		} else if (argv[i][0] != '-' && username == NULL) {
			username = argv[i];
		} else {
			usage();
			return 2;
		}
	}

	if (username == NULL || username[0] == '\0') {
		usage();
		return 2;
	}

	char pwbuf[512];
	const char *password = cli_password;
	if (password == NULL) {
		if (!read_password_stdin(pwbuf, sizeof(pwbuf))) {
			secure_zero(pwbuf, sizeof(pwbuf));
			return 1;
		}
		password = pwbuf;
	}

	int rc;
	if (set_password) {
		rc = do_set_password(passwd_path, username, password);
	} else {
		char stored_hash[512];
		bool found = lookup_hash_in_file(passwd_path, username, stored_hash, sizeof(stored_hash));
		if (!found && strcmp(passwd_path, DEFAULT_EDEN_PASSWD) == 0) {
			found = lookup_hash_in_file(FALLBACK_MASTER_PASSWD, username, stored_hash, sizeof(stored_hash));
		}
		if (!found) {
			rc = 1;
		} else {
			rc = verify_password_hash(password, stored_hash) ? 0 : 1;
		}
		secure_zero(stored_hash, sizeof(stored_hash));
	}

	secure_zero(pwbuf, sizeof(pwbuf));
	return rc;
}
