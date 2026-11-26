/* D7 batch-5 host/guest parity probe (libsystem_sandbox + libxpc SPIs). */
#include <stdio.h>
#include <stddef.h>
#include <unistd.h>
#include <xpc/xpc.h>

extern const unsigned long SANDBOX_CHECK_NOFOLLOW;
extern char *sandbox_container_path_for_pid(int);
extern int sandbox_extension_consume(const char *);
extern void sandbox_note(const char *, const char *, ...);
extern void *xpc_get_service_identifier_for_token(void *);
extern void *xpc_create_from_serialization(const void *, size_t, void *);
extern void *xpc_create_from_plist_with_string_cache(void *, void *);
extern void *xpc_pipe_create_from_port(unsigned int);

int
main(void)
{
	void *p;
	xpc_object_t d;

	setbuf(stdout, NULL);

	printf("D7:sandbox_nofollow=0x%lx\n", SANDBOX_CHECK_NOFOLLOW);
	printf("D7:container_path_sentinel=%d\n",
	    sandbox_container_path_for_pid((int)getpid()) == (char *)-1);
	printf("D7:extension_consume=%d\n",
	    sandbox_extension_consume("com.d7.nonexistent"));
	sandbox_note("d7probe5", "note");
	printf("D7:sandbox_note ok=1\n");

	printf("D7:service_identifier_null=%d\n",
	    xpc_get_service_identifier_for_token(NULL) == NULL);
	xpc_set_event_stream_handler("com.d7.stream", NULL, NULL);
	printf("D7:set_event_stream_handler ok=1\n");
	printf("D7:create_from_serialization_null=%d\n",
	    xpc_create_from_serialization(NULL, 0, NULL) == NULL);
	printf("D7:create_from_plist_null=%d\n",
	    xpc_create_from_plist_with_string_cache(NULL, NULL) == NULL);
	p = xpc_pipe_create_from_port(0);
	printf("D7:pipe_create_from_port_nonnull=%d\n", p != NULL);

	d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_fd(d, "fd", 3);
	printf("D7:dictionary_set_fd ok=1\n");

	printf("D7:PROBE5-DONE\n");
	return 0;
}
