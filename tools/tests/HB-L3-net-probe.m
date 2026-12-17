/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <Network/Network.h>
#import <Security/Security.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("%s PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("%s FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static void test_path_monitor(void) {
    dispatch_queue_t q = dispatch_queue_create("hb.l3.path", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block nw_path_status_t status = nw_path_status_invalid;
    __block BOOL has_v4 = NO;
    __block int if_count = 0;
    nw_path_monitor_t mon = nw_path_monitor_create();
    nw_path_monitor_set_queue(mon, q);
    nw_path_monitor_set_update_handler(mon, ^(nw_path_t path) {
        status = nw_path_get_status(path);
        has_v4 = nw_path_has_ipv4(path);
        nw_path_enumerate_interfaces(path, ^bool(nw_interface_t iface) {
            if (nw_interface_get_name(iface)) if_count++;
            return true;
        });
        dispatch_semaphore_signal(sem);
    });
    nw_path_monitor_start(mon);
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    nw_path_monitor_cancel(mon);
    char detail[128];
    snprintf(detail, sizeof(detail), "status=%d ipv4=%d ifaces=%d", (int)status, (int)has_v4, if_count);
    check("NW-PATH-MONITOR", status == nw_path_status_satisfied && has_v4 && if_count >= 1, detail);
}

static void test_nw_tcp_roundtrip(void) {
    dispatch_queue_t q = dispatch_queue_create("hb.l3.tcp", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t ready_sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t done_sem = dispatch_semaphore_create(0);
    __block uint16_t port = 0;
    char *echoed = calloc(1, 64);

    nw_parameters_t params = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_listener_t listener = nw_listener_create(params);
    nw_listener_set_queue(listener, q);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t state, nw_error_t err) {
        (void)err;
        if (state == nw_listener_state_ready) {
            port = nw_listener_get_port(listener);
            dispatch_semaphore_signal(ready_sem);
        }
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t srv) {
        nw_connection_set_queue(srv, q);
        nw_connection_set_state_changed_handler(srv, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive(srv, 1, 64, ^(dispatch_data_t content, nw_content_context_t ctx, bool complete, nw_error_t rerr) {
                    (void)ctx; (void)complete; (void)rerr;
                    if (content) {
                        const char *pong = "EDEN-TCP-PONG";
                        dispatch_data_t d = dispatch_data_create(pong, strlen(pong), q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
                        nw_connection_send(srv, d, NW_CONNECTION_FINAL_MESSAGE_CONTEXT, true, ^(nw_error_t serr) {
                            (void)serr;
                            nw_connection_cancel(srv);
                        });
                    }
                });
            }
        });
        nw_connection_start(srv);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(ready_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));

    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%u", (unsigned)port);
    nw_endpoint_t ep = nw_endpoint_create_host("127.0.0.1", pstr);
    nw_connection_t cli = nw_connection_create(ep, params);
    nw_connection_set_queue(cli, q);
    nw_connection_set_state_changed_handler(cli, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) {
            const char *ping = "EDEN-TCP-PING";
            dispatch_data_t d = dispatch_data_create(ping, strlen(ping), q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(cli, d, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) {
                (void)serr;
                nw_connection_receive(cli, 1, 64, ^(dispatch_data_t content, nw_content_context_t ctx, bool complete, nw_error_t rerr) {
                    (void)ctx; (void)complete; (void)rerr;
                    if (content) {
                        dispatch_data_apply(content, ^bool(dispatch_data_t r, size_t off, const void *buf, size_t sz) {
                            (void)r; (void)off;
                            size_t cp = sz < 63 ? sz : 63;
                            memcpy(echoed, buf, cp);
                            echoed[cp] = 0;
                            return false;
                        });
                    }
                    dispatch_semaphore_signal(done_sem);
                });
            });
        }
    });
    nw_connection_start(cli);
    dispatch_semaphore_wait(done_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    nw_connection_cancel(cli);
    nw_listener_cancel(listener);
    check("NW-TCP-ROUNDTRIP", strcmp(echoed, "EDEN-TCP-PONG") == 0, echoed);
}

