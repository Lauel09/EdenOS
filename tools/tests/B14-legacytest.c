// SPDX-License-Identifier: MPL-2.0
/*
 * B14 in-guest diagnostic: exercise the two client paths to launchd.
 *
 *   B14-legacytest lookup   bootstrap_look_up of com.apple.launchd.peruser.0
 *   B14-legacytest getjobs  legacy launch_msg(GETJOBS)
 *   B14-legacytest submit   legacy launch_msg(SubmitJob, RunAtLoad sleep job)
 *   B14-legacytest xpcjobs  xpc_pipe_create_from_port(bootstrap_port) +
 *                           xpc_pipe_routine({"GetJobs": null})
 *
 * Prints B14LT lines so the serial log shows exactly which layer answers.
 */
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

typedef xpc_object_t xpc_pipe_t;
extern xpc_pipe_t xpc_pipe_create_from_port(mach_port_t port, uint64_t flags);
extern int xpc_pipe_routine(xpc_pipe_t pipe, xpc_object_t msg, xpc_object_t *reply);

#include "launch.h"

static launch_data_t
mkjob(const char *label)
{
	launch_data_t job = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
	launch_data_t args = launch_data_alloc(LAUNCH_DATA_ARRAY);

	launch_data_dict_insert(job, launch_data_new_string(label), LAUNCH_JOBKEY_LABEL);
	launch_data_array_set_index(args, launch_data_new_string("/bin/sleep"), 0);
	launch_data_array_set_index(args, launch_data_new_string("60"), 1);
	launch_data_dict_insert(job, args, LAUNCH_JOBKEY_PROGRAMARGUMENTS);
	launch_data_dict_insert(job, launch_data_new_bool(true), LAUNCH_JOBKEY_RUNATLOAD);
	return job;
}

int
main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "lookup";

	printf("B14LT mode=%s uid=%d bootstrap_port=%x\n", mode, getuid(), bootstrap_port);

	if (strcmp(mode, "lookup") == 0) {
		mach_port_t p = MACH_PORT_NULL;
		kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.launchd.peruser.0", &p);
		printf("B14LT lookup peruser.0 kr=%d port=%x\n", kr, p);
		kr = bootstrap_look_up(bootstrap_port, "com.apple.launchd", &p);
		printf("B14LT lookup launchd kr=%d port=%x\n", kr, p);
	} else if (strcmp(mode, "getjobs") == 0) {
		launch_data_t r = launch_msg(launch_data_new_string(LAUNCH_KEY_GETJOBS));
		printf("B14LT getjobs reply=%p type=%d errno=%d\n", (void *)r,
		    r ? (int)launch_data_get_type(r) : -1, errno);
		if (r && launch_data_get_type(r) == LAUNCH_DATA_DICTIONARY)
			printf("B14LT getjobs count=%zu\n", launch_data_dict_get_count(r));
	} else if (strcmp(mode, "submit") == 0) {
		launch_data_t m = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
		launch_data_dict_insert(m, mkjob("com.eden.b14.lt"), LAUNCH_KEY_SUBMITJOB);
		launch_data_t r = launch_msg(m);
		printf("B14LT submit reply=%p type=%d errno=%d\n", (void *)r,
		    r ? (int)launch_data_get_type(r) : -1, errno);
		if (r && launch_data_get_type(r) == LAUNCH_DATA_ERRNO)
			printf("B14LT submit errno=%d\n", launch_data_get_errno(r));
	} else if (strcmp(mode, "xpcjobs") == 0) {
		xpc_pipe_t pipe = xpc_pipe_create_from_port(bootstrap_port, 0);
		xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_object_t reply = NULL;
		xpc_dictionary_set_value(msg, "GetJobs", NULL);
		printf("B14LT xpc pipe=%p\n", (void *)pipe);
		int rc = xpc_pipe_routine(pipe, msg, &reply);
		printf("B14LT xpc rc=%d reply=%p\n", rc, (void *)reply);
		if (reply) {
			char *d = xpc_copy_description(reply);
			printf("B14LT xpc reply %s\n", d);
			free(d);
		}
	}
	return 0;
}
