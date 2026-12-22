// SPDX-License-Identifier: MPL-2.0
// C18-xpc: differential probe for libxpc + libdispatch vs macOS host.
// Prints normalized `C18 <check> <detail>` lines; host output pinned in C18-xpc.host.txt.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <dns_sd.h>
extern unsigned int qos_class_main(void);
extern unsigned int qos_class_self(void);
#include <dlfcn.h>
extern uint64_t dispatch_time_from_nsec(uint64_t nsec);
extern const char *xpc_type_get_name(xpc_type_t type);


#if defined(__has_include) && __has_include(<os/workgroup.h>)
#include <os/workgroup.h>
typedef os_workgroup_t c18_wg_t;
typedef os_workgroup_join_token_t c18_wg_token_p_t;
#define C18_WG_TOKEN_TYPE os_workgroup_join_token_s
#else
typedef void *c18_wg_t;
typedef struct c18_wg_token_s { uint32_t sig; char opaque[36]; } c18_wg_token_t;
typedef c18_wg_token_t *c18_wg_token_p_t;
#define C18_WG_TOKEN_TYPE c18_wg_token_t
extern c18_wg_t os_workgroup_parallel_create(const char *name, void *attr);
extern int os_workgroup_join(c18_wg_t wg, c18_wg_token_p_t token_out);
extern void os_workgroup_leave(c18_wg_t wg, c18_wg_token_p_t token);
extern void os_workgroup_cancel(c18_wg_t wg);
extern int os_workgroup_testcancel(c18_wg_t wg);
extern int os_workgroup_copy_port(c18_wg_t wg, unsigned int *port_out);
extern int os_workgroup_max_parallel_threads(c18_wg_t wg, void *attr);
#endif