static void test_nw_udp_roundtrip(void) {
    dispatch_queue_t q = dispatch_queue_create("hb.l3.udp", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t ready_sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t done_sem = dispatch_semaphore_create(0);
    __block uint16_t port = 0;
    char *echoed = calloc(1, 64);

    nw_parameters_t params = nw_parameters_create_secure_udp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_listener_t listener = nw_listener_create(params);
    nw_listener_set_queue(listener, q);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t state, nw_error_t err) {
        (void)err;
        if (state == nw_listener_state_ready) {
            port = nw_listener_get_port(listener);
            dispatch_semaphore_signal(ready_sem);
        }
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t srv) {
        nw_connection_set_queue(srv, q);
        nw_connection_set_state_changed_handler(srv, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive_message(srv, ^(dispatch_data_t content, nw_content_context_t ctx, bool complete, nw_error_t rerr) {
                    (void)ctx; (void)complete; (void)rerr;
                    if (content) {
                        const char *pong = "EDEN-UDP-PONG";
                        dispatch_data_t d = dispatch_data_create(pong, strlen(pong), q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
                        nw_connection_send(srv, d, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t serr) {
                            (void)serr;
                        });
                    }
                });
            }
        });
        nw_connection_start(srv);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(ready_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));

    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%u", (unsigned)port);
    nw_endpoint_t ep = nw_endpoint_create_host("127.0.0.1", pstr);
    nw_connection_t cli = nw_connection_create(ep, params);
    nw_connection_set_queue(cli, q);
    nw_connection_set_state_changed_handler(cli, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) {
            const char *ping = "EDEN-UDP-PING";
            dispatch_data_t d = dispatch_data_create(ping, strlen(ping), q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(cli, d, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t serr) {
                (void)serr;
                nw_connection_receive_message(cli, ^(dispatch_data_t content, nw_content_context_t ctx, bool complete, nw_error_t rerr) {
                    (void)ctx; (void)complete; (void)rerr;
                    if (content) {
                        dispatch_data_apply(content, ^bool(dispatch_data_t r, size_t off, const void *buf, size_t sz) {
                            (void)r; (void)off;
                            size_t cp = sz < 63 ? sz : 63;
                            memcpy(echoed, buf, cp);
                            echoed[cp] = 0;
                            return false;
                        });
                    }
                    dispatch_semaphore_signal(done_sem);
                });
            });
        }
    });
    nw_connection_start(cli);
    dispatch_semaphore_wait(done_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    nw_connection_cancel(cli);
    nw_listener_cancel(listener);
    check("NW-UDP-ROUNDTRIP", strcmp(echoed, "EDEN-UDP-PONG") == 0, echoed);
}

