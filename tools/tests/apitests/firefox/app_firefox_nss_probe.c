// SPDX-License-Identifier: MPL-2.0
// app_firefox_nss_probe.c -- Differential oracle for APP-FIREFOX-2.
// Exercises unmodified Firefox 162.0.1 NSS/NSPR/TLS crypto & SQLite cert-store
// stack (libmozglue, libnss3, libsoftokn3, libfreebl3) via dlopen:
//   - PR_Init + NSS_InitReadWrite("sql:<tmpdir>") creating cert9.db & key4.db
//   - PK11_GenerateRandom (non-zero, distinct consecutive 32-byte reads)
//   - PK11_HashBuf (SEC_OID_SHA256 against NIST/RFC test vector)
//   - PR_NewTCPSocket IPv4 loopback bind/listen/connect/accept/poll/write/read
//   - SSL_ImportFD + SSL_OptionSet + SSL_VersionRangeSet/Get (TLS 1.2-1.3)
//   - Clean PR_Close + NSS_Shutdown

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *key, int got, int expected) {
    g_checks++;
    if (got != expected) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, got);
}

static void check_bool(const char *key, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
}

// NSPR / NSS / SSL ABI definitions (matching Firefox 162.0.1 / NSS 3.x).
typedef int PRIntn;
typedef int32_t PRInt32;
typedef uint32_t PRUint32;
typedef uint16_t PRUint16;
typedef uint8_t PRUint8;
typedef uint32_t PRIntervalTime;
typedef int PRStatus;
typedef int SECStatus;
typedef void PRFileDesc;

enum {
    PR_SUCCESS = 0,
    PR_FAILURE = -1,
    SECSuccess = 0,
    SECFailure = -1,
    PR_USER_THREAD = 0,
    PR_PRIORITY_NORMAL = 1,
    PR_IpAddrLoopback = 2,
    PR_SockOpt_Reuseaddr = 2,
    PR_POLL_READ = 0x01,
    PR_POLL_WRITE = 0x02,
    SEC_OID_SHA256 = 191,
    SSL_SECURITY = 1,
    SSL_HANDSHAKE_AS_CLIENT = 5,
    SSL_HANDSHAKE_AS_SERVER = 6,
    SSL_VARIANT_STREAM = 0,
    SSL_TLS_1_2 = 0x0303,
    SSL_TLS_1_3 = 0x0304,
};

#define PR_INTERVAL_NO_TIMEOUT ((PRIntervalTime)0xffffffffU)

typedef union PRNetAddr {
    struct {
        PRUint16 family;
        char data[14];
    } raw;
    struct {
        PRUint16 family;
        PRUint16 port;
        PRUint32 ip;
        char pad[8];
    } inet;
    struct {
        PRUint16 family;
        PRUint16 port;
        PRUint32 flowinfo;
        PRUint8 ip[16];
        PRUint32 scope_id;
    } ipv6;
    struct {
        PRUint16 family;
        char path[104];
    } local;
} PRNetAddr;

typedef struct PRSocketOptionData {
    int option;
    union {
        int reuse_addr;
        uint64_t pad[2];
    } value;
} PRSocketOptionData;

typedef struct PRPollDesc {
    PRFileDesc *fd;
    int16_t in_flags;
    int16_t out_flags;
} PRPollDesc;

typedef struct SSLVersionRange {
    PRUint16 min;
    PRUint16 max;
} SSLVersionRange;