static void normptrs(char *s) {
    for (char *p = s; (p = strstr(p, "0x")) != NULL; ) {
        char *e = p + 2;
        while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f')) e++;
        if (e > p + 2) { memmove(p + 5, e, strlen(e) + 1); memcpy(p, "0xPTR", 5); p += 5; } else p += 2;
    }
}
static void desc(const char *tag, xpc_object_t o) {
    char *s = o ? xpc_copy_description(o) : NULL;
    if (s) normptrs(s);
    printf("C18 desc %s type=%s desc=%s\n", tag, o ? xpc_type_get_name(xpc_get_type(o)) : "(null)",
           s ? s : "(null)");
    free(s);
    fflush(stdout);
}
static void eq(long long a, long long b, const char *t) { printf("C18 %s %s\n", t, a == b ? "PASS" : "FAIL"); }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    // --- object types + copy_description shapes (values only, no pointers) ---
    xpc_object_t b0 = xpc_bool_create(false), b1 = xpc_bool_create(true);
    xpc_object_t i64 = xpc_int64_create(-42), u64 = xpc_uint64_create(18446744073709551615ULL);
    xpc_object_t dbl = xpc_double_create(3.25), dblnan = xpc_double_create(NAN);
    xpc_object_t dat = xpc_data_create("hello", 5);
    xpc_object_t str = xpc_string_create("ravyn");
    xpc_object_t uuid_o = xpc_uuid_create((const uint8_t[]){1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16});
    int nfd = open("/dev/null", O_RDONLY);
    xpc_object_t fd_o = xpc_fd_create(nfd);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_array_append_value(arr, xpc_int64_create(7));
    xpc_array_append_value(arr, xpc_string_create("two"));
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(d, "name", "ravyn");
    xpc_dictionary_set_int64(d, "n", -9);
    xpc_dictionary_set_uint64(d, "big", 1234567890123ULL);
    xpc_dictionary_set_double(d, "pi", 3.5);
    xpc_dictionary_set_bool(d, "flag", true);
    xpc_dictionary_set_data(d, "blob", "abc", 3);
    xpc_dictionary_set_value(d, "arr", arr);
    desc("bool_false", b0); desc("bool_true", b1); desc("int64", i64); desc("uint64", u64);
    desc("double", dbl); desc("data", dat); desc("string", str); desc("uuid", uuid_o);
    desc("fd0", fd_o); desc("array", arr); desc("dict", d);
    // error object descriptions via XPC_ERROR_* globals
    if (XPC_ERROR_CONNECTION_INVALID) desc("err_conn_invalid", XPC_ERROR_CONNECTION_INVALID);
    if (XPC_ERROR_CONNECTION_INTERRUPTED) desc("err_conn_interrupted", XPC_ERROR_CONNECTION_INTERRUPTED);
    if (XPC_ERROR_TERMINATION_IMMINENT) desc("err_term_imminent", XPC_ERROR_TERMINATION_IMMINENT);

    // --- round trips / accessors ---
    printf("C18 bool0=%lld bool1=%lld i64=%lld u64=%llu dbl=%.2f str=%s\n",
           (long long)xpc_bool_get_value(b0), (long long)xpc_bool_get_value(b1),
           (long long)xpc_int64_get_value(i64), (unsigned long long)xpc_uint64_get_value(u64),
           xpc_double_get_value(dbl), xpc_string_get_string_ptr(str));
    printf("C18 u64max_str=%s datalen=%zu uuid0=%u dlen=%zu\n",
           ({ static char buf[32]; snprintf(buf,sizeof buf,"%llu",(unsigned long long)xpc_uint64_get_value(u64)); buf; }),
           xpc_data_get_length(dat), xpc_uuid_get_bytes(uuid_o)[0], ({ size_t _l=0; (void)xpc_dictionary_get_data(d,"blob",&_l); _l; }));
    printf("C18 dict name=%s n=%lld big=%llu pi=%.1f flag=%lld arr_count=%zu arr1=%s\n",
           xpc_dictionary_get_string(d,"name"), (long long)xpc_dictionary_get_int64(d,"n"),
           (unsigned long long)xpc_dictionary_get_uint64(d,"big"), xpc_dictionary_get_double(d,"pi"),
           (long long)xpc_dictionary_get_bool(d,"flag"), xpc_array_get_count(xpc_dictionary_get_value(d,"arr")),
           xpc_array_get_string(xpc_array_get_value(xpc_dictionary_get_value(d,"arr"),0) ? xpc_dictionary_get_value(d,"arr") : arr, 1));
    printf("C18 dict_missing_str=%p dict_missing_int=%lld has=%lld has_missing=%lld\n",
           (void*)xpc_dictionary_get_string(d,"nope"), (long long)xpc_dictionary_get_int64(d,"nope"),
           (long long)xpc_dictionary_get_bool(d,"flag"), (long long)xpc_dictionary_get_bool(d,"nope"));
    // equality / hash sanity
    xpc_object_t b1b = xpc_bool_create(true);
    printf("C18 bool_eq=%d bool_ne=%d int_eq=%d\n",
           xpc_equal(b1, b1b), xpc_equal(b1, b0), xpc_equal(xpc_int64_create(-42), i64));
    // dictionary apply count
    __block size_t cnt = 0; __block int saw_name = 0;
    xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) { cnt++; if (strcmp(k,"name")==0) saw_name=1; (void)v; return true; });
    printf("C18 dict_apply_count=%zu saw_name=%d\n", cnt, saw_name);
    // array apply
    __block size_t acnt = 0;
    xpc_array_apply(arr, ^bool(size_t i, xpc_object_t v) { acnt++; (void)i; (void)v; return true; });
    printf("C18 array_apply_count=%zu\n", acnt);
    // wrong-type getters (host returns 0/NULL, must not crash)
    printf("C18 wrongtype int_of_str=%lld str_of_int=%p bool_of_str=%lld\n",
           (long long)xpc_int64_get_value(str), (void*)xpc_string_get_string_ptr(i64),
           (long long)xpc_bool_get_value(str));
    printf("C18 type_names bool=%s int64=%s uint64=%s double=%s data=%s string=%s uuid=%s fd=%s dict=%s array=%s\n",
           xpc_type_get_name(xpc_get_type(b1)), xpc_type_get_name(xpc_get_type(i64)),
           xpc_type_get_name(xpc_get_type(u64)), xpc_type_get_name(xpc_get_type(dbl)),
           xpc_type_get_name(xpc_get_type(dat)), xpc_type_get_name(xpc_get_type(str)),
           xpc_type_get_name(xpc_get_type(uuid_o)), xpc_type_get_name(xpc_get_type(fd_o)),
           xpc_type_get_name(xpc_get_type(d)), xpc_type_get_name(xpc_get_type(arr)));

    // --- anonymous listener: echo server with reply + error event path ---
    dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
    xpc_connection_t listener = xpc_connection_create(NULL, q);
    printf("C18 anon_listener %s\n", listener ? "created" : "NULL");
    __block int server_got = 0, server_replied = 0, client_reply = 0, client_err = 0;
    // Proper echo: use connection from endpoint embedded in a dict is complex; instead
    // do the standard pattern: handler receives new connections via listener event handler
    // receiving peer connections. Anonymous listener event handler receives peer connections
    // as dictionary-typed? Actually new connections arrive as XPC_TYPE_CONNECTION events.
    // Re-set handler correctly (first set above replaced).
    if (listener) {
        xpc_connection_set_event_handler(listener, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_ERROR) return;
            if (xpc_get_type(ev) == XPC_TYPE_CONNECTION) {
                xpc_connection_t peer = ev;
                xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
                    if (xpc_get_type(msg) == XPC_TYPE_ERROR) return;
                    if (xpc_get_type(msg) == XPC_TYPE_DICTIONARY) {
                        server_got = 1;
                        const char *m = xpc_dictionary_get_string(msg, "msg");
                        xpc_object_t rep = xpc_dictionary_create_reply(msg);
                        xpc_dictionary_set_string(rep, "echo", m ? m : "(none)");
                        xpc_dictionary_set_int64(rep, "n", xpc_dictionary_get_int64(msg, "n") + 1);
                        xpc_connection_send_message(peer, rep);
                        server_replied = 1;
                    }
                });
                xpc_connection_resume(peer);
            }
        });
        xpc_connection_resume(listener);
        xpc_object_t ep = xpc_endpoint_create(listener);
        printf("C18 endpoint %s type=%s\n", ep ? "created" : "NULL", ep ? xpc_type_get_name(xpc_get_type(ep)) : "-");
        xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
        printf("C18 client_from_endpoint %s\n", client ? "created" : "NULL");
        if (client) {
            xpc_connection_set_event_handler(client, ^(xpc_object_t ev) {
                if (xpc_get_type(ev) == XPC_TYPE_ERROR) { client_err = 1; return; }
                if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                    printf("C18 client_reply echo=%s n=%lld\n",
                           xpc_dictionary_get_string(ev, "echo") ?: "(null)",
                           (long long)xpc_dictionary_get_int64(ev, "n"));
                    client_reply = 1;
                }
            });
            xpc_connection_resume(client);
            xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
            xpc_dictionary_set_string(msg, "msg", "hello-xpc");
            xpc_dictionary_set_int64(msg, "n", 41);
            // single send via send_with_reply (reply correlation path)
            xpc_connection_send_message_with_reply(client, msg, q, ^(xpc_object_t rep) {
                if (xpc_get_type(rep) == XPC_TYPE_DICTIONARY)
                    printf("C18 client_sendreply echo=%s n=%lld\n",
                           xpc_dictionary_get_string(rep, "echo") ?: "(null)",
                           (long long)xpc_dictionary_get_int64(rep, "n"));
                else if (xpc_get_type(rep) == XPC_TYPE_ERROR)
                    { char *ds=xpc_copy_description(rep); if(ds) normptrs(ds); printf("C18 client_sendreply ERROR %s\n", ds?ds:"(null)"); free(ds); }
            });
        }
        // give async handlers time
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.8 * NSEC_PER_SEC)), q, ^{ dispatch_semaphore_signal(sem); });
        dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
        printf("C18 anon server_got=%d server_replied=%d client_reply=%d client_err=%d\n",
               server_got, server_replied, client_reply, client_err);
    }

    // --- Mach service lookup: nonexistent service must yield error event, not crash ---
    __block int mach_err = 0, mach_other = 0;
    xpc_connection_t ms = xpc_connection_create_mach_service("com.apple.c18.nonexistent.service", q,
        XPC_CONNECTION_MACH_SERVICE_PRIVILEGED);
    printf("C18 machsvc_create %s\n", ms ? "created" : "NULL");
    if (ms) {
        xpc_connection_set_event_handler(ms, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
                mach_err = 1;
                { char *ds=xpc_copy_description(ev); if(ds) normptrs(ds); printf("C18 machsvc_event %s\n", ds?ds:"(null)"); free(ds); }
            } else mach_other = 1;
        });
        xpc_connection_resume(ms);
        dispatch_semaphore_t s2 = dispatch_semaphore_create(0);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.5 * NSEC_PER_SEC)), q, ^{ dispatch_semaphore_signal(s2); });
        dispatch_semaphore_wait(s2, DISPATCH_TIME_FOREVER);
        printf("C18 machsvc err=%d other=%d\n", mach_err, mach_other);
    }

    // --- libdispatch: queues, QoS, sync, barrier, apply, once, semaphore, group, timer source, data ---
    dispatch_queue_t defq = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
    printf("C18 qos_default=%d userinit=%d userint=%d bg=%d util=%d\n",
           (int)dispatch_get_global_queue(QOS_CLASS_DEFAULT,0) != 0,
           (int)dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0) != 0,
           (int)dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0) != 0,
           (int)dispatch_get_global_queue(QOS_CLASS_BACKGROUND,0) != 0,
           (int)dispatch_get_global_queue(QOS_CLASS_UTILITY,0) != 0);
    __block long syncval = 0;
    dispatch_sync(defq, ^{ syncval = 99; });
    eq(syncval, 99, "dispatch_sync");
    dispatch_queue_t serial = dispatch_queue_create("c18.serial", NULL);
    __block int order_ok = 1; __block int last = 0;
    for (int i = 1; i <= 5; i++) {
        int v = i;
        dispatch_async(serial, ^{ if (v != last + 1) order_ok = 0; last = v; });
    }
    dispatch_sync(serial, ^{});
    printf("C18 serial_order %s last=%d\n", order_ok ? "PASS" : "FAIL", last);
    // barrier on concurrent queue
    dispatch_queue_t conc = dispatch_queue_create("c18.conc", DISPATCH_QUEUE_CONCURRENT);
    __block int bval = 0;
    dispatch_async(conc, ^{ usleep(20000); bval = 1; });
    dispatch_barrier_async(conc, ^{ bval = 2; });
    dispatch_async(conc, ^{ if (bval != 2) bval = -1; });
    dispatch_sync(conc, ^{});
    eq(bval, 2, "barrier");
    // apply
    __block int apply_count = 0;
    dispatch_apply(10, defq, ^(size_t i) { (void)i; __sync_fetch_and_add(&apply_count, 1); });
    eq(apply_count, 10, "apply");
    // once
    static dispatch_once_t once_tok; __block int once_count = 0;
    for (int i = 0; i < 3; i++) dispatch_once(&once_tok, ^{ once_count++; });
    eq(once_count, 1, "once");
    // semaphore + group
    dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
    dispatch_group_t grp = dispatch_group_create();
    dispatch_group_async(grp, defq, ^{ usleep(10000); dispatch_semaphore_signal(sem2); });
    long tw = dispatch_semaphore_wait(sem2, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)));
    long gw = dispatch_group_wait(grp, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)));
    printf("C18 sem_wait=%ld group_wait=%ld\n", tw, gw);
    // timer source
    __block int timer_fires = 0;
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, defq);
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.05 * NSEC_PER_SEC)),
                              (uint64_t)(0.05 * NSEC_PER_SEC), 0);
    dispatch_source_set_event_handler(timer, ^{ timer_fires++; });
    dispatch_resume(timer);
    dispatch_semaphore_t s3 = dispatch_semaphore_create(0);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.35 * NSEC_PER_SEC)), defq, ^{ dispatch_semaphore_signal(s3); });
    dispatch_semaphore_wait(s3, DISPATCH_TIME_FOREVER);
    printf("C18 timer_fires=%s\n", timer_fires >= 3 ? "PASS" : "FAIL");
    dispatch_source_cancel(timer);
    // time conversions: to_nsec traps on host for absolute times (verified separately);
    // check presence via dlsym + from_nsec monotonicity instead of calling it.
    void *sym_to = dlsym(RTLD_DEFAULT, "dispatch_time_to_nsec");
    void *sym_tos = dlsym(RTLD_DEFAULT, "dispatch_time_to_nsecs");
    void *sym_from = dlsym(RTLD_DEFAULT, "dispatch_time_from_nsec");
    printf("C18 time_syms to_nsec=%d to_nsecs=%d from_nsec=%d\n", sym_to!=NULL, sym_tos!=NULL, sym_from!=NULL);
    uint64_t f1 = dispatch_time_from_nsec(1000000);
    printf("C18 from_nsec_callable %s\n", f1 != UINT64_MAX ? "PASS" : "FAIL");
    uint64_t rt = dispatch_walltime(NULL, 0);
    printf("C18 walltime %s\n", rt > 0 ? "PASS" : "FAIL");
    // data object
    dispatch_data_t dd = dispatch_data_create("abcd", 4, defq, NULL);
    printf("C18 dispatch_data size=%zu empty=%d\n", (size_t)dispatch_data_get_size(dd),
           dispatch_data_get_size(dd) == 0);
    // QoS class of queues (effective)
    unsigned relp = 0;
    printf("C18 qos_class_main=%u userinit=%u\n",
           (unsigned)dispatch_queue_get_qos_class(dispatch_get_main_queue(), &relp),
           (unsigned)dispatch_queue_get_qos_class(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), &relp));
    // os_workgroup core (host-verified semantics in C18 doc)
    {
        c18_wg_t wg = os_workgroup_parallel_create("c18wg", NULL);
        C18_WG_TOKEN_TYPE tok;
        unsigned int wgport = 0;
        int rc_join = wg ? os_workgroup_join(wg, &tok) : -1;
        int rc_copy = wg ? os_workgroup_copy_port(wg, &wgport) : -1;
        int par = wg ? os_workgroup_max_parallel_threads(wg, NULL) : 0;
        printf("C18 wg created=%d join=%d testcancel0=%d copy_port=%d port_zero=%d maxpar_positive=%d\n",
               wg != NULL, rc_join, wg ? os_workgroup_testcancel(wg) : -1, rc_copy,
               wgport == 0, par > 0);
        if (wg) os_workgroup_leave(wg, &tok);
        if (wg) os_workgroup_cancel(wg);
        printf("C18 wg testcancel1=%d join_after_cancel=%d\n",
               wg ? os_workgroup_testcancel(wg) : -1, wg ? os_workgroup_join(wg, &tok) : -1);
    }
    printf("C18 qos_main_self main=%u self=%u\n", qos_class_main(), qos_class_self());
    {
        DNSServiceRef ref = NULL;
        DNSServiceErrorType drc = DNSServiceCreateConnection(&ref);
        printf("C18 dnssd_create_rc=%d ref=%d\n", (int)drc, ref != NULL);
        if (ref) DNSServiceRefDeallocate(ref);
        void *h = dlopen("libdns_services.dylib", RTLD_NOW | RTLD_GLOBAL);
        printf("C18 libdns_present dlopen=%d create=%d retain=%d\n",
               h != NULL, h && dlsym(h, "dnssd_getaddrinfo_create") != NULL,
               h && dlsym(h, "dnssd_retain") != NULL);
    }
    printf("C18 DONE\n");
    return 0;
}
