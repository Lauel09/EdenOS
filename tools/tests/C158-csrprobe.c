/* SPDX-License-Identifier: MPL-2.0 */
/* C158 differential probe: the csrctl answers behind csr_check() and
 * csr_get_active_config().  FREEDOM policy (AGENTS.md) says Eden never
 * enforces SIP/rootless, so the guest permits every valid CSR flag while the
 * macOS host refuses most of them; the host output is the golden and the
 * variants file records each intended FREEDOM difference.  Codes and
 * booleans only: no config value, pid or path is printed. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern int csr_check(uint32_t mask);
extern int csr_get_active_config(uint32_t *config);

#define CSR_ALLOW_UNTRUSTED_KEXTS            (1u << 0)
#define CSR_ALLOW_UNRESTRICTED_FS            (1u << 1)
#define CSR_ALLOW_TASK_FOR_PID              (1u << 2)
#define CSR_ALLOW_KERNEL_DEBUGGER           (1u << 3)
#define CSR_ALLOW_APPLE_INTERNAL            (1u << 4)
#define CSR_ALLOW_UNRESTRICTED_DTRACE       (1u << 5)
#define CSR_ALLOW_UNRESTRICTED_NVRAM        (1u << 6)
#define CSR_ALLOW_DEVICE_CONFIGURATION      (1u << 7)
#define CSR_ALLOW_ANY_RECOVERY_OS           (1u << 8)
#define CSR_ALLOW_UNAPPROVED_KEXTS          (1u << 9)
#define CSR_ALLOW_EXECUTABLE_POLICY_OVERRIDE (1u << 10)

#define CSR_VALID_FLAGS (CSR_ALLOW_UNTRUSTED_KEXTS | \
	CSR_ALLOW_UNRESTRICTED_FS | CSR_ALLOW_TASK_FOR_PID | \
	CSR_ALLOW_KERNEL_DEBUGGER | CSR_ALLOW_APPLE_INTERNAL | \
	CSR_ALLOW_UNRESTRICTED_DTRACE | CSR_ALLOW_UNRESTRICTED_NVRAM | \
	CSR_ALLOW_DEVICE_CONFIGURATION | CSR_ALLOW_ANY_RECOVERY_OS | \
	CSR_ALLOW_UNAPPROVED_KEXTS | CSR_ALLOW_EXECUTABLE_POLICY_OVERRIDE)

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static void
csr_checks(void)
{
	static const struct {
		const char *name;
		uint32_t bit;
	} flags[] = {
		{ "untrusted_kex", CSR_ALLOW_UNTRUSTED_KEXTS },
		{ "fs", CSR_ALLOW_UNRESTRICTED_FS },
		{ "task_for_pid", CSR_ALLOW_TASK_FOR_PID },
		{ "debugger", CSR_ALLOW_KERNEL_DEBUGGER },
		{ "internal", CSR_ALLOW_APPLE_INTERNAL },
		{ "dtrace", CSR_ALLOW_UNRESTRICTED_DTRACE },
		{ "nvram", CSR_ALLOW_UNRESTRICTED_NVRAM },
		{ "device_config", CSR_ALLOW_DEVICE_CONFIGURATION },
		{ "recovery_os", CSR_ALLOW_ANY_RECOVERY_OS },
		{ "unapproved_kex", CSR_ALLOW_UNAPPROVED_KEXTS },
		{ "exec_policy", CSR_ALLOW_EXECUTABLE_POLICY_OVERRIDE },
	};
	uint32_t cfg = 0;
	int rc;

	errno = 0;
	rc = csr_check(0);
	P("csr.zero rc=%d errno=%d", rc, errno);

	for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
		errno = 0;
		rc = csr_check(flags[i].bit);
		P("csr.%s rc=%d errno=%d", flags[i].name, rc, errno);
	}

	errno = 0;
	rc = csr_check(CSR_VALID_FLAGS);
	P("csr.all rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = csr_check(0x80000000u);
	P("csr.invalid rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = csr_get_active_config(&cfg);
	P("csr.get rc=%d errno=%d zero=%d valid=%d all=%d", rc, errno,
	    cfg == 0, (cfg & ~CSR_VALID_FLAGS) == 0, cfg == CSR_VALID_FLAGS);
}

static char **
read_lines(const char *path, int *count)
{
	FILE *f = fopen(path, "r");
	char buf[4096];
	char **v = NULL;
	int n = 0, cap = 0;

	*count = 0;
	if (f == NULL)
		return NULL;
	while (fgets(buf, sizeof(buf), f)) {
		size_t l = strlen(buf);

		while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r'))
			buf[--l] = 0;
		if (n == cap) {
			cap = cap ? cap * 2 : 128;
			v = realloc(v, (size_t)cap * sizeof(*v));
		}
		v[n++] = strdup(buf);
	}
	fclose(f);
	*count = n;
	return v;
}

static size_t
check_name_len(const char *line)
{
	const char *c = strchr(line, ' ');

	return c ? (size_t)(c - line) : strlen(line);
}

static int
match_variant(char **variants, int vcount, const char *golden,
    const char **reason)
{
	for (int i = 0; i < vcount; i++) {
		const char *line = variants[i];
		const char *tab = strchr(line, '\t');
		size_t len = tab ? (size_t)(tab - line) : strlen(line);

		if (strlen(golden) == len && strncmp(golden, line, len) == 0) {
			*reason = tab ? tab + 1 : "no reason";
			return 1;
		}
	}
	return 0;
}

static int
run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c158chk.XXXXXX";
	char outpath[sizeof(tmpl)];
	int tfd, ofd, status = 0, gcount = 0, acount = 0, diffs = 0;
	int vcount = 0, nvariants = 0;
	char **golden, **actual, **variants = NULL;
	pid_t pid;

	golden = read_lines(goldenfile, &gcount);
	if (golden == NULL) {
		P("C158-CHECK FAIL reason=golden-unreadable");
		return 1;
	}
	if (variantsfile != NULL && *variantsfile != '\0') {
		variants = read_lines(variantsfile, &vcount);
		if (variants == NULL) {
			P("C158-CHECK FAIL reason=variants-unreadable file=%s",
			    variantsfile);
			return 1;
		}
	}
	tfd = mkstemp(tmpl);
	if (tfd < 0) {
		P("C158-CHECK FAIL reason=tmp");
		return 1;
	}
	close(tfd);
	snprintf(outpath, sizeof(outpath), "%s", tmpl);
	unlink(outpath);
	ofd = open(outpath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	if (ofd < 0) {
		P("C158-CHECK FAIL reason=out");
		return 1;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		char self[PATH_MAX];
		uint32_t sz = sizeof(self);

		dup2(ofd, 1);
		dup2(ofd, 2);
		if (_NSGetExecutablePath(self, &sz) != 0)
			_exit(127);
		execl(self, self, NULL);
		_exit(127);
	}
	close(ofd);
	waitpid(pid, &status, 0);
	actual = read_lines(outpath, &acount);
	unlink(outpath);
	if (actual == NULL) {
		P("C158-CHECK FAIL reason=no-output");
		return 1;
	}
	int *used = calloc((size_t)acount, sizeof(int));

	for (int i = 0; i < gcount; i++) {
		int hit = -1;

		for (int j = 0; j < acount; j++)
			if (!used[j] && strcmp(golden[i], actual[j]) == 0) {
				hit = j;
				break;
			}
		if (hit >= 0) {
			used[hit] = 1;
			continue;
		}
		const char *reason = NULL;
		if (match_variant(variants, vcount, golden[i], &reason)) {
			size_t nl = check_name_len(golden[i]);
			int vhit = -1;

			for (int j = 0; j < acount; j++)
				if (!used[j] && check_name_len(actual[j]) == nl &&
				    strncmp(actual[j], golden[i], nl) == 0 &&
				    actual[j][nl] == ' ') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C158-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C158-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C158-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C158-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C158-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C158-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C158-CHECK FAIL diffs=%d golden=%d guest=%d", diffs, gcount,
		    acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);

	alarm(5);
	P("C158-BEGIN");
	csr_checks();
	P("C158-END rc=0");
	return 0;
}