typedef void (*fn_PR_Init)(int type, int priority, unsigned int max_ptds);
typedef PRInt32 (*fn_PR_GetError)(void);
typedef PRStatus (*fn_PR_InitializeNetAddr)(int val, PRUint16 port, PRNetAddr *addr);
typedef PRFileDesc *(*fn_PR_NewTCPSocket)(void);
typedef PRStatus (*fn_PR_SetSocketOption)(PRFileDesc *fd, const PRSocketOptionData *data);
typedef PRStatus (*fn_PR_Bind)(PRFileDesc *fd, const PRNetAddr *addr);
typedef PRStatus (*fn_PR_Listen)(PRFileDesc *fd, PRIntn backlog);
typedef PRStatus (*fn_PR_GetSockName)(PRFileDesc *fd, PRNetAddr *addr);
typedef PRStatus (*fn_PR_Connect)(PRFileDesc *fd, const PRNetAddr *addr, PRIntervalTime timeout);
typedef PRFileDesc *(*fn_PR_Accept)(PRFileDesc *fd, PRNetAddr *addr, PRIntervalTime timeout);
typedef PRInt32 (*fn_PR_Poll)(PRPollDesc *pds, PRIntn npds, PRIntervalTime timeout);
typedef PRInt32 (*fn_PR_Write)(PRFileDesc *fd, const void *buf, PRInt32 amount);
typedef PRInt32 (*fn_PR_Read)(PRFileDesc *fd, void *buf, PRInt32 amount);
typedef PRStatus (*fn_PR_Close)(PRFileDesc *fd);
typedef SECStatus (*fn_NSS_InitReadWrite)(const char *configdir);
typedef SECStatus (*fn_NSS_Shutdown)(void);
typedef SECStatus (*fn_PK11_GenerateRandom)(unsigned char *data, int len);
typedef SECStatus (*fn_PK11_HashBuf)(int hash_alg, unsigned char *out, const unsigned char *in,
                                     PRInt32 len);
typedef PRFileDesc *(*fn_SSL_ImportFD)(PRFileDesc *model, PRFileDesc *fd);
typedef SECStatus (*fn_SSL_OptionSet)(PRFileDesc *fd, PRInt32 option, PRIntn on);
typedef SECStatus (*fn_SSL_VersionRangeGetSupported)(int variant, SSLVersionRange *vrange);
typedef SECStatus (*fn_SSL_VersionRangeSet)(PRFileDesc *fd, const SSLVersionRange *vrange);
typedef SECStatus (*fn_SSL_VersionRangeGet)(PRFileDesc *fd, SSLVersionRange *vrange);

typedef struct NssApi {
    fn_PR_Init PR_Init;
    fn_PR_GetError PR_GetError;
    fn_PR_InitializeNetAddr PR_InitializeNetAddr;
    fn_PR_NewTCPSocket PR_NewTCPSocket;
    fn_PR_SetSocketOption PR_SetSocketOption;
    fn_PR_Bind PR_Bind;
    fn_PR_Listen PR_Listen;
    fn_PR_GetSockName PR_GetSockName;
    fn_PR_Connect PR_Connect;
    fn_PR_Accept PR_Accept;
    fn_PR_Poll PR_Poll;
    fn_PR_Write PR_Write;
    fn_PR_Read PR_Read;
    fn_PR_Close PR_Close;
    fn_NSS_InitReadWrite NSS_InitReadWrite;
    fn_NSS_Shutdown NSS_Shutdown;
    fn_PK11_GenerateRandom PK11_GenerateRandom;
    fn_PK11_HashBuf PK11_HashBuf;
    fn_SSL_ImportFD SSL_ImportFD;
    fn_SSL_OptionSet SSL_OptionSet;
    fn_SSL_VersionRangeGetSupported SSL_VersionRangeGetSupported;
    fn_SSL_VersionRangeSet SSL_VersionRangeSet;
    fn_SSL_VersionRangeGet SSL_VersionRangeGet;
} NssApi;

static bool resolve_sym(void *handle, const char *name, void **out_ptr) {
    void *sym = dlsym(handle, name);
    if (sym == NULL) {
        fprintf(stderr, "dlsym(%s) failed: %s\n", name, dlerror());
        return false;
    }
    *out_ptr = sym;
    return true;
}

