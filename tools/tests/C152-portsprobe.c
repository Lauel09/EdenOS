/* SPDX-License-Identifier: MPL-2.0 */
/* C152 differential probe: Mach OOL-ports round-trip through
 * mach_ports_register/mach_ports_lookup.  The host golden pins codes and
 * booleans only - port numbers, counts of rights and addresses stay out.
 * Usage: C152-portsprobe [--check <golden>] */
#include <mach/mach.h>
#include <mach/mach_port.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
emit(FILE *f)
{
	mach_port_t p[4], *out = NULL;
	mach_msg_type_number_t count;
	kern_return_t kr;
	int i, all_null;

	p[0] = mach_task_self();
	p[1] = mach_thread_self();
	p[2] = p[3] = MACH_PORT_NULL;

	kr = mach_ports_register(mach_task_self(), p, 2);
	fprintf(f, "ports.reg2 kr=%d\n", kr);

	count = 0;
	out = NULL;
	kr = mach_ports_lookup(mach_task_self(), &out, &count);
	fprintf(f, "ports.lookup kr=%d eq0=%d eq1=%d null2=%d\n", kr,
	    count > 0 && out[0] == p[0], count > 1 && out[1] == p[1],
	    count > 2 && out[2] == MACH_PORT_NULL);
	if (out != NULL) {
		for (i = 0; i < (int)count; i++) {
			if (MACH_PORT_VALID(out[i])) {
				mach_port_deallocate(mach_task_self(), out[i]);
			}
		}
		vm_deallocate(mach_task_self(), (vm_address_t)out,
		    count * sizeof(*out));
	}

	kr = mach_ports_register(mach_task_self(), p, 4);
	fprintf(f, "ports.reg4 kr=%d\n", kr);

	kr = mach_ports_register(mach_task_self(), NULL, 0);
	fprintf(f, "ports.reg0 kr=%d\n", kr);

	count = 0;
	out = NULL;
	kr = mach_ports_lookup(mach_task_self(), &out, &count);
	all_null = 1;
	for (i = 0; i < (int)count; i++) {
		if (out[i] != MACH_PORT_NULL) {
			all_null = 0;
		}
	}
	fprintf(f, "ports.reset kr=%d all_null=%d\n", kr, all_null);
	if (out != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)out,
		    count * sizeof(*out));
	}

	mach_port_deallocate(mach_task_self(), p[1]);
}

static int
run_check(const char *golden)
{
	char *buf = NULL, *g = NULL;
	size_t len = 0;
	FILE *ms;
	FILE *gf;
	int gcount = 0, diffs = 0;
	char gline[1024];

	ms = open_memstream(&buf, &len);
	if (ms == NULL) {
		printf("C152-CHECK FAIL reason=memstream\n");
		return 1;
	}
	emit(ms);
	fclose(ms);

	gf = fopen(golden, "r");
	if (gf == NULL) {
		printf("C152-CHECK FAIL reason=golden-unreadable\n");
		free(buf);
		return 1;
	}
	g = buf;
	while (fgets(gline, sizeof(gline), gf) != NULL) {
		size_t l = strlen(gline);
		char *nl;

		while (l > 0 && (gline[l - 1] == '\n' || gline[l - 1] == '\r')) {
			gline[--l] = 0;
		}
		gcount++;
		nl = strchr(g, '\n');
		if (nl != NULL) {
			*nl = 0;
		}
		if (strcmp(gline, g) != 0) {
			printf("C152-DIFF n=%d golden=[%s] actual=[%s]\n",
			    gcount, gline, g);
			diffs++;
		}
		g += strlen(g) + (nl != NULL ? 1 : 0);
	}
	fclose(gf);
	free(buf);
	if (diffs == 0 && gcount > 0) {
		printf("C152-CHECK PASS n=%d\n", gcount);
		return 0;
	}
	printf("C152-CHECK FAIL n=%d diffs=%d\n", gcount, diffs);
	return 1;
}

int
main(int argc, char **argv)
{
	if (argc == 3 && strcmp(argv[1], "--check") == 0) {
		return run_check(argv[2]);
	}
	emit(stdout);
	return 0;
}