static void test_nw_tls13(const char *port_valid, const char *port_untrusted) {
    dispatch_queue_t q = dispatch_queue_create("hb.l3.tls", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char *buf_out = calloc(1, 256);
    __block uint16_t tls_ver = 0;

    nw_parameters_t params = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DEFAULT_CONFIGURATION, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_endpoint_t ep = nw_endpoint_create_host("localhost", port_valid);
    nw_connection_t conn = nw_connection_create(ep, params);
    nw_connection_set_queue(conn, q);
    nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) {
            nw_protocol_metadata_t meta = nw_connection_copy_protocol_metadata(conn, nw_protocol_copy_tls_definition());
            if (meta) {
                sec_protocol_metadata_t sm = nw_tls_copy_sec_protocol_metadata(meta);
                if (sm) tls_ver = sec_protocol_metadata_get_negotiated_tls_protocol_version(sm);
            }
            const char *req = "GET /nw HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
            dispatch_data_t d = dispatch_data_create(req, strlen(req), q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(conn, d, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) {
                (void)serr;
                nw_connection_receive(conn, 1, 255, ^(dispatch_data_t content, nw_content_context_t ctx, bool complete, nw_error_t rerr) {
                    (void)ctx; (void)complete; (void)rerr;
                    if (content) {
                        dispatch_data_apply(content, ^bool(dispatch_data_t r, size_t off, const void *b, size_t sz) {
                            (void)r; (void)off;
                            size_t cp = sz < 255 ? sz : 255;
                            memcpy(buf_out, b, cp);
                            buf_out[cp] = 0;
                            return false;
                        });
                    }
                    dispatch_semaphore_signal(sem);
                });
            });
        } else if (st == nw_connection_state_failed) {
            dispatch_semaphore_signal(sem);
        }
    });
    nw_connection_start(conn);
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
    nw_connection_cancel(conn);

    char detail[128];
    snprintf(detail, sizeof(detail), "tls_ver=0x%04x body_ok=%d", tls_ver, strstr(buf_out, "EDEN-TLS13-OK") != NULL);
    check("NW-TLS13-ROUNDTRIP", tls_ver == 0x0304 && strstr(buf_out, "EDEN-TLS13-OK") != NULL, detail);

    /* Reject untrusted cert via nw_connection */
    dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
    __block nw_connection_state_t bad_state = nw_connection_state_invalid;
    __block nw_error_domain_t bad_dom = nw_error_domain_invalid;
    __block int32_t bad_code = 0;
    nw_endpoint_t ep2 = nw_endpoint_create_host("localhost", port_untrusted);
    nw_connection_t conn2 = nw_connection_create(ep2, params);
    nw_connection_set_queue(conn2, q);
    nw_connection_set_state_changed_handler(conn2, ^(nw_connection_state_t st, nw_error_t err) {
        if (st == nw_connection_state_failed || st == nw_connection_state_ready) {
            bad_state = st;
            if (err) {
                bad_dom = nw_error_get_error_domain(err);
                bad_code = nw_error_get_error_code(err);
            }
            dispatch_semaphore_signal(sem2);
        }
    });
    nw_connection_start(conn2);
    dispatch_semaphore_wait(sem2, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
    nw_connection_cancel(conn2);
    snprintf(detail, sizeof(detail), "state=%d dom=%d code=%d", (int)bad_state, (int)bad_dom, (int)bad_code);
    check("NW-TLS13-REJECT-UNTRUSTED", bad_state == nw_connection_state_failed && bad_dom == nw_error_domain_tls, detail);
}

static void test_urlsession_case(const char *label, NSString *urlStr, NSInteger expectStatus, NSInteger expectErrCode) {
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block NSInteger status = 0;
    __block NSInteger errCode = 0;
    __block NSString *bodyStr = @"";
    NSURL *url = [NSURL URLWithString:urlStr];
    NSURLSessionDataTask *task = [[NSURLSession sharedSession] dataTaskWithURL:url
        completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
                status = [(NSHTTPURLResponse *)response statusCode];
            }
            if (error) errCode = [error code];
            if (data) bodyStr = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: @"";
            dispatch_semaphore_signal(sem);
        }];
    [task resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 20LL * NSEC_PER_SEC));
    char detail[160];
    snprintf(detail, sizeof(detail), "status=%ld err=%ld len=%lu", (long)status, (long)errCode, (unsigned long)[bodyStr length]);
    if (expectStatus > 0) {
        check(label, status == expectStatus && errCode == 0 && [bodyStr length] > 0, detail);
    } else {
        check(label, errCode == expectErrCode, detail);
    }
}