static bool resolve_all_symbols(void *nss_handle, NssApi *api) {
    bool ok = true;
    ok &= resolve_sym(nss_handle, "PR_Init", (void **)&api->PR_Init);
    ok &= resolve_sym(nss_handle, "PR_GetError", (void **)&api->PR_GetError);
    ok &= resolve_sym(nss_handle, "PR_InitializeNetAddr", (void **)&api->PR_InitializeNetAddr);
    ok &= resolve_sym(nss_handle, "PR_NewTCPSocket", (void **)&api->PR_NewTCPSocket);
    ok &= resolve_sym(nss_handle, "PR_SetSocketOption", (void **)&api->PR_SetSocketOption);
    ok &= resolve_sym(nss_handle, "PR_Bind", (void **)&api->PR_Bind);
    ok &= resolve_sym(nss_handle, "PR_Listen", (void **)&api->PR_Listen);
    ok &= resolve_sym(nss_handle, "PR_GetSockName", (void **)&api->PR_GetSockName);
    ok &= resolve_sym(nss_handle, "PR_Connect", (void **)&api->PR_Connect);
    ok &= resolve_sym(nss_handle, "PR_Accept", (void **)&api->PR_Accept);
    ok &= resolve_sym(nss_handle, "PR_Poll", (void **)&api->PR_Poll);
    ok &= resolve_sym(nss_handle, "PR_Write", (void **)&api->PR_Write);
    ok &= resolve_sym(nss_handle, "PR_Read", (void **)&api->PR_Read);
    ok &= resolve_sym(nss_handle, "PR_Close", (void **)&api->PR_Close);
    ok &= resolve_sym(nss_handle, "NSS_InitReadWrite", (void **)&api->NSS_InitReadWrite);
    ok &= resolve_sym(nss_handle, "NSS_Shutdown", (void **)&api->NSS_Shutdown);
    ok &= resolve_sym(nss_handle, "PK11_GenerateRandom", (void **)&api->PK11_GenerateRandom);
    ok &= resolve_sym(nss_handle, "PK11_HashBuf", (void **)&api->PK11_HashBuf);
    ok &= resolve_sym(nss_handle, "SSL_ImportFD", (void **)&api->SSL_ImportFD);
    ok &= resolve_sym(nss_handle, "SSL_OptionSet", (void **)&api->SSL_OptionSet);
    ok &= resolve_sym(nss_handle, "SSL_VersionRangeGetSupported",
                      (void **)&api->SSL_VersionRangeGetSupported);
    ok &= resolve_sym(nss_handle, "SSL_VersionRangeSet", (void **)&api->SSL_VersionRangeSet);
    ok &= resolve_sym(nss_handle, "SSL_VersionRangeGet", (void **)&api->SSL_VersionRangeGet);
    return ok;
}

static bool file_nonempty(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

static bool buffer_nonzero(const unsigned char *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (buf[i] != 0) {
            return true;
        }
    }
    return false;
}

static void remove_tmpdir_contents(const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (d == NULL) {
        return;
    }
    struct dirent *ent = NULL;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char full[PATH_MAX];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        if (n > 0 && (size_t)n < sizeof(full)) {
            unlink(full);
        }
    }
    closedir(d);
    rmdir(dir_path);
}

static PRInt32 read_exact_nspr(const NssApi *api, PRFileDesc *fd, char *buf, PRInt32 want) {
    PRInt32 got = 0;
    while (got < want) {
        PRPollDesc pfd;
        pfd.fd = fd;
        pfd.in_flags = PR_POLL_READ;
        pfd.out_flags = 0;
        PRInt32 prc = api->PR_Poll(&pfd, 1, 5000);
        if (prc <= 0) {
            return -1;
        }
        PRInt32 n = api->PR_Read(fd, buf + got, want - got);
        if (n <= 0) {
            return -1;
        }
        got += n;
    }
    return got;
}

