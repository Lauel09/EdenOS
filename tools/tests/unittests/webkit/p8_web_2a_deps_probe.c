/* SPDX-License-Identifier: MPL-2.0
 * p8_web_2a_deps_probe.c -- Dual-arch (arm64 + amd64) runtime probe for
 * P8-WEB-2a WPE WebKit 2.54.5 minimal dependency stack:
 *   (a) GMainLoop + g_timeout_add + GTask thread pool (+ pcre2 GRegex)
 *   (b) GSocket / GUnixFDMessage UNIX socketpair FD passing (WPE IPC transport)
 *   (c) g_tls_backend_get_default() loads glib-networking OpenSSL backend
 *   (d) SoupSession HTTP/1.1 loopback GET roundtrip against local GSocketService
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <glib.h>
#include <gio/gio.h>
#include <gio/gunixfdmessage.h>
#include <libsoup/soup.h>

static const char *kHttpBody = "EDEN-SOUP3-LOOPBACK!\n";
static const char *kFdPayload = "EDEN-WPE-IPC-FD-OK";

typedef struct {
    GMainLoop *loop;
    gboolean timeout_fired;
    gboolean task_ok;
    guint32 task_checksum;
    gboolean http_ok;
    guint http_status;
    char *http_body;
    gsize http_len;
    SoupSession *session;
    GSocketService *service;
    guint16 server_port;
} ProbeCtx;

static void worker_thread_func(GTask *task, gpointer source_object, gpointer task_data,
                               GCancellable *cancellable) {
    (void)source_object;
    (void)task_data;
    (void)cancellable;

    guint32 acc = 2166136261u;
    const char *msg = "WPE-2.54.5-GLIB-GTASK";
    for (size_t i = 0; msg[i] != '\0'; i++) {
        acc ^= (guint32)(unsigned char)msg[i];
        acc *= 16777619u;
    }
    g_task_return_int(task, (gssize)acc);
}

static void on_task_done(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    (void)source_object;
    ProbeCtx *ctx = (ProbeCtx *)user_data;
    GError *err = NULL;
    gssize val = g_task_propagate_int(G_TASK(res), &err);
    if (!err && val != 0) {
        ctx->task_ok = TRUE;
        ctx->task_checksum = (guint32)val;
    }
    if (err) {
        g_error_free(err);
    }
}

static gboolean on_timeout_cb(gpointer user_data) {
    ProbeCtx *ctx = (ProbeCtx *)user_data;
    ctx->timeout_fired = TRUE;
    if (ctx->task_ok && ctx->http_ok) {
        g_main_loop_quit(ctx->loop);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_watchdog_cb(gpointer user_data) {
    ProbeCtx *ctx = (ProbeCtx *)user_data;
    g_main_loop_quit(ctx->loop);
    return G_SOURCE_REMOVE;
}

static gboolean on_incoming_http(GSocketService *service, GSocketConnection *connection,
                                 GObject *source_object, gpointer user_data) {
    (void)service;
    (void)source_object;
    (void)user_data;

    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(connection));

    char req[1024];
    GError *err = NULL;
    gssize n = g_input_stream_read(in, req, sizeof(req) - 1, NULL, &err);
    if (n > 0) {
        req[n] = '\0';
        char resp[512];
        int rlen = snprintf(resp, sizeof(resp),
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/plain\r\n"
                            "Content-Length: %zu\r\n"
                            "Connection: close\r\n"
                            "\r\n%s",
                            strlen(kHttpBody), kHttpBody);
        if (rlen > 0) {
            g_output_stream_write_all(out, resp, (gsize)rlen, NULL, NULL, NULL);
            g_output_stream_flush(out, NULL, NULL);
        }
    }
    if (err) {
        g_error_free(err);
    }
    g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
    return TRUE;
}

static void on_soup_done(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    ProbeCtx *ctx = (ProbeCtx *)user_data;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(source_object), res, &err);
    if (bytes && !err) {
        gsize sz = 0;
        const char *data = (const char *)g_bytes_get_data(bytes, &sz);
        ctx->http_body = g_strndup(data, sz);
        ctx->http_len = sz;
        ctx->http_ok = (sz == strlen(kHttpBody) && memcmp(data, kHttpBody, sz) == 0);
        g_bytes_unref(bytes);
    }
    if (err) {
        fprintf(stderr, "soup error: %s\n", err->message);
        g_error_free(err);
    }
    if (ctx->timeout_fired && ctx->task_ok) {
        g_main_loop_quit(ctx->loop);
    }
}

static gboolean test_pcre2_regex(void) {
    GError *err = NULL;
    GRegex *re = g_regex_new("^WPE-([0-9]+\\.[0-9]+\\.[0-9]+)$", 0, 0, &err);
    if (!re || err) {
        if (err) {
            g_error_free(err);
        }
        return FALSE;
    }
    GMatchInfo *mi = NULL;
    gboolean matched = g_regex_match(re, "WPE-2.54.5", 0, &mi);
    gboolean ver_ok = FALSE;
    if (matched && mi) {
        char *cap = g_match_info_fetch(mi, 1);
        ver_ok = (cap != NULL && strcmp(cap, "2.54.5") == 0);
        g_free(cap);
    }
    if (mi) {
        g_match_info_free(mi);
    }
    g_regex_unref(re);
    return ver_ok;
}

static gboolean test_unix_fd_passing(void) {
    int sv[2] = {-1, -1};
    int pfd[2] = {-1, -1};
    gboolean ok = FALSE;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        return FALSE;
    }
    if (pipe(pfd) != 0) {
        close(sv[0]);
        close(sv[1]);
        return FALSE;
    }

    ssize_t wr = write(pfd[1], kFdPayload, strlen(kFdPayload));
    close(pfd[1]);
    pfd[1] = -1;
    if (wr != (ssize_t)strlen(kFdPayload)) {
        close(pfd[0]);
        close(sv[0]);
        close(sv[1]);
        return FALSE;
    }

    GError *err = NULL;
    GSocket *s_tx = g_socket_new_from_fd(sv[0], &err);
    GSocket *s_rx = s_tx ? g_socket_new_from_fd(sv[1], &err) : NULL;
    if (!s_tx || !s_rx) {
        if (err) {
            g_error_free(err);
        }
        if (s_tx) {
            g_object_unref(s_tx);
        } else {
            close(sv[0]);
        }
        if (s_rx) {
            g_object_unref(s_rx);
        } else {
            close(sv[1]);
        }
        close(pfd[0]);
        return FALSE;
    }

    GUnixFDMessage *fd_msg = G_UNIX_FD_MESSAGE(g_unix_fd_message_new());
    if (g_unix_fd_message_append_fd(fd_msg, pfd[0], &err)) {
        char tag = 'F';
        GOutputVector ovec = {&tag, 1};
        GSocketControlMessage *cmsg = G_SOCKET_CONTROL_MESSAGE(fd_msg);
        gssize sent = g_socket_send_message(s_tx, NULL, &ovec, 1, &cmsg, 1, 0, NULL, &err);
        close(pfd[0]);
        pfd[0] = -1;

        if (sent == 1 && !err) {
            char rtag = 0;
            GInputVector ivec = {&rtag, 1};
            GSocketControlMessage **rx_msgs = NULL;
            gint num_rx = 0;
            gint flags = 0;
            gssize got = g_socket_receive_message(s_rx, NULL, &ivec, 1, &rx_msgs, &num_rx, &flags,
                                                  NULL, &err);
            if (got == 1 && rtag == 'F' && num_rx >= 1 && !err) {
                for (gint i = 0; i < num_rx; i++) {
                    if (G_IS_UNIX_FD_MESSAGE(rx_msgs[i])) {
                        gint n_fds = 0;
                        gint *fds =
                            g_unix_fd_message_steal_fds(G_UNIX_FD_MESSAGE(rx_msgs[i]), &n_fds);
                        if (fds && n_fds >= 1) {
                            char buf[64];
                            memset(buf, 0, sizeof(buf));
                            ssize_t nrd = read(fds[0], buf, sizeof(buf) - 1);
                            if (nrd == (ssize_t)strlen(kFdPayload) &&
                                strcmp(buf, kFdPayload) == 0) {
                                ok = TRUE;
                            }
                            for (gint j = 0; j < n_fds; j++) {
                                close(fds[j]);
                            }
                            g_free(fds);
                        }
                    }
                    g_object_unref(rx_msgs[i]);
                }
                g_free(rx_msgs);
            }
        }
    }

    if (pfd[0] >= 0) {
        close(pfd[0]);
    }
    if (err) {
        g_error_free(err);
    }
    g_object_unref(fd_msg);
    g_object_unref(s_tx);
    g_object_unref(s_rx);
    return ok;
}

int main(void) {
    int fails = 0;

    /* 1. pcre2 via GRegex */
    gboolean pcre2_ok = test_pcre2_regex();
    printf("CHECK pcre2_regex: %s\n", pcre2_ok ? "PASS" : "FAIL");
    if (!pcre2_ok) {
        fails++;
    }

    /* 2. libpsl via libsoup TLD */
    const char *base_dom = soup_tld_get_base_domain("www.webkit.org", NULL);
    gboolean psl_ok = (base_dom != NULL && strcmp(base_dom, "webkit.org") == 0);
    printf("CHECK libpsl_tld: %s (%s)\n", psl_ok ? "PASS" : "FAIL", base_dom ? base_dom : "null");
    if (!psl_ok) {
        fails++;
    }

    /* 3. GIO UNIX socketpair FD passing (WPE IPC transport) */
    gboolean fd_ok = test_unix_fd_passing();
    printf("CHECK gio_unix_fd_pass: %s\n", fd_ok ? "PASS" : "FAIL");
    if (!fd_ok) {
        fails++;
    }

    /* 4. glib-networking OpenSSL TLS backend */
    GTlsBackend *tls = g_tls_backend_get_default();
    gboolean tls_sup = (tls != NULL && g_tls_backend_supports_tls(tls));
    const char *tls_type = tls ? G_OBJECT_TYPE_NAME(tls) : "none";
    gboolean tls_is_openssl = (tls_sup && strcmp(tls_type, "GTlsBackendOpenssl") == 0);
    GTlsDatabase *db = tls ? g_tls_backend_get_default_database(tls) : NULL;
    gboolean tls_db_ok = (db != NULL);
    if (db) {
        g_object_unref(db);
    }
    printf("CHECK tls_backend: %s (type=%s supports_tls=%d db=%d)\n",
           (tls_is_openssl && tls_db_ok) ? "PASS" : "FAIL", tls_type, tls_sup ? 1 : 0,
           tls_db_ok ? 1 : 0);
    if (!tls_is_openssl || !tls_db_ok) {
        fails++;
    }

    /* 5. GMainLoop + g_timeout_add + GTask thread pool + SoupSession HTTP/1.1 loopback GET */
    ProbeCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.loop = g_main_loop_new(NULL, FALSE);

    ctx.service = g_threaded_socket_service_new(4);
    GInetAddress *lo = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress *bind_addr = g_inet_socket_address_new(lo, 0);
    GSocketAddress *eff_addr = NULL;
    GError *err = NULL;

    gboolean bound = g_socket_listener_add_address(G_SOCKET_LISTENER(ctx.service), bind_addr,
                                                   G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP,
                                                   NULL, &eff_addr, &err);
    g_object_unref(lo);
    g_object_unref(bind_addr);

    if (bound && eff_addr && G_IS_INET_SOCKET_ADDRESS(eff_addr)) {
        ctx.server_port = g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(eff_addr));
        g_object_unref(eff_addr);
        g_signal_connect(ctx.service, "run", G_CALLBACK(on_incoming_http), &ctx);
        g_socket_service_start(ctx.service);

        GTask *task = g_task_new(NULL, NULL, on_task_done, &ctx);
        g_task_run_in_thread(task, worker_thread_func);
        g_object_unref(task);

        g_timeout_add(25, on_timeout_cb, &ctx);
        g_timeout_add(10000, on_watchdog_cb, &ctx);

        ctx.session = soup_session_new();
        char url[128];
        snprintf(url, sizeof(url), "%s://%s:%u/eden-probe", "http", "127.0.0.1",
                 (unsigned)ctx.server_port);
        SoupMessage *msg = soup_message_new("GET", url);
        soup_session_send_and_read_async(ctx.session, msg, G_PRIORITY_DEFAULT, NULL, on_soup_done,
                                         &ctx);

        g_main_loop_run(ctx.loop);

        ctx.http_status = soup_message_get_status(msg);
        g_object_unref(msg);
        g_object_unref(ctx.session);
        g_socket_service_stop(ctx.service);
    } else if (err) {
        fprintf(stderr, "bind error: %s\n", err->message);
        g_error_free(err);
    }
    g_object_unref(ctx.service);
    g_main_loop_unref(ctx.loop);

    gboolean loop_task_ok = (ctx.timeout_fired && ctx.task_ok);
    printf("CHECK glib_mainloop_gtask: %s (timeout=%d checksum=0x%08x)\n",
           loop_task_ok ? "PASS" : "FAIL", ctx.timeout_fired ? 1 : 0, ctx.task_checksum);
    if (!loop_task_ok) {
        fails++;
    }

    gboolean soup_ok = (ctx.http_ok && ctx.http_status == 200);
    printf("CHECK libsoup3_loopback: %s (status=%u bytes=%zu)\n", soup_ok ? "PASS" : "FAIL",
           ctx.http_status, ctx.http_len);
    g_free(ctx.http_body);
    if (!soup_ok) {
        fails++;
    }

    printf("CHECK p8_web_2a_fails: %d\n", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}