static void test_cfnetwork_case(const char *label, const char *urlC, CFIndex expectStatus, CFIndex expectErrCode) {
    void *h = dlopen("/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork", RTLD_LAZY | RTLD_LOCAL);
    if (!h) { check(label, NO, "dlopen CFNetwork failed"); return; }
    typedef void *(*create_req_fn)(CFAllocatorRef, CFStringRef, CFURLRef, CFStringRef);
    typedef CFReadStreamRef (*create_stream_fn)(CFAllocatorRef, void *);
    typedef CFIndex (*status_fn)(void *);
    create_req_fn p_req = dlsym(h, "CFHTTPMessageCreateRequest");
    create_stream_fn p_stream = dlsym(h, "CFReadStreamCreateForHTTPRequest");
    status_fn p_status = dlsym(h, "CFHTTPMessageGetResponseStatusCode");
    CFStringRef *p_v11 = dlsym(h, "kCFHTTPVersion1_1");
    CFStringRef *p_hdrkey = dlsym(h, "kCFStreamPropertyHTTPResponseHeader");
    if (!p_req || !p_stream || !p_status || !p_v11 || !p_hdrkey) {
        check(label, NO, "CFNetwork symbols missing");
        return;
    }
    CFStringRef ustr = CFStringCreateWithCString(kCFAllocatorDefault, urlC, kCFStringEncodingUTF8);
    CFURLRef cfurl = CFURLCreateWithString(kCFAllocatorDefault, ustr, NULL);
    void *msg = p_req(kCFAllocatorDefault, CFSTR("GET"), cfurl, *p_v11);
    CFReadStreamRef rs = p_stream(kCFAllocatorDefault, msg);
    Boolean opened = CFReadStreamOpen(rs);
    CFIndex gotStatus = 0;
    CFIndex gotErr = 0;
    uint8_t rbuf[256] = {0};
    CFIndex rlen = 0;
    if (opened) {
        rlen = CFReadStreamRead(rs, rbuf, sizeof(rbuf) - 1);
        void *rhdr = (void *)CFReadStreamCopyProperty(rs, *p_hdrkey);
        if (rhdr) {
            gotStatus = p_status(rhdr);
            CFRelease(rhdr);
        }
    } else {
        CFErrorRef cerr = CFReadStreamCopyError(rs);
        if (cerr) {
            gotErr = CFErrorGetCode(cerr);
            CFRelease(cerr);
        }
    }
    CFReadStreamClose(rs);
    CFRelease(rs);
    CFRelease(msg);
    CFRelease(cfurl);
    CFRelease(ustr);
    char detail[160];
    snprintf(detail, sizeof(detail), "opened=%d status=%ld err=%ld rlen=%ld", (int)opened, (long)gotStatus, (long)gotErr, (long)rlen);
    if (expectStatus > 0) {
        check(label, opened && gotStatus == expectStatus && rlen > 0, detail);
    } else {
        check(label, !opened && gotErr == expectErrCode, detail);
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 5) {
            fprintf(stderr, "usage: %s <p_valid> <p_wrong> <p_expired> <p_untrusted> [live_url]\n", argv[0]);
            return 2;
        }
        const char *p_valid = argv[1];
        const char *p_wrong = argv[2];
        const char *p_expired = argv[3];
        const char *p_untrusted = argv[4];
        const char *live_url = (argc >= 6) ? argv[5] : "https://example.com/";

        test_path_monitor();
        test_nw_tcp_roundtrip();
        test_nw_udp_roundtrip();
        test_nw_tls13(p_valid, p_untrusted);

        NSString *uValid = [NSString stringWithFormat:@"https://localhost:%s/", p_valid];
        NSString *uWrong = [NSString stringWithFormat:@"https://localhost:%s/", p_wrong];
        NSString *uExpired = [NSString stringWithFormat:@"https://localhost:%s/", p_expired];
        NSString *uUntrusted = [NSString stringWithFormat:@"https://localhost:%s/", p_untrusted];

        test_urlsession_case("NSURLSESSION-VALID", uValid, 200, 0);
        test_urlsession_case("NSURLSESSION-WRONGHOST-REJECT", uWrong, 0, NSURLErrorServerCertificateUntrusted);
        test_urlsession_case("NSURLSESSION-EXPIRED-REJECT", uExpired, 0, NSURLErrorServerCertificateHasBadDate);
        test_urlsession_case("NSURLSESSION-UNTRUSTED-REJECT", uUntrusted, 0, NSURLErrorServerCertificateHasUnknownRoot);

        test_cfnetwork_case("CFNETWORK-VALID", [uValid UTF8String], 200, 0);
        test_cfnetwork_case("CFNETWORK-WRONGHOST-REJECT", [uWrong UTF8String], 0, -1202);
        test_cfnetwork_case("CFNETWORK-EXPIRED-REJECT", [uExpired UTF8String], 0, -1201);
        test_cfnetwork_case("CFNETWORK-UNTRUSTED-REJECT", [uUntrusted UTF8String], 0, -1203);

        test_urlsession_case("LIVE-HTTPS-FETCH", [NSString stringWithUTF8String:live_url], 200, 0);

        if (g_fails == 0) {
            printf("HB-L3-NET-GATE ALL-PASS\n");
            return 0;
        }
        printf("HB-L3-NET-GATE FAIL count=%d\n", g_fails);
        return 1;
    }
}
