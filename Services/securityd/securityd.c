// SPDX-License-Identifier: MPL-2.0
/* EdenOS securityd — Clean-room per-user encrypted keychain daemon.
 * Serves encrypted SQLite3 keychains over a per-user UNIX domain socket
 * with strict peer UID authentication (getpeereid). */

#include "securityd_proto.h"
#include "securityd_store.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;
static int g_listen_fd = -1;
static char g_sock_path[1024] = {0};

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
    if (g_listen_fd >= 0) close(g_listen_fd);
}

static bool read_full(int fd, void *buf, size_t n) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, p + got, n - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        got += (size_t)r;
    }
    return true;
}

static bool write_full(int fd, const void *buf, size_t n) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < n) {
        ssize_t w = write(fd, p + sent, n - sent);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        sent += (size_t)w;
    }
    return true;
}

static bool send_reply(int fd, uint32_t op, int32_t status, const void *payload, uint32_t len) {
    SecuritydHeader hdr;
    hdr.magic = SECURITYD_PROTO_MAGIC;
    hdr.version = SECURITYD_PROTO_VER;
    hdr.op = op;
    hdr.status = status;
    hdr.payload_len = len;
    if (!write_full(fd, &hdr, sizeof hdr)) return false;
    if (len > 0 && payload) return write_full(fd, payload, len);
    return true;
}

static uint32_t rd_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t rd_u64(const uint8_t *p) {
    return ((uint64_t)rd_u32(p) << 32) | rd_u32(p + 4);
}
static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static void wr_u64(uint8_t *p, uint64_t v) {
    wr_u32(p, (uint32_t)(v >> 32));
    wr_u32(p + 4, (uint32_t)(v & 0xffffffffu));
}

static bool parse_path(const uint8_t *buf, size_t len, size_t *off, char *path_out, size_t cap) {
    if (*off + 4 > len) return false;
    uint32_t plen = rd_u32(buf + *off);
    *off += 4;
    if (plen == 0 || plen >= cap || *off + plen > len) return false;
    memcpy(path_out, buf + *off, plen);
    path_out[plen] = 0;
    *off += plen;
    return true;
}

static void handle_request(int fd, uint32_t op, const uint8_t *buf, size_t len) {
    if (op == SECD_OP_PING) {
        send_reply(fd, op, 0, "PONG", 4);
        return;
    }
    size_t off = 0;
    char path[1024];
    if (!parse_path(buf, len, &off, path, sizeof path)) {
        send_reply(fd, op, -1, NULL, 0);
        return;
    }
    if (op == SECD_OP_CREATE || op == SECD_OP_VERIFY_PW || op == SECD_OP_UNLOCK) {
        if (off + 4 > len) { send_reply(fd, op, -1, NULL, 0); return; }
        uint32_t pwlen = rd_u32(buf + off); off += 4;
        if (pwlen != 0xffffffffu && off + pwlen > len) { send_reply(fd, op, -1, NULL, 0); return; }
        const char *pw = (pwlen == 0xffffffffu) ? NULL : (const char *)(buf + off);
        size_t plen = (pwlen == 0xffffffffu) ? 0 : pwlen;
        int rc = (op == SECD_OP_CREATE) ? securityd_store_create(path, pw, plen) :
                 (op == SECD_OP_VERIFY_PW) ? securityd_store_verify_password(path, pw, plen) :
                 securityd_store_unlock(path, pw, plen);
        send_reply(fd, op, rc, NULL, 0);
        return;
    }
    if (op == SECD_OP_LOCK) {
        securityd_store_lock(path);
        send_reply(fd, op, 0, NULL, 0);
        return;
    }
    if (op == SECD_OP_LOAD_ALL) {
        SecuritydItemBlob *items = NULL;
        size_t count = 0;
        int rc = securityd_store_load_all(path, &items, &count);
        if (rc != 0) {
            send_reply(fd, op, rc, NULL, 0);
            return;
        }
        size_t total = 4;
        for (size_t i = 0; i < count; i++) total += 8 + 4 + items[i].len;
        uint8_t *out = malloc(total);
        if (!out) {
            securityd_store_free_items(items, count);
            send_reply(fd, op, -1, NULL, 0);
            return;
        }
        size_t pos = 0;
        wr_u32(out + pos, (uint32_t)count); pos += 4;
        for (size_t i = 0; i < count; i++) {
            wr_u64(out + pos, (uint64_t)items[i].row_id); pos += 8;
            wr_u32(out + pos, (uint32_t)items[i].len); pos += 4;
            if (items[i].len > 0) {
                memcpy(out + pos, items[i].data, items[i].len);
                pos += items[i].len;
            }
        }
        securityd_store_free_items(items, count);
        send_reply(fd, op, 0, out, (uint32_t)total);
        free(out);
        return;
    }
    if (op == SECD_OP_ADD_ITEM) {
        if (off + 4 > len) { send_reply(fd, op, -1, NULL, 0); return; }
        uint32_t dlen = rd_u32(buf + off); off += 4;
        if (off + dlen > len) { send_reply(fd, op, -1, NULL, 0); return; }
        int64_t rid = 0;
        int rc = securityd_store_add_item(path, buf + off, dlen, &rid);
        uint8_t rbuf[8];
        wr_u64(rbuf, (uint64_t)rid);
        send_reply(fd, op, rc, rc == 0 ? rbuf : NULL, rc == 0 ? 8 : 0);
        return;
    }
    if (op == SECD_OP_UPDATE_ITEM) {
        if (off + 12 > len) { send_reply(fd, op, -1, NULL, 0); return; }
        int64_t rid = (int64_t)rd_u64(buf + off); off += 8;
        uint32_t dlen = rd_u32(buf + off); off += 4;
        if (off + dlen > len) { send_reply(fd, op, -1, NULL, 0); return; }
        int rc = securityd_store_update_item(path, rid, buf + off, dlen);
        send_reply(fd, op, rc, NULL, 0);
        return;
    }
    if (op == SECD_OP_DELETE_ITEM) {
        if (off + 8 > len) { send_reply(fd, op, -1, NULL, 0); return; }
        int64_t rid = (int64_t)rd_u64(buf + off); off += 8;
        int rc = securityd_store_delete_item(path, rid);
        send_reply(fd, op, rc, NULL, 0);
        return;
    }
    if (op == SECD_OP_REPLACE_ALL) {
        if (off + 4 > len) { send_reply(fd, op, -1, NULL, 0); return; }
        uint32_t cnt = rd_u32(buf + off); off += 4;
        if (cnt > 100000) { send_reply(fd, op, -1, NULL, 0); return; }
        const uint8_t **datas = calloc(cnt ? cnt : 1, sizeof(const uint8_t *));
        size_t *lens = calloc(cnt ? cnt : 1, sizeof(size_t));
        if (!datas || !lens) { free(datas); free(lens); send_reply(fd, op, -1, NULL, 0); return; }
        bool ok = true;
        for (uint32_t i = 0; i < cnt; i++) {
            if (off + 4 > len) { ok = false; break; }
            uint32_t dlen = rd_u32(buf + off); off += 4;
            if (off + dlen > len) { ok = false; break; }
            datas[i] = buf + off;
            lens[i] = dlen;
            off += dlen;
        }
        int rc = ok ? securityd_store_replace_all(path, datas, lens, cnt) : -1;
        free(datas);
        free(lens);
        send_reply(fd, op, rc, NULL, 0);
        return;
    }
    send_reply(fd, op, -1, NULL, 0);
}

