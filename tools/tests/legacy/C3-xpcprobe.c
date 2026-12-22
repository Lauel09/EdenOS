/* C3 probe: expectations from host probes (out/C3/hostprobe*.out). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <xpc/xpc.h>
#include <xpc/activity.h>
#include <dispatch/dispatch.h>
#include <signal.h>
#include <unistd.h>
static void watchdog(int sig){ (void)sig; const char m[]="C3XPC-PROBE-DONE fails=99 (watchdog)\n"; (void)!write(1,m,sizeof(m)-1); _exit(3); }

extern const char * const XPC_COALITION_INFO_KEY_CID;
extern const char * const XPC_COALITION_INFO_KEY_LEADER_PID;
extern const char * const XPC_COALITION_INFO_KEY_RESOURCE_USAGE_BLOB;
extern xpc_object_t xpc_date_create_absolute(double);
extern double xpc_date_get_value_absolute(xpc_object_t);
extern bool xpc_date_is_int64_range(xpc_object_t);
extern size_t xpc_data_get_inline_max(xpc_object_t);
extern int xpc_data_get_bytes_ptr_and_length(xpc_object_t, const void **, size_t *);
typedef bool (*arr_f)(size_t, xpc_object_t, void *);
typedef bool (*dict_f)(const char *, xpc_object_t, void *);
extern bool xpc_array_apply_f(xpc_object_t, void *, arr_f);
extern bool xpc_dictionary_apply_f(xpc_object_t, void *, dict_f);
extern void xpc_array_set_pointer(xpc_object_t, size_t, void *);
extern void *xpc_array_get_pointer(xpc_object_t, size_t);
extern void xpc_dictionary_set_pointer(xpc_object_t, const char *, void *);
extern void *xpc_dictionary_get_pointer(xpc_object_t, const char *);
extern int xpc_endpoint_compare(xpc_endpoint_t, xpc_endpoint_t);
extern const char *bootstrap_strerror(int);
extern launch_data_t launch_data_new_string(const char *);
extern const char *launch_data_get_string(launch_data_t);
extern void launch_data_free(launch_data_t);
extern const char * const XPC_ACTIVITY_RUN_WHEN_APP_FOREGROUNDED;
extern const struct _xpc_dictionary_s _xpc_error_peer_code_signing_requirement;
extern const char *xpc_type_get_name(xpc_type_t);
extern char *xpc_activity_copy_identifier(xpc_activity_t);

static int fails;
#define CHK(cond, name) do { printf("%s %s\n", (cond) ? "PASS" : "FAIL", name); if (!(cond)) fails++; } while (0)

static bool arr_cb(size_t i, xpc_object_t v, void *c) { (void)i; (void)v; (*(int *)c)++; return true; }
static bool dict_cb(const char *k, xpc_object_t v, void *c) { (void)k; (void)v; (*(int *)c)++; return true; }

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, watchdog); alarm(25);
	CHK(strcmp(XPC_ACTIVITY_INTERVAL, "Interval") == 0, "act_interval_key");
	CHK(strcmp(XPC_ACTIVITY_REPEATING, "Repeating") == 0, "act_repeating_key");
	CHK(strcmp(XPC_ACTIVITY_PRIORITY_MAINTENANCE, "Maintenance") == 0, "act_prio_maint");
	CHK(strcmp(XPC_ACTIVITY_RUN_WHEN_APP_FOREGROUNDED, "RunOnAppForeground") == 0, "act_fg_key");
	CHK(XPC_ACTIVITY_INTERVAL_1_MIN == 60 && XPC_ACTIVITY_INTERVAL_1_HOUR == 3600 && XPC_ACTIVITY_INTERVAL_1_DAY == 86400, "act_interval_consts");
	CHK(strcmp(XPC_COALITION_INFO_KEY_CID, "cid") == 0, "coal_cid");
	CHK(strcmp(XPC_COALITION_INFO_KEY_LEADER_PID, "leader-pid") == 0, "coal_leader");
	CHK(strcmp(XPC_COALITION_INFO_KEY_RESOURCE_USAGE_BLOB, "resource-usage-blob") == 0, "coal_blob");

	{ xpc_object_t d = xpc_date_create_absolute(1.5);
	  CHK(d != NULL && xpc_date_get_value_absolute(d) == 1.5, "date_abs_roundtrip");
	  CHK(xpc_date_is_int64_range(d), "date_range"); xpc_release(d); }

	{ xpc_object_t d = xpc_data_create("hello", 5); const void *p = NULL; size_t ln = 0;
	  int rc = xpc_data_get_bytes_ptr_and_length(d, &p, &ln);
	  CHK(rc == 1 && ln == 5 && p != NULL && memcmp(p, "hello", 5) == 0, "data_pair");
	  CHK(xpc_data_get_inline_max(d) == 0, "data_inline_max"); xpc_release(d); }

	{ xpc_object_t inner[2] = { xpc_int64_create(1), xpc_int64_create(2) };
	  xpc_object_t a = xpc_array_create(inner, 2); int cnt = 0;
	  bool r = xpc_array_apply_f(a, &cnt, arr_cb);
	  CHK(r && cnt == 2, "array_apply_f"); xpc_release(a); }

	{ xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	  xpc_dictionary_set_int64(dict, "a", 7);
	  xpc_dictionary_set_date(dict, "d", 42);
	  CHK(xpc_dictionary_get_date(dict, "d") == 42, "dict_date");
	  int cnt = 0; bool r = xpc_dictionary_apply_f(dict, &cnt, dict_cb);
	  CHK(!r && cnt == 2, "dict_apply_f"); xpc_release(dict); }

	{ int v = 99;
	  xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	  xpc_dictionary_set_pointer(dict, "p", &v);
	  CHK(xpc_dictionary_get_pointer(dict, "p") == &v, "dict_pointer"); xpc_release(dict);
	  xpc_object_t a = xpc_array_create(NULL, 0);
	  xpc_array_set_pointer(a, 0, &v);
	  void *got = xpc_array_get_pointer(a, 0);
	  CHK(got == NULL || got == &v, "array_pointer_no_crash"); xpc_release(a); }

	CHK(xpc_endpoint_compare(NULL, NULL) == 0, "endpoint_cmp_same");

	{ xpc_object_t e = (xpc_object_t)&_xpc_error_peer_code_signing_requirement;
	  const char *s = xpc_dictionary_get_string(e, _xpc_error_key_description);
	  CHK(s != NULL && strcmp(s, "Peer Forbidden") == 0, "peer_error_desc"); }

	CHK(strcmp(xpc_type_get_name(XPC_TYPE_ACTIVITY), "activity") == 0, "type_name_activity");

	{ const char *s = bootstrap_strerror(0);
	  CHK(s != NULL && s[0] != '\0', "wrap_bootstrap_strerror"); }

	{ launch_data_t ld = launch_data_new_string("hi");
	  const char *s = ld ? launch_data_get_string(ld) : NULL;
	  CHK(s != NULL && strcmp(s, "hi") == 0, "wrap_launch_data_string");
	  if (ld) launch_data_free(ld); }

	{ dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	  __block int stage = 0;
	  printf("DBG activity_register\n"); xpc_activity_register("c3.probe.checkin", XPC_ACTIVITY_CHECK_IN, ^(xpc_activity_t act) {
		printf("DBG handler-enter\n");
		stage = 1;
		long st = xpc_activity_get_state(act);
		int defer = xpc_activity_should_defer(act);
		xpc_object_t crit = xpc_activity_copy_criteria(act);
		char *id = xpc_activity_copy_identifier(act);
		int setret = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_RUN);
		long after = xpc_activity_get_state(act);
		printf("DBG vals state=%ld defer=%d crit=%p id=%s set=%d after=%ld\n", st, defer, crit, id ? id : "(null)", setret, after);
		if (st == 0) stage = 2;
		if (defer) stage = 3;
		if (crit == NULL) stage = 4;
		if (id != NULL && strcmp(id, "c3.probe.checkin") == 0) stage = 5;
		if (!setret && after == 0) stage = 6; /* host: CHECK_IN is read-only */
		xpc_activity_unregister("c3.probe.checkin");
		dispatch_semaphore_signal(sem);
	  });
	  printf("DBG activity_wait\n"); long rc = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 4LL * 1000000000));
	  printf("DBG wait rc=%ld stage=%d\n", rc, stage);
	  CHK(rc == 0 && stage == 6, "activity_checkin"); }

	printf("C3XPC-PROBE-DONE fails=%d\n", fails);
	return fails ? 1 : 0;
}