int main(int argc, char **argv) {
    const char *firefox_dir = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--firefox-dir") == 0 && i + 1 < argc) {
            firefox_dir = argv[++i];
        } else {
            fprintf(stderr, "Usage: %s --firefox-dir <path>\n", argv[0]);
            return 2;
        }
    }
    if (firefox_dir == NULL || firefox_dir[0] == '\0') {
        fprintf(stderr, "Usage: %s --firefox-dir <path>\n", argv[0]);
        return 2;
    }

    char mozglue_path[PATH_MAX];
    char nss3_path[PATH_MAX];
    snprintf(mozglue_path, sizeof(mozglue_path), "%s/libmozglue.dylib", firefox_dir);
    snprintf(nss3_path, sizeof(nss3_path), "%s/libnss3.dylib", firefox_dir);

    void *mozglue_h = dlopen(mozglue_path, RTLD_NOW | RTLD_GLOBAL);
    if (mozglue_h == NULL) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", mozglue_path, dlerror());
    }
    check_bool("dlopen_libmozglue", mozglue_h != NULL);

    void *nss3_h = dlopen(nss3_path, RTLD_NOW | RTLD_GLOBAL);
    if (nss3_h == NULL) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", nss3_path, dlerror());
    }
    check_bool("dlopen_libnss3", nss3_h != NULL);

    NssApi api;
    memset(&api, 0, sizeof(api));
    bool syms_ok = (nss3_h != NULL) && resolve_all_symbols(nss3_h, &api);
    check_bool("nss_symbols_resolved", syms_ok);

    if (!syms_ok) {
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-FIREFOX-2-PROBE-DONE\n");
        fflush(stdout);
        return 1;
    }

    api.PR_Init(PR_USER_THREAD, PR_PRIORITY_NORMAL, 0);

    char tmp_template[] = "/tmp/eden-firefox-nss-XXXXXX";
    char *tmpdir = mkdtemp(tmp_template);
    check_bool("nss_tmpdir_created", tmpdir != NULL);
    if (tmpdir == NULL) {
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-FIREFOX-2-PROBE-DONE\n");
        fflush(stdout);
        return 1;
    }

    char sql_spec[PATH_MAX + 8];
    snprintf(sql_spec, sizeof(sql_spec), "sql:%s", tmpdir);
    SECStatus init_rc = api.NSS_InitReadWrite(sql_spec);
    if (init_rc != SECSuccess) {
        fprintf(stderr, "NSS_InitReadWrite(%s) failed: rc=%d pr_err=%d\n", sql_spec, init_rc,
                api.PR_GetError());
    }
    check_eq_int("nss_init_readwrite_rc", init_rc, SECSuccess);

    char cert9_path[PATH_MAX];
    char key4_path[PATH_MAX];
    snprintf(cert9_path, sizeof(cert9_path), "%s/cert9.db", tmpdir);
    snprintf(key4_path, sizeof(key4_path), "%s/key4.db", tmpdir);
    check_bool("nss_cert9_db_nonempty", file_nonempty(cert9_path));
    check_bool("nss_key4_db_nonempty", file_nonempty(key4_path));

    // PK11_GenerateRandom: two consecutive 32-byte reads must be non-zero and distinct.
    unsigned char rand1[32];
    unsigned char rand2[32];
    memset(rand1, 0, sizeof(rand1));
    memset(rand2, 0, sizeof(rand2));
    SECStatus r1_rc = api.PK11_GenerateRandom(rand1, (int)sizeof(rand1));
    SECStatus r2_rc = api.PK11_GenerateRandom(rand2, (int)sizeof(rand2));
    check_eq_int("pk11_random1_rc", r1_rc, SECSuccess);
    check_eq_int("pk11_random2_rc", r2_rc, SECSuccess);
    check_bool("pk11_random_nonzero",
               buffer_nonzero(rand1, sizeof(rand1)) && buffer_nonzero(rand2, sizeof(rand2)));
    check_bool("pk11_random_distinct", memcmp(rand1, rand2, sizeof(rand1)) != 0);

    // PK11_HashBuf: SHA-256("eden-firefox-https")
    // Expected: 4ffabde2becc0b2b91ba6e5e250404cf6427185190041269c3654f17532ef0ec
    static const unsigned char kExpectedSha256[32] = {
        0x4f, 0xfa, 0xbd, 0xe2, 0xbe, 0xcc, 0x0b, 0x2b, 0x91, 0xba, 0x6e,
        0x5e, 0x25, 0x04, 0x04, 0xcf, 0x64, 0x27, 0x18, 0x51, 0x90, 0x04,
        0x12, 0x69, 0xc3, 0x65, 0x4f, 0x17, 0x53, 0x2e, 0xf0, 0xec,
    };
    const char *hash_input = "eden-firefox-https";
    unsigned char digest[32];
    memset(digest, 0, sizeof(digest));
    SECStatus hash_rc = api.PK11_HashBuf(SEC_OID_SHA256, digest, (const unsigned char *)hash_input,
                                         (PRInt32)strlen(hash_input));
    check_eq_int("pk11_sha256_rc", hash_rc, SECSuccess);
    check_bool("pk11_sha256_vector_match", memcmp(digest, kExpectedSha256, sizeof(digest)) == 0);

    // NSPR IPv4 loopback TCP socket bind/listen/connect/accept + echo.
    PRFileDesc *srv_fd = api.PR_NewTCPSocket();
    PRFileDesc *cli_fd = api.PR_NewTCPSocket();
    PRFileDesc *acc_fd = NULL;
    check_bool("nspr_tcp_sockets_created", srv_fd != NULL && cli_fd != NULL);

    bool tcp_connected = false;
    bool tcp_echo_ok = false;
    if (srv_fd != NULL && cli_fd != NULL) {
        PRSocketOptionData opt;
        memset(&opt, 0, sizeof(opt));
        opt.option = PR_SockOpt_Reuseaddr;
        opt.value.reuse_addr = 1;
        api.PR_SetSocketOption(srv_fd, &opt);

        PRNetAddr srv_addr;
        memset(&srv_addr, 0, sizeof(srv_addr));
        api.PR_InitializeNetAddr(PR_IpAddrLoopback, 0, &srv_addr);

        PRStatus bind_rc = api.PR_Bind(srv_fd, &srv_addr);
        if (bind_rc != PR_SUCCESS) {
            fprintf(stderr, "PR_Bind failed: rc=%d pr_err=%d errno=%d (%s) family=%u ip=0x%08x\n",
                    bind_rc, api.PR_GetError(), errno, strerror(errno),
                    (unsigned)srv_addr.inet.family, (unsigned)srv_addr.inet.ip);
        }
        PRStatus listen_rc = (bind_rc == PR_SUCCESS) ? api.PR_Listen(srv_fd, 4) : PR_FAILURE;
        PRNetAddr bound_addr;
        memset(&bound_addr, 0, sizeof(bound_addr));
        PRStatus name_rc =
            (listen_rc == PR_SUCCESS) ? api.PR_GetSockName(srv_fd, &bound_addr) : PR_FAILURE;

        check_eq_int("nspr_tcp_bind_rc", bind_rc, PR_SUCCESS);
        check_eq_int("nspr_tcp_listen_rc", listen_rc, PR_SUCCESS);
        check_bool("nspr_tcp_bound_port_nonzero",
                   name_rc == PR_SUCCESS && bound_addr.inet.port != 0);

        if (name_rc == PR_SUCCESS && bound_addr.inet.port != 0) {
            PRStatus conn_rc = api.PR_Connect(cli_fd, &bound_addr, PR_INTERVAL_NO_TIMEOUT);
            check_eq_int("nspr_tcp_connect_rc", conn_rc, PR_SUCCESS);

            PRPollDesc lpfd;
            lpfd.fd = srv_fd;
            lpfd.in_flags = PR_POLL_READ;
            lpfd.out_flags = 0;
            PRInt32 poll_rc = (conn_rc == PR_SUCCESS) ? api.PR_Poll(&lpfd, 1, 5000) : -1;
            check_bool("nspr_tcp_poll_accept_ready",
                       poll_rc > 0 && (lpfd.out_flags & PR_POLL_READ));

            PRNetAddr peer_addr;
            memset(&peer_addr, 0, sizeof(peer_addr));
            if (poll_rc > 0) {
                acc_fd = api.PR_Accept(srv_fd, &peer_addr, PR_INTERVAL_NO_TIMEOUT);
            }
            tcp_connected = (acc_fd != NULL);
            check_bool("nspr_tcp_accept_ok", tcp_connected);

            if (tcp_connected) {
                const char *msg = "eden-firefox-nspr-echo-162";
                PRInt32 msg_len = (PRInt32)strlen(msg);
                PRInt32 wn1 = api.PR_Write(cli_fd, msg, msg_len);
                char srv_buf[64];
                memset(srv_buf, 0, sizeof(srv_buf));
                PRInt32 rn1 =
                    (wn1 == msg_len) ? read_exact_nspr(&api, acc_fd, srv_buf, msg_len) : -1;
                PRInt32 wn2 = (rn1 == msg_len) ? api.PR_Write(acc_fd, srv_buf, rn1) : -1;
                char cli_buf[64];
                memset(cli_buf, 0, sizeof(cli_buf));
                PRInt32 rn2 =
                    (wn2 == msg_len) ? read_exact_nspr(&api, cli_fd, cli_buf, msg_len) : -1;
                tcp_echo_ok = (rn2 == msg_len && memcmp(cli_buf, msg, (size_t)msg_len) == 0);
            }
            check_bool("nspr_tcp_echo_match", tcp_echo_ok);
        }
    }

    // SSL_ImportFD + SSL_OptionSet + SSL_VersionRangeSet/Get (TLS 1.2-1.3).
    SSLVersionRange supported = {0, 0};
    SECStatus sup_rc = api.SSL_VersionRangeGetSupported(SSL_VARIANT_STREAM, &supported);
    check_eq_int("ssl_supported_range_rc", sup_rc, SECSuccess);
    check_bool("ssl_supports_tls13", sup_rc == SECSuccess && supported.min <= SSL_TLS_1_2 &&
                                         supported.max >= SSL_TLS_1_3);

    PRFileDesc *ssl_cli = NULL;
    PRFileDesc *ssl_srv = NULL;
    if (tcp_connected) {
        ssl_cli = api.SSL_ImportFD(NULL, cli_fd);
        if (ssl_cli != NULL) {
            cli_fd = ssl_cli;
        }
        ssl_srv = api.SSL_ImportFD(NULL, acc_fd);
        if (ssl_srv != NULL) {
            acc_fd = ssl_srv;
        }
    }
    check_bool("ssl_import_fd_both", ssl_cli != NULL && ssl_srv != NULL);

    if (ssl_cli != NULL && ssl_srv != NULL) {
        SECStatus o1 = api.SSL_OptionSet(ssl_cli, SSL_SECURITY, 1);
        SECStatus o2 = api.SSL_OptionSet(ssl_cli, SSL_HANDSHAKE_AS_CLIENT, 1);
        SECStatus o3 = api.SSL_OptionSet(ssl_srv, SSL_SECURITY, 1);
        SECStatus o4 = api.SSL_OptionSet(ssl_srv, SSL_HANDSHAKE_AS_SERVER, 1);
        check_bool("ssl_option_set_ok",
                   o1 == SECSuccess && o2 == SECSuccess && o3 == SECSuccess && o4 == SECSuccess);

        SSLVersionRange req = {SSL_TLS_1_2, SSL_TLS_1_3};
        SSLVersionRange got_cli = {0, 0};
        SSLVersionRange got_srv = {0, 0};
        SECStatus vs1 = api.SSL_VersionRangeSet(ssl_cli, &req);
        SECStatus vg1 = api.SSL_VersionRangeGet(ssl_cli, &got_cli);
        SECStatus vs2 = api.SSL_VersionRangeSet(ssl_srv, &req);
        SECStatus vg2 = api.SSL_VersionRangeGet(ssl_srv, &got_srv);
        bool range_ok =
            (vs1 == SECSuccess && vg1 == SECSuccess && vs2 == SECSuccess && vg2 == SECSuccess &&
             got_cli.min == SSL_TLS_1_2 && got_cli.max == SSL_TLS_1_3 &&
             got_srv.min == SSL_TLS_1_2 && got_srv.max == SSL_TLS_1_3);
        check_bool("ssl_version_range_tls12_13", range_ok);
    }

    PRStatus close_cli = (cli_fd != NULL) ? api.PR_Close(cli_fd) : PR_FAILURE;
    PRStatus close_acc = (acc_fd != NULL) ? api.PR_Close(acc_fd) : PR_FAILURE;
    PRStatus close_srv = (srv_fd != NULL) ? api.PR_Close(srv_fd) : PR_FAILURE;
    check_bool("nspr_ssl_close_all_ok",
               close_cli == PR_SUCCESS && close_acc == PR_SUCCESS && close_srv == PR_SUCCESS);

    SECStatus shut_rc = api.NSS_Shutdown();
    if (shut_rc != SECSuccess) {
        fprintf(stderr, "NSS_Shutdown failed: rc=%d pr_err=%d\n", shut_rc, api.PR_GetError());
    }
    check_eq_int("nss_shutdown_rc", shut_rc, SECSuccess);

    remove_tmpdir_contents(tmpdir);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-FIREFOX-2-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