static void *client_thread(void *arg) {
    int fd = (int)(intptr_t)arg;
    /* Enforce UNIX peer UID isolation via getpeereid() */
    uid_t euid = (uid_t)-1;
    gid_t egid = (gid_t)-1;
    if (getpeereid(fd, &euid, &egid) != 0 || (euid != geteuid() && euid != 0)) {
        close(fd);
        return NULL;
    }
    for (;;) {
        SecuritydHeader hdr;
        if (!read_full(fd, &hdr, sizeof hdr)) break;
        if (hdr.magic != SECURITYD_PROTO_MAGIC || hdr.version != SECURITYD_PROTO_VER ||
            hdr.payload_len > 32 * 1024 * 1024) break;
        uint8_t *payload = NULL;
        if (hdr.payload_len > 0) {
            payload = malloc(hdr.payload_len);
            if (!payload || !read_full(fd, payload, hdr.payload_len)) {
                free(payload);
                break;
            }
        }
        handle_request(fd, hdr.op, payload, hdr.payload_len);
        free(payload);
    }
    close(fd);
    return NULL;
}

static void mkdir_parent_0700(const char *path) {
    char buf[1024];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof buf) return;
    memcpy(buf, path, n + 1);
    char *slash = strrchr(buf, '/');
    if (!slash) return;
    *slash = 0;
    for (char *p = buf + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        mkdir(buf, 0700);
        *p = '/';
    }
    mkdir(buf, 0700);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    const char *sock = getenv("EDEN_SECURITYD_SOCK");
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0) sock = argv[++i];
    }
    if (!sock || !sock[0]) {
        const char *home = getenv("HOME");
        if (!home || !home[0]) home = "/tmp";
        snprintf(g_sock_path, sizeof g_sock_path, "%s/Library/Keychains/.securityd.sock", home);
    } else {
        snprintf(g_sock_path, sizeof g_sock_path, "%s", sock);
    }

    mkdir_parent_0700(g_sock_path);
    unlink(g_sock_path);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("securityd: socket");
        return 1;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    if (strlen(g_sock_path) >= sizeof addr.sun_path) {
        fprintf(stderr, "securityd: socket path too long: %s\n", g_sock_path);
        close(fd);
        return 1;
    }
    strcpy(addr.sun_path, g_sock_path);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        perror("securityd: bind");
        close(fd);
        return 1;
    }
    chmod(g_sock_path, 0600);
    if (listen(fd, 64) != 0) {
        perror("securityd: listen");
        close(fd);
        unlink(g_sock_path);
        return 1;
    }
    g_listen_fd = fd;

    while (!g_stop) {
        int cfd = accept(fd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            if (g_stop) break;
            continue;
        }
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, client_thread, (void *)(intptr_t)cfd) != 0) {
            close(cfd);
        }
        pthread_attr_destroy(&attr);
    }

    if (g_listen_fd >= 0) close(g_listen_fd);
    unlink(g_sock_path);
    return 0;
}
