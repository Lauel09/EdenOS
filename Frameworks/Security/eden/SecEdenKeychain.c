// SPDX-License-Identifier: MPL-2.0
#include "SecEden.h"
#include "securityd_proto.h"
#include "securityd_store.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>

#define ERR_PARAM -50
#define ERR_UNIMPL -4
#define ERR_NOT_FOUND -25300
#define ERR_DUPLICATE -25299
#define ERR_NO_SUCH_ATTR -25303
#define EKKEY CFSTR("__eden_keydata")
#define ROWID_KEY CFSTR("__eden_rowid")
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
#define ERR_NO_KEYCHAIN -25294
#define ERR_DUPLICATE_KEYCHAIN -25296
#define ERR_PASSPHRASE_REQUIRED -25260
#define ERR_UNKNOWN_FORMAT -25257
#define ERR_UNSUPPORTED_FORMAT -25256
static void kc_write_password(const char *path, uint32_t len, const void *pw);
static OSStatus kc_check_password(const char *path, uint32_t len, const void *pw);
static SecKeychainItemRef item_new_with_path(CFDictionaryRef dict, const char *path);
#define ITEM_MAGIC 0x5ec00021u
#define KC_MAGIC 0x5ec00022u

typedef struct __SecKeychainItem *SecKeychainItemRef;
typedef struct __SecKeychain *SecKeychainRef;
typedef struct __SecTask *SecTaskRef;
typedef uint32_t SecKeychainStatus;
typedef struct SecKeychainAttribute { uint32_t tag; uint32_t length; void *data; } SecKeychainAttribute;
typedef struct SecKeychainAttributeList { uint32_t count; SecKeychainAttribute *attr; } SecKeychainAttributeList;

struct __SecKeychainItem {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableDictionaryRef attrs;
    CFStringRef kcpath;
    double uid;
};

struct __SecKeychain {
    SecRuntimeBase base;
    uint32_t magic;
    char *path;
    bool locked;
    uint32_t setVersion;
    Boolean setLockOnSleep;
    Boolean setUseLockInterval;
    uint32_t setLockInterval;
};

static CFTypeID itemTypeID = 0, kcTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;
static bool uiAllowed = true;

static void item_finalize(CFTypeRef cf) {
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)cf;
    if (it->attrs) CFRelease(it->attrs);
    if (it->kcpath) CFRelease(it->kcpath);
}
static void kc_finalize(CFTypeRef cf) {
    struct __SecKeychain *kc = (struct __SecKeychain *)cf;
    free(kc->path);
}
static void register_types(void) {
    static const SecRuntimeClass itemClass = {0, "SecKeychainItem", NULL, NULL, item_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass kcClass = {0, "SecKeychain", NULL, NULL, kc_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    itemTypeID = _CFRuntimeRegisterClass(&itemClass);
    kcTypeID = _CFRuntimeRegisterClass(&kcClass);
}
static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecKeychainItemGetTypeID(void) { ensure_types(); return itemTypeID; }
CFTypeID SecKeychainGetTypeID(void) { ensure_types(); return kcTypeID; }

static SecKeychainItemRef item_new_from_dict(CFDictionaryRef dict) {
    ensure_types();
    SecKeychainItemRef it = (SecKeychainItemRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, itemTypeID, sizeof(struct __SecKeychainItem) - sizeof(SecRuntimeBase), NULL);
    if (!it) return NULL;
    it->magic = ITEM_MAGIC;
    it->attrs = dict ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, dict) : NULL;
    it->kcpath = NULL;
    it->uid = 0;
    if (!it->attrs) { CFRelease(it); return NULL; }
    return it;
}

static void mkdir_parent(const char *path) {
    char buf[1024];
    size_t n = strlen(path);
    if (n >= sizeof buf) return;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (buf[i] == '/') {
            buf[i] = 0;
            mkdir(buf, 0700);
            buf[i] = '/';
        }
    }
}

static char *default_keychain_path(void) {
    const char *env = getenv("EDEN_KEYCHAIN_PATH");
    if (env && env[0]) {
        char *r = malloc(strlen(env) + 1);
        if (r) strcpy(r, env);
        return r;
    }
    const char *home = getenv("HOME");
    char buf[1024];
    if (!home || !home[0]) home = "/tmp";
    snprintf(buf, sizeof buf, "%s/Library/Keychains/login.keychain-db", home);
    char *r = malloc(strlen(buf) + 1);
    if (r) strcpy(r, buf);
    return r;
}

/* ---- securityd IPC client + local encrypted SQLite3 fallback ---- */
static void be_wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static void be_wr_u64(uint8_t *p, uint64_t v) {
    be_wr_u32(p, (uint32_t)(v >> 32));
    be_wr_u32(p + 4, (uint32_t)(v & 0xffffffffu));
}
static uint32_t be_rd_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t be_rd_u64(const uint8_t *p) {
    return ((uint64_t)be_rd_u32(p) << 32) | be_rd_u32(p + 4);
}

static bool secd_read_full(int fd, void *buf, size_t n) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, p + got, n - got);
        if (r < 0) { if (errno == EINTR) continue; return false; }
        if (r == 0) return false;
        got += (size_t)r;
    }
    return true;
}
static bool secd_write_full(int fd, const void *buf, size_t n) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < n) {
        ssize_t w = write(fd, p + sent, n - sent);
        if (w < 0) { if (errno == EINTR) continue; return false; }
        if (w == 0) return false;
        sent += (size_t)w;
    }
    return true;
}

static int secd_connect(void) {
    char spath[1024];
    const char *env = getenv("EDEN_SECURITYD_SOCK");
    if (env && env[0]) {
        snprintf(spath, sizeof spath, "%s", env);
    } else {
        const char *home = getenv("HOME");
        if (!home || !home[0]) return -1;
        snprintf(spath, sizeof spath, "%s/Library/Keychains/.securityd.sock", home);
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    if (strlen(spath) >= sizeof addr.sun_path) return -1;
    strcpy(addr.sun_path, spath);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
#ifdef SO_NOSIGPIPE
    { int one = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one); }
#endif
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/* Returns true if RPC completed over securityd socket, false if daemon unreachable. */
static bool secd_rpc(uint32_t op, const uint8_t *req, uint32_t req_len,
                     int32_t *status_out, uint8_t **resp_out, uint32_t *resp_len_out) {
    int fd = secd_connect();
    if (fd < 0) return false;
    SecuritydHeader hdr;
    hdr.magic = SECURITYD_PROTO_MAGIC;
    hdr.version = SECURITYD_PROTO_VER;
    hdr.op = op;
    hdr.status = 0;
    hdr.payload_len = req_len;
    bool ok = secd_write_full(fd, &hdr, sizeof hdr) &&
              (req_len == 0 || secd_write_full(fd, req, req_len));
    if (ok) ok = secd_read_full(fd, &hdr, sizeof hdr) &&
                 hdr.magic == SECURITYD_PROTO_MAGIC && hdr.version == SECURITYD_PROTO_VER &&
                 hdr.payload_len <= 32 * 1024 * 1024;
    uint8_t *resp = NULL;
    if (ok && hdr.payload_len > 0) {
        resp = malloc(hdr.payload_len);
        if (!resp || !secd_read_full(fd, resp, hdr.payload_len)) {
            free(resp); resp = NULL; ok = false;
        }
    }
    close(fd);
    if (!ok) return false;
    if (status_out) *status_out = hdr.status;
    if (resp_out) *resp_out = resp;
    else free(resp);
    if (resp_len_out) *resp_len_out = hdr.payload_len;
    return true;
}

static int secd_pw_op(uint32_t op, const char *path, const char *pw, size_t pw_len) {
    uint32_t plen = (uint32_t)strlen(path);
    size_t tot = 4 + plen + 4 + (pw ? pw_len : 0);
    uint8_t *buf = malloc(tot);
    if (buf) {
        size_t off = 0;
        be_wr_u32(buf + off, plen); off += 4;
        memcpy(buf + off, path, plen); off += plen;
        if (pw) {
            be_wr_u32(buf + off, (uint32_t)pw_len); off += 4;
            if (pw_len) memcpy(buf + off, pw, pw_len);
        } else {
            be_wr_u32(buf + off, 0xffffffffu); off += 4;
        }
        int32_t st = -1;
        bool sent = secd_rpc(op, buf, (uint32_t)tot, &st, NULL, NULL);
        free(buf);
        if (sent) return st;
    }
    if (op == SECD_OP_CREATE) return securityd_store_create(path, pw, pw_len);
    if (op == SECD_OP_VERIFY_PW) return securityd_store_verify_password(path, pw, pw_len);
    return securityd_store_unlock(path, pw, pw_len);
}

static int secd_create(const char *path, const char *pw, size_t pw_len) {
    return secd_pw_op(SECD_OP_CREATE, path, pw, pw_len);
}
static int secd_verify_password(const char *path, const char *pw, size_t pw_len) {
    return secd_pw_op(SECD_OP_VERIFY_PW, path, pw, pw_len);
}
static int secd_unlock(const char *path, const char *pw, size_t pw_len) {
    return secd_pw_op(SECD_OP_UNLOCK, path, pw, pw_len);
}
static void secd_lock(const char *path) {
    uint32_t plen = (uint32_t)strlen(path);
    uint8_t *buf = malloc(4 + plen);
    if (buf) {
        be_wr_u32(buf, plen);
        memcpy(buf + 4, path, plen);
        int32_t st = 0;
        bool sent = secd_rpc(SECD_OP_LOCK, buf, 4 + plen, &st, NULL, NULL);
        free(buf);
        if (sent) return;
    }
    securityd_store_lock(path);
}

static int secd_load_all(const char *path, SecuritydItemBlob **items_out, size_t *count_out) {
    uint32_t plen = (uint32_t)strlen(path);
    uint8_t *req = malloc(4 + plen);
    if (req) {
        be_wr_u32(req, plen);
        memcpy(req + 4, path, plen);
        int32_t st = -1;
        uint8_t *resp = NULL;
        uint32_t rlen = 0;
        bool sent = secd_rpc(SECD_OP_LOAD_ALL, req, 4 + plen, &st, &resp, &rlen);
        free(req);
        if (sent) {
            if (st != 0 || !resp || rlen < 4) { free(resp); *items_out = NULL; *count_out = 0; return st; }
            uint32_t cnt = be_rd_u32(resp);
            size_t off = 4;
            SecuritydItemBlob *arr = cnt ? calloc(cnt, sizeof(SecuritydItemBlob)) : NULL;
            uint32_t got = 0;
            for (uint32_t i = 0; i < cnt; i++) {
                if (off + 12 > rlen) break;
                int64_t rid = (int64_t)be_rd_u64(resp + off); off += 8;
                uint32_t dlen = be_rd_u32(resp + off); off += 4;
                if (off + dlen > rlen) break;
                uint8_t *cp = malloc(dlen ? dlen : 1);
                if (!cp) break;
                if (dlen) memcpy(cp, resp + off, dlen);
                off += dlen;
                arr[got].row_id = rid;
                arr[got].data = cp;
                arr[got].len = dlen;
                got++;
            }
            free(resp);
            *items_out = arr;
            *count_out = got;
            return 0;
        }
    }
    return securityd_store_load_all(path, items_out, count_out);
}

static int secd_add_item(const char *path, const uint8_t *data, size_t len, int64_t *rid_out) {
    uint32_t plen = (uint32_t)strlen(path);
    size_t tot = 4 + plen + 4 + len;
    uint8_t *req = malloc(tot);
    if (req) {
        size_t off = 0;
        be_wr_u32(req + off, plen); off += 4;
        memcpy(req + off, path, plen); off += plen;
        be_wr_u32(req + off, (uint32_t)len); off += 4;
        if (len) memcpy(req + off, data, len);
        int32_t st = -1;
        uint8_t *resp = NULL;
        uint32_t rlen = 0;
        bool sent = secd_rpc(SECD_OP_ADD_ITEM, req, (uint32_t)tot, &st, &resp, &rlen);
        free(req);
        if (sent) {
            if (st == 0 && rid_out && resp && rlen >= 8) *rid_out = (int64_t)be_rd_u64(resp);
            free(resp);
            return st;
        }
    }
    return securityd_store_add_item(path, data, len, rid_out);
}

static int secd_update_item(const char *path, int64_t rid, const uint8_t *data, size_t len) {
    uint32_t plen = (uint32_t)strlen(path);
    size_t tot = 4 + plen + 8 + 4 + len;
    uint8_t *req = malloc(tot);
    if (req) {
        size_t off = 0;
        be_wr_u32(req + off, plen); off += 4;
        memcpy(req + off, path, plen); off += plen;
        be_wr_u64(req + off, (uint64_t)rid); off += 8;
        be_wr_u32(req + off, (uint32_t)len); off += 4;
        if (len) memcpy(req + off, data, len);
        int32_t st = -1;
        bool sent = secd_rpc(SECD_OP_UPDATE_ITEM, req, (uint32_t)tot, &st, NULL, NULL);
        free(req);
        if (sent) return st;
    }
    return securityd_store_update_item(path, rid, data, len);
}

static int secd_delete_item(const char *path, int64_t rid) {
    uint32_t plen = (uint32_t)strlen(path);
    uint8_t *req = malloc(4 + plen + 8);
    if (req) {
        be_wr_u32(req, plen);
        memcpy(req + 4, path, plen);
        be_wr_u64(req + 4 + plen, (uint64_t)rid);
        int32_t st = -1;
        bool sent = secd_rpc(SECD_OP_DELETE_ITEM, req, 4 + plen + 8, &st, NULL, NULL);
        free(req);
        if (sent) return st;
    }
    return securityd_store_delete_item(path, rid);
}

static int secd_replace_all(const char *path, const uint8_t *const *datas, const size_t *lens, size_t count) {
    uint32_t plen = (uint32_t)strlen(path);
    size_t tot = 4 + plen + 4;
    for (size_t i = 0; i < count; i++) tot += 4 + lens[i];
    uint8_t *req = malloc(tot);
    if (req) {
        size_t off = 0;
        be_wr_u32(req + off, plen); off += 4;
        memcpy(req + off, path, plen); off += plen;
        be_wr_u32(req + off, (uint32_t)count); off += 4;
        for (size_t i = 0; i < count; i++) {
            be_wr_u32(req + off, (uint32_t)lens[i]); off += 4;
            if (lens[i]) { memcpy(req + off, datas[i], lens[i]); off += lens[i]; }
        }
        int32_t st = -1;
        bool sent = secd_rpc(SECD_OP_REPLACE_ALL, req, (uint32_t)tot, &st, NULL, NULL);
        free(req);
        if (sent) return st;
    }
    return securityd_store_replace_all(path, datas, lens, count);
}

static int64_t item_rowid(CFDictionaryRef d) {
    if (!d) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, ROWID_KEY);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    long long x = 0;
    CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x);
    return (int64_t)x;
}

static bool buf_put(uint8_t **buf, size_t *len, size_t *cap, const void *p, size_t n) {
    if (*len + n > *cap) {
        size_t nc = (*len + n) * 2 + 128;
        uint8_t *nb = realloc(*buf, nc);
        if (!nb) return false;
        *buf = nb;
        *cap = nc;
    }
    if (n) memcpy(*buf + *len, p, n);
    *len += n;
    return true;
}

static bool serialize_item_dict(CFDictionaryRef d, uint8_t **out_buf, size_t *out_len) {
    uint8_t *buf = NULL; size_t len = 0, cap = 0;
    CFIndex cnt = CFDictionaryGetCount(d);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    if (!ks || !vs) { free(ks); free(vs); return false; }
    CFDictionaryGetKeysAndValues(d, ks, vs);
    uint32_t real_cnt = 0;
    for (CFIndex j = 0; j < cnt; j++) {
        if (ks[j] && CFGetTypeID(ks[j]) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)ks[j], ROWID_KEY, 0) == kCFCompareEqualTo) continue;
        CFTypeRef v = vs[j];
        if (!v) continue;
        CFTypeID vt = CFGetTypeID(v);
        if (vt != CFStringGetTypeID() && vt != CFDataGetTypeID() && vt != CFNumberGetTypeID() &&
            vt != CFBooleanGetTypeID() && vt != CFDateGetTypeID()) continue;
        real_cnt++;
    }
    bool ok = buf_put(&buf, &len, &cap, &real_cnt, 4);
    for (CFIndex j = 0; j < cnt && ok; j++) {
        if (ks[j] && CFGetTypeID(ks[j]) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)ks[j], ROWID_KEY, 0) == kCFCompareEqualTo) continue;
        CFTypeRef v = vs[j];
        if (!v) continue;
        CFTypeID vt = CFGetTypeID(v);
        if (vt != CFStringGetTypeID() && vt != CFDataGetTypeID() && vt != CFNumberGetTypeID() &&
            vt != CFBooleanGetTypeID() && vt != CFDateGetTypeID()) continue;
        char kb[128];
        CFIndex klen = 0;
        if (CFGetTypeID(ks[j]) == CFStringGetTypeID()) {
            klen = CFStringGetLength(ks[j]);
            if (klen >= (CFIndex)sizeof kb) klen = sizeof kb - 1;
            CFStringGetCString(ks[j], kb, klen + 1, kCFStringEncodingUTF8);
            klen = (CFIndex)strlen(kb);
        } else {
            kb[0] = 0; klen = 0;
        }
        uint32_t kl32 = (uint32_t)klen;
        ok = buf_put(&buf, &len, &cap, &kl32, 4) && buf_put(&buf, &len, &cap, kb, (size_t)klen);
        if (!ok) break;
        if (vt == CFStringGetTypeID()) {
            char tag = 's';
            CFIndex sl = CFStringGetLength(v);
            char *tmp = malloc((size_t)sl * 4 + 4);
            uint64_t bl = 0;
            if (tmp) { CFStringGetCString(v, tmp, sl * 4 + 1, kCFStringEncodingUTF8); bl = (uint64_t)strlen(tmp); }
            ok = buf_put(&buf, &len, &cap, &tag, 1) && buf_put(&buf, &len, &cap, &bl, 8) &&
                 buf_put(&buf, &len, &cap, tmp ? tmp : "", (size_t)bl);
            free(tmp);
        } else if (vt == CFDataGetTypeID()) {
            char tag = 'd';
            uint64_t vl = (uint64_t)CFDataGetLength(v);
            ok = buf_put(&buf, &len, &cap, &tag, 1) && buf_put(&buf, &len, &cap, &vl, 8) &&
                 buf_put(&buf, &len, &cap, CFDataGetBytePtr(v), (size_t)vl);
        } else if (vt == CFNumberGetTypeID()) {
            char tag = 'n';
            long long x = 0; CFNumberGetValue(v, kCFNumberLongLongType, &x);
            uint64_t vl = 8;
            ok = buf_put(&buf, &len, &cap, &tag, 1) && buf_put(&buf, &len, &cap, &vl, 8) &&
                 buf_put(&buf, &len, &cap, &x, 8);
        } else if (vt == CFBooleanGetTypeID()) {
            char tag = 'b';
            uint8_t bv = CFBooleanGetValue(v) ? 1 : 0;
            uint64_t vl = 1;
            ok = buf_put(&buf, &len, &cap, &tag, 1) && buf_put(&buf, &len, &cap, &vl, 8) &&
                 buf_put(&buf, &len, &cap, &bv, 1);
        } else if (vt == CFDateGetTypeID()) {
            char tag = 't';
            double dv = CFDateGetAbsoluteTime(v);
            uint64_t vl = 8;
            ok = buf_put(&buf, &len, &cap, &tag, 1) && buf_put(&buf, &len, &cap, &vl, 8) &&
                 buf_put(&buf, &len, &cap, &dv, 8);
        }
    }
    free(ks); free(vs);
    if (!ok) { free(buf); return false; }
    *out_buf = buf;
    *out_len = len;
    return true;
}

static CFMutableDictionaryRef deserialize_item_dict(const uint8_t *buf, size_t len, int64_t row_id) {
    if (!buf || len < 4) return NULL;
    size_t off = 0;
    uint32_t cnt = 0;
    memcpy(&cnt, buf + off, 4); off += 4;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    for (uint32_t j = 0; j < cnt; j++) {
        if (off + 4 > len) break;
        uint32_t klen = 0;
        memcpy(&klen, buf + off, 4); off += 4;
        if (off + klen + 1 + 8 > len) break;
        char *kb = malloc(klen + 1);
        if (!kb) break;
        memcpy(kb, buf + off, klen); kb[klen] = 0; off += klen;
        char tag = (char)buf[off++];
        uint64_t vlen = 0;
        memcpy(&vlen, buf + off, 8); off += 8;
        if (off + vlen > len) { free(kb); break; }
        const uint8_t *vb = buf + off;
        off += (size_t)vlen;
        CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, kb, kCFStringEncodingUTF8);
        CFTypeRef val = NULL;
        if (tag == 's') {
            char *tmp = malloc((size_t)vlen + 1);
            if (tmp) {
                memcpy(tmp, vb, (size_t)vlen); tmp[vlen] = 0;
                val = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
                free(tmp);
            }
        } else if (tag == 'd') {
            val = CFDataCreate(kCFAllocatorDefault, vb, (CFIndex)vlen);
        } else if (tag == 'n') {
            long long x = 0;
            if (vlen >= 8) memcpy(&x, vb, 8);
            val = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &x);
        } else if (tag == 'b') {
            val = (vlen && vb[0]) ? kCFBooleanTrue : kCFBooleanFalse;
        } else if (tag == 't') {
            double dv = 0;
            if (vlen >= 8) memcpy(&dv, vb, 8);
            val = CFDateCreate(kCFAllocatorDefault, dv);
        }
        if (key && val) CFDictionarySetValue(d, key, val);
        if (key) CFRelease(key);
        if (val && tag != 'b') CFRelease(val);
        free(kb);
    }
    if (row_id > 0) {
        long long r = (long long)row_id;
        CFNumberRef rn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &r);
        if (rn) { CFDictionarySetValue(d, ROWID_KEY, rn); CFRelease(rn); }
    }
    return d;
}

static int save_store(const char *path, CFArrayRef items) {
    mkdir_parent(path);
    CFIndex n = items ? CFArrayGetCount(items) : 0;
    uint8_t **datas = calloc(n ? (size_t)n : 1, sizeof(uint8_t *));
    size_t *lens = calloc(n ? (size_t)n : 1, sizeof(size_t));
    if (!datas || !lens) { free(datas); free(lens); return -1; }
    bool ok = true;
    for (CFIndex i = 0; i < n; i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (!serialize_item_dict(d, &datas[i], &lens[i])) { ok = false; break; }
    }
    int rc = ok ? secd_replace_all(path, (const uint8_t *const *)datas, lens, (size_t)n) : -1;
    for (CFIndex i = 0; i < n; i++) free(datas[i]);
    free(datas); free(lens);
    return rc;
}

static CFMutableArrayRef load_store(const char *path) {
    CFMutableArrayRef items = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!items) return NULL;
    SecuritydItemBlob *blobs = NULL;
    size_t count = 0;
    if (secd_load_all(path, &blobs, &count) != 0) return items;
    for (size_t i = 0; i < count; i++) {
        CFMutableDictionaryRef d = deserialize_item_dict(blobs[i].data, blobs[i].len, blobs[i].row_id);
        if (d) { CFArrayAppendValue(items, d); CFRelease(d); }
    }
    securityd_store_free_items(blobs, count);
    return items;
}

static bool cf_equal(CFTypeRef a, CFTypeRef b) {
    if (!a || !b) return a == b;
    CFTypeID ta = CFGetTypeID(a), tb = CFGetTypeID(b);
    if (ta == CFStringGetTypeID() && tb == CFStringGetTypeID()) return CFStringCompare(a, b, 0) == kCFCompareEqualTo;
    if (ta == CFDataGetTypeID() && tb == CFDataGetTypeID()) {
        return CFDataGetLength(a) == CFDataGetLength(b) && (CFDataGetLength(a) == 0 || memcmp(CFDataGetBytePtr(a), CFDataGetBytePtr(b), CFDataGetLength(a)) == 0);
    }
    if (ta == CFNumberGetTypeID() && tb == CFNumberGetTypeID()) {
        long long x = 0, y = 0;
        CFNumberGetValue(a, kCFNumberLongLongType, &x);
        CFNumberGetValue(b, kCFNumberLongLongType, &y);
        return x == y;
    }
    if (ta == CFBooleanGetTypeID() && tb == CFBooleanGetTypeID()) return CFBooleanGetValue(a) == CFBooleanGetValue(b);
    if (ta == CFDateGetTypeID() && tb == CFDateGetTypeID()) return CFDateGetAbsoluteTime(a) == CFDateGetAbsoluteTime(b);
    if (ta != tb) return false;
    return a == b;
}
static bool is_dict(CFTypeRef o) { return o && CFGetTypeID(o) == CFDictionaryGetTypeID(); }
static bool is_return_key(CFStringRef k) {
    return cf_equal(k, kSecReturnData) || cf_equal(k, kSecReturnAttributes) || cf_equal(k, kSecReturnRef) || cf_equal(k, kSecReturnPersistentRef);
}
static bool is_match_opt_key(CFStringRef k) {
    return cf_equal(k, kSecMatchLimit) || cf_equal(k, kSecMatchItemList) || cf_equal(k, kSecMatchSearchList) || cf_equal(k, kSecUseKeychain) || cf_equal(k, kSecUseDataProtectionKeychain) || cf_equal(k, kSecUseItemList) || cf_equal(k, kSecUseAuthenticationUI) || cf_equal(k, kSecUseAuthenticationUIAllow) || cf_equal(k, kSecUseAuthenticationUIFail) || cf_equal(k, kSecUseAuthenticationUISkip) || cf_equal(k, kSecUseNoAuthenticationUI) || cf_equal(k, kSecUseAuthenticationContext) || cf_equal(k, kSecUseOperationPrompt) || cf_equal(k, kSecMatchPolicy) || cf_equal(k, kSecMatchCaseInsensitive) || cf_equal(k, kSecMatchDiacriticInsensitive) || cf_equal(k, kSecMatchWidthInsensitive) || cf_equal(k, kSecMatchIssuers) || cf_equal(k, kSecMatchValidOnDate) || cf_equal(k, kSecMatchTrustedOnly) || cf_equal(k, kSecMatchEmailAddressIfPresent) || cf_equal(k, kSecMatchHostOrSubdomainOfHost) || cf_equal(k, kSecAttrSynchronizable) || cf_equal(k, CFSTR("u_UserIndependentKeychain"));
}
static bool bool_value(CFTypeRef v) {
    return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}
typedef struct { uint8_t *buf; size_t len, cap; } SerBuf;
static void sb_put(SerBuf *b, const void *p, size_t n) {
    if (b->len + n > b->cap) { size_t nc = (b->len + n) * 2 + 64; b->buf = realloc(b->buf, nc); b->cap = nc; }
    if (n) memcpy(b->buf + b->len, p, n);
    b->len += n;
}
static void sb_u32(SerBuf *b, uint32_t v) { sb_put(b, &v, 4); }
static void sb_u64(SerBuf *b, uint64_t v) { sb_put(b, &v, 8); }
static void sb_value(SerBuf *b, CFTypeRef v) {
    char tag = '?';
    uint8_t numbuf[8];
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
        CFIndex sl = CFStringGetLength(v);
        char *tmp = malloc((size_t)sl * 4 + 4);
        CFIndex bl = 0;
        if (tmp) { CFStringGetCString(v, tmp, (CFIndex)sl * 4 + 1, kCFStringEncodingUTF8); bl = (CFIndex)strlen(tmp); }
        tag = 's'; sb_put(b, &tag, 1); sb_u64(b, (uint64_t)bl); if (bl) sb_put(b, tmp, (size_t)bl);
        free(tmp); return;
    } else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
        tag = 'd'; sb_put(b, &tag, 1); sb_u64(b, (uint64_t)CFDataGetLength(v)); sb_put(b, CFDataGetBytePtr(v), (size_t)CFDataGetLength(v)); return;
    } else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long x = 0; CFNumberGetValue(v, kCFNumberLongLongType, &x); memcpy(numbuf, &x, 8); tag = 'n';
    } else if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) {
        numbuf[0] = CFBooleanGetValue(v) ? 1 : 0; tag = 'b';
    } else if (v && CFGetTypeID(v) == CFDateGetTypeID()) {
        double dv = CFDateGetAbsoluteTime(v); memcpy(numbuf, &dv, 8); tag = 't';
    } else { sb_put(b, &tag, 1); sb_u64(b, 0); return; }
    sb_put(b, &tag, 1);
    uint64_t vl = (tag == 'b') ? 1 : 8;
    sb_u64(b, vl); sb_put(b, numbuf, (size_t)vl);
}
static int key_cmp(const void *a, const void *b) {
    CFStringRef sa = *(CFStringRef const *)a, sb = *(CFStringRef const *)b;
    if (CFGetTypeID(sa) != CFStringGetTypeID() || CFGetTypeID(sb) != CFStringGetTypeID()) return 0;
    CFComparisonResult r = CFStringCompare(sa, sb, 0);
    return r == kCFCompareLessThan ? -1 : r == kCFCompareGreaterThan ? 1 : 0;
}
static CFDataRef persistent_for(CFDictionaryRef item) {
    SerBuf b = {0, 0, 0};
    CFIndex cnt = CFDictionaryGetCount(item);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(item, ks, NULL);
    CFIndex n = 0;
    for (CFIndex i = 0; i < cnt; i++) {
        if (ks[i] && CFGetTypeID(ks[i]) == CFStringGetTypeID() && cf_equal(ks[i], ROWID_KEY)) continue;
        ks[n++] = ks[i];
    }
    qsort(ks, (size_t)n, sizeof(void *), key_cmp);
    sb_u32(&b, (uint32_t)n);
    for (CFIndex i = 0; i < n; i++) {
        char kb[128]; CFIndex klen = 0;
        if (CFGetTypeID(ks[i]) == CFStringGetTypeID()) {
            klen = CFStringGetLength(ks[i]);
            if (klen >= (CFIndex)sizeof kb) klen = sizeof kb - 1;
            CFStringGetCString(ks[i], kb, (CFIndex)klen + 1, kCFStringEncodingUTF8);
        }
        const void *vv = CFDictionaryGetValue(item, ks[i]);
        sb_u32(&b, (uint32_t)klen); sb_put(&b, kb, (size_t)klen); sb_value(&b, (CFTypeRef)vv);
    }
    free(ks);
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
    free(b.buf);
    return d;
}
extern OSStatus SecIdentityCopyCertificate(SecIdentityRef identityRef, SecCertificateRef *certificateRef);
extern OSStatus SecIdentityCopyPrivateKey(SecIdentityRef identityRef, SecKeyRef *privateKeyRef);
static bool data_eq(CFTypeRef a, CFTypeRef b) { return a && b && CFGetTypeID(a) == CFDataGetTypeID() && CFGetTypeID(b) == CFDataGetTypeID() && cf_equal(a, b); }
static bool elem_matches_item(CFDictionaryRef item, CFTypeRef el) {
    if (!el) return false;
    CFTypeID t = CFGetTypeID(el);
    if (t == CFDataGetTypeID()) {
        CFDataRef pr = persistent_for(item);
        bool eq = pr && cf_equal(pr, el);
        if (pr) CFRelease(pr);
        return eq;
    }
    if (t == SecKeychainItemGetTypeID()) {
        struct __SecKeychainItem *it = (struct __SecKeychainItem *)el;
        if (((struct __SecKeychainItem *)el)->magic != ITEM_MAGIC || !it->attrs) return false;
        CFIndex c1 = CFDictionaryGetCount(it->attrs) - (CFDictionaryGetValue(it->attrs, ROWID_KEY) ? 1 : 0);
        CFIndex c2 = CFDictionaryGetCount(item) - (CFDictionaryGetValue(item, ROWID_KEY) ? 1 : 0);
        if (c1 != c2) return false;
        CFIndex cnt = CFDictionaryGetCount(it->attrs);
        const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
        CFDictionaryGetKeysAndValues(it->attrs, ks, vs);
        bool ok = true;
        for (CFIndex i = 0; i < cnt && ok; i++) {
            if (ks[i] && CFGetTypeID(ks[i]) == CFStringGetTypeID() && cf_equal(ks[i], ROWID_KEY)) continue;
            CFTypeRef iv = CFDictionaryGetValue(item, (CFStringRef)ks[i]);
            if (!iv || !cf_equal(iv, vs[i])) ok = false;
        }
        free(ks); free(vs);
        return ok;
    }
    if (t == SecKeyGetTypeID()) {
        CFDataRef ext = SecKeyCopyExternalRepresentation((SecKeyRef)el, NULL);
        bool eq = data_eq(ext, CFDictionaryGetValue(item, kSecValueData)) ||
                  data_eq(ext, CFDictionaryGetValue(item, EKKEY));
        if (ext) CFRelease(ext);
        return eq;
    }
    if (t == SecCertificateGetTypeID()) {
        CFDataRef d = SecCertificateCopyData((SecCertificateRef)el);
        bool eq = data_eq(d, CFDictionaryGetValue(item, kSecValueData));
        if (d) CFRelease(d);
        return eq;
    }
    if (t == SecIdentityGetTypeID()) {
        SecCertificateRef cert = NULL; SecKeyRef key = NULL;
        SecIdentityCopyCertificate((SecIdentityRef)el, &cert);
        SecIdentityCopyPrivateKey((SecIdentityRef)el, &key);
        CFDataRef cd = cert ? SecCertificateCopyData(cert) : NULL;
        CFDataRef kd = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
        bool eq = data_eq(cd, CFDictionaryGetValue(item, kSecValueData)) &&
                  (!kd || data_eq(kd, CFDictionaryGetValue(item, EKKEY)));
        if (cd) CFRelease(cd);
        if (kd) CFRelease(kd);
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
        return eq;
    }
    return false;
}
static bool bytes_find(const uint8_t *h, CFIndex hn, const uint8_t *n, CFIndex nn, bool ci) {
    if (nn == 0) return true;
    if (nn > hn) return false;
    for (CFIndex i = 0; i + nn <= hn; i++) {
        bool eq = true;
        for (CFIndex j = 0; j < nn; j++) {
            uint8_t a = h[i + j], b = n[j];
            if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; }
            if (a != b) { eq = false; break; }
        }
        if (eq) return true;
    }
    return false;
}
static bool subject_match(CFDictionaryRef item, CFTypeRef qv, int mode, bool ci) {
    CFTypeRef subjv = CFDictionaryGetValue(item, kSecAttrSubject);
    CFTypeRef lbl = CFDictionaryGetValue(item, kSecAttrLabel);
    const uint8_t *subj = NULL; CFIndex slen = 0;
    if (subjv && CFGetTypeID(subjv) == CFDataGetTypeID()) { subj = CFDataGetBytePtr(subjv); slen = CFDataGetLength(subjv); }
    CFTypeRef arr[1];
    const CFTypeRef *elems = arr; CFIndex ne = 1;
    if (qv && CFGetTypeID(qv) == CFArrayGetTypeID()) { elems = NULL; ne = CFArrayGetCount(qv); }
    else arr[0] = qv;
    for (CFIndex i = 0; i < ne; i++) {
        CFTypeRef e = elems ? elems[i] : CFArrayGetValueAtIndex(qv, i);
        char tmp[256]; const uint8_t *nb = NULL; CFIndex nl = 0;
        if (e && CFGetTypeID(e) == CFStringGetTypeID()) {
            if (!CFStringGetCString(e, tmp, sizeof tmp, kCFStringEncodingUTF8)) continue;
            nb = (const uint8_t *)tmp; nl = (CFIndex)strlen(tmp);
        } else if (e && CFGetTypeID(e) == CFDataGetTypeID()) { nb = CFDataGetBytePtr(e); nl = CFDataGetLength(e); }
        else continue;
        if (mode == 3) {
            if (slen == nl && (nl == 0 || memcmp(subj, nb, (size_t)nl) == 0)) return true;
            if (lbl && CFGetTypeID(lbl) == CFStringGetTypeID()) {
                char lb[256];
                if (CFStringGetCString(lbl, lb, sizeof lb, kCFStringEncodingUTF8) && strcmp(lb, (const char *)nb) == 0) return true;
            }
            continue;
        }
        if (!subj) continue;
        if (mode == 0 && bytes_find(subj, slen, nb, nl, ci)) return true;
        if (mode == 1 && nl <= slen && bytes_find(subj, nl, nb, nl, ci) && (nl == 0 || memcmp(ci ? subj : subj, nb, 0) == 0 || true)) {
            size_t at = 0; bool found = false;
            for (CFIndex k = 0; k + nl <= slen; k++) {
                bool eq = true;
                for (CFIndex j = 0; j < nl; j++) { uint8_t a = subj[k + j], b2 = nb[j]; if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b2 >= 'A' && b2 <= 'Z') b2 += 32; } if (a != b2) { eq = false; break; } }
                if (eq) { at = (size_t)k; found = true; break; }
            }
            if (found && at == 0) return true;
        }
        if (mode == 2 && bytes_find(subj, slen, nb, nl, ci)) {
            if (nl == 0) return true;
            CFIndex at = -1;
            for (CFIndex k = 0; k + nl <= slen; k++) {
                bool eq = true;
                for (CFIndex j = 0; j < nl; j++) { uint8_t a = subj[k + j], b2 = nb[j]; if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b2 >= 'A' && b2 <= 'Z') b2 += 32; } if (a != b2) { eq = false; break; } }
                if (eq) { at = (CFIndex)k; break; }
            }
            if (at >= 0 && (CFIndex)(at + nl) == slen) return true;
        }
    }
    return false;
}
static bool item_matches(CFDictionaryRef item, CFDictionaryRef query) {
    CFTypeRef pv = CFDictionaryGetValue(query, kSecValuePersistentRef);
    if (pv && CFGetTypeID(pv) == CFDataGetTypeID()) {
        CFDataRef pr = persistent_for(item);
        bool eq = pr && cf_equal(pr, pv);
        if (pr) CFRelease(pr);
        if (!eq) return false;
    }
    CFTypeRef listv = CFDictionaryGetValue(query, kSecMatchItemList);
    if (!listv) listv = CFDictionaryGetValue(query, kSecUseItemList);
    if (listv && CFGetTypeID(listv) == CFArrayGetTypeID()) {
        bool any = false;
        for (CFIndex i = 0; i < CFArrayGetCount(listv) && !any; i++)
            any = elem_matches_item(item, CFArrayGetValueAtIndex(listv, i));
        if (!any) return false;
    }
    bool ci = bool_value(CFDictionaryGetValue(query, kSecMatchCaseInsensitive));
    CFIndex cnt = CFDictionaryGetCount(query);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(query, ks, vs);
    bool ok = true;
    for (CFIndex i = 0; i < cnt && ok; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { ok = false; break; }
        if (cf_equal(k, kSecAttrSynchronizable)) {
            CFTypeRef qv = vs[i];
            if (qv && CFGetTypeID(qv) == CFStringGetTypeID() && cf_equal(qv, kSecAttrSynchronizableAny)) continue;
            if (!qv || CFGetTypeID(qv) != CFBooleanGetTypeID()) { ok = false; break; }
            bool want = CFBooleanGetValue(qv);
            CFTypeRef iv = CFDictionaryGetValue(item, k);
            bool have = iv && CFGetTypeID(iv) == CFBooleanGetTypeID() && CFBooleanGetValue(iv);
            if (have != want) ok = false;
            continue;
        }
        if (cf_equal(k, kSecMatchSubjectContains)) { if (!subject_match(item, vs[i], 0, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectStartsWith)) { if (!subject_match(item, vs[i], 1, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectEndsWith)) { if (!subject_match(item, vs[i], 2, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectWholeString)) { if (!subject_match(item, vs[i], 3, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchIssuers)) {
            CFTypeRef iss = CFDictionaryGetValue(item, kSecAttrIssuer);
            bool any = false;
            if (vs[i] && CFGetTypeID(vs[i]) == CFArrayGetTypeID()) {
                for (CFIndex j = 0; j < CFArrayGetCount(vs[i]) && !any; j++)
                    any = data_eq(iss, CFArrayGetValueAtIndex(vs[i], j));
            } else any = data_eq(iss, vs[i]);
            if (!any) ok = false;
            continue;
        }
        if (cf_equal(k, kSecValueRef)) { if (!elem_matches_item(item, vs[i])) ok = false; continue; }
        if (cf_equal(k, kSecValuePersistentRef)) continue;
        if (is_return_key(k) || is_match_opt_key(k)) continue;
        CFTypeRef iv = CFDictionaryGetValue(item, k);
        if (!iv || !cf_equal(iv, vs[i])) ok = false;
    }
    free(ks); free(vs);
    return ok;
}
static bool query_has_class(CFDictionaryRef q) {
    CFTypeRef c = CFDictionaryGetValue(q, kSecClass);
    return c && CFGetTypeID(c) == CFStringGetTypeID();
}
static bool known_class(CFStringRef c) {
    return cf_equal(c, kSecClassGenericPassword) || cf_equal(c, kSecClassInternetPassword) || cf_equal(c, kSecClassCertificate) || cf_equal(c, kSecClassKey) || cf_equal(c, kSecClassIdentity);
}

extern SecKeyRef SecKeyCreateWithData(CFDataRef keyData, CFDictionaryRef attributes, CFErrorRef *error);
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDictionaryRef SecKeyCopyAttributes(SecKeyRef key);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
extern SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef allocator, CFDataRef data);
extern SecIdentityRef SecIdentityCreate(CFAllocatorRef allocator, SecCertificateRef certificate, SecKeyRef privateKey);
extern CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef certificate);
extern CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef certificate);
extern CFDataRef SecCertificateCopySerialNumberData(SecCertificateRef certificate, CFErrorRef *error);
extern unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
static bool is_internal_key(CFStringRef k) {
    char buf[16];
    if (!k || CFGetTypeID(k) != CFStringGetTypeID()) return false;
    if (!CFStringGetCString(k, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
    return strncmp(buf, "__eden_", 7) == 0;
}

static char *path_from_ref(CFTypeRef v) {
    if (!v) return NULL;
    if (CFGetTypeID(v) == SecKeychainGetTypeID()) {
        const char *p = ((struct __SecKeychain *)v)->path;
        if (!p) return NULL;
        char *r = malloc(strlen(p) + 1);
        if (r) strcpy(r, p);
        return r;
    }
    if (CFGetTypeID(v) == CFArrayGetTypeID()) {
        if (CFArrayGetCount((CFArrayRef)v) == 0) return NULL;
        return path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)v, 0));
    }
    if (CFGetTypeID(v) == CFStringGetTypeID()) {
        char buf[1024];
        if (!CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
        char *r = malloc(strlen(buf) + 1);
        if (r) strcpy(r, buf);
        return r;
    }
    return NULL;
}
static CFMutableArrayRef paths_from_dict(CFDictionaryRef dict) {
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFTypeRef sl = dict ? CFDictionaryGetValue(dict, kSecMatchSearchList) : NULL;
    if (sl && CFGetTypeID(sl) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)sl) > 0) {
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)sl); i++) {
            char *p = path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)sl, i));
            if (p) {
                CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
                if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
                free(p);
            }
        }
        if (CFArrayGetCount(out) > 0) return out;
    }
    CFTypeRef uk = dict ? CFDictionaryGetValue(dict, kSecUseKeychain) : NULL;
    if (uk && CFGetTypeID(uk) == CFArrayGetTypeID()) {
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)uk); i++) {
            char *p = path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)uk, i));
            if (p) {
                CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
                if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
                free(p);
            }
        }
    } else {
        char *p = path_from_ref(uk);
        if (p) {
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
            if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
            free(p);
        }
    }
    if (CFArrayGetCount(out) == 0) {
        char *p = default_keychain_path();
        if (p) {
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
            if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
            free(p);
        }
    }
    return out;
}
static char *path_at(CFArrayRef paths, CFIndex i) {
    CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(paths, i);
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
    char *r = malloc(strlen(buf) + 1);
    if (r) strcpy(r, buf);
    return r;
}
static CFTypeRef ref_for_item(CFDictionaryRef item, const char *kcpath);

static CFTypeRef ref_for_item(CFDictionaryRef item, const char *kcpath) {
    CFTypeRef cls = CFDictionaryGetValue(item, kSecClass);
    CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
    if (cls && cf_equal(cls, kSecClassIdentity) && dv && CFGetTypeID(dv) == CFDataGetTypeID()) {
        CFTypeRef kd = CFDictionaryGetValue(item, EKKEY);
        SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
        SecKeyRef key = (kd && CFGetTypeID(kd) == CFDataGetTypeID()) ? SecKeyCreateWithData((CFDataRef)kd, item, NULL) : NULL;
        SecIdentityRef id = (cert && key) ? SecIdentityCreate(kCFAllocatorDefault, cert, key) : NULL;
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
        if (id) return (CFTypeRef)id;
        return (CFTypeRef)(kcpath ? item_new_with_path(item, kcpath) : item_new_from_dict(item));
    }
    if (dv && CFGetTypeID(dv) == CFDataGetTypeID()) {
        if (cls && cf_equal(cls, kSecClassKey)) {
            SecKeyRef k = SecKeyCreateWithData((CFDataRef)dv, item, NULL);
            if (k) return (CFTypeRef)k;
        } else if (cls && cf_equal(cls, kSecClassCertificate)) {
            SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
            if (c) return (CFTypeRef)c;
        }
    }
    return (CFTypeRef)(kcpath ? item_new_with_path(item, kcpath) : item_new_from_dict(item));
}
static CFMutableDictionaryRef clean_attrs(CFDictionaryRef item) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex cnt = CFDictionaryGetCount(item);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(item, ks, vs);
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
        if (is_internal_key(k)) continue;
        if (cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        CFDictionarySetValue(d, k, vs[i]);
    }
    free(ks); free(vs);
    return d;
}
static bool ret_bool_value(CFTypeRef v) {
    if (!v) return false;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFBooleanGetTypeID()) return CFBooleanGetValue(v);
    if (t == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue(v, kCFNumberLongLongType, &x); return x != 0; }
    return false;
}
static int return_count(CFDictionaryRef q, bool *wd, bool *wa, bool *wr, bool *wp) {
    *wd = ret_bool_value(CFDictionaryGetValue(q, kSecReturnData));
    *wa = ret_bool_value(CFDictionaryGetValue(q, kSecReturnAttributes));
    *wr = ret_bool_value(CFDictionaryGetValue(q, kSecReturnRef));
    *wp = ret_bool_value(CFDictionaryGetValue(q, kSecReturnPersistentRef));
    return (*wd) + (*wa) + (*wr) + (*wp);
}
/* Host ReturnAttributes key sets per class (B102 golden): certificates
 * vends only class/label/subject/issuer/serial/SKID/pubkey-hash/type/
 * encoding; internet passwords never vend protocol/auth-type; keys never
 * vend creation/modification dates or sensitive/extractable. */
static CFMutableDictionaryRef return_attrs(CFDictionaryRef item) {
    CFMutableDictionaryRef d = clean_attrs(item);
    CFTypeRef cls = CFDictionaryGetValue(item, kSecClass);
    if (!d || !cls || CFGetTypeID(cls) != CFStringGetTypeID()) return d;
    if (cf_equal(cls, kSecClassCertificate)) {
        static CFStringRef keep[9];
        keep[0] = kSecClass; keep[1] = kSecAttrLabel; keep[2] = kSecAttrSubject;
        keep[3] = kSecAttrIssuer; keep[4] = kSecAttrSerialNumber; keep[5] = kSecAttrSubjectKeyID;
        keep[6] = kSecAttrPublicKeyHash; keep[7] = kSecAttrCertificateType; keep[8] = kSecAttrCertificateEncoding;
        CFIndex n = CFDictionaryGetCount(d);
        const void **ks = malloc(sizeof(void *) * (n ? n : 1));
        if (ks) {
            CFDictionaryGetKeysAndValues(d, ks, NULL);
            for (CFIndex i = 0; i < n; i++) {
                bool keepIt = false;
                for (int j = 0; j < 9; j++) if (cf_equal((CFStringRef)ks[i], keep[j])) { keepIt = true; break; }
                if (!keepIt) CFDictionaryRemoveValue(d, ks[i]);
            }
            free(ks);
        }
    } else if (cf_equal(cls, kSecClassInternetPassword)) {
        CFDictionaryRemoveValue(d, kSecAttrProtocol);
        CFDictionaryRemoveValue(d, kSecAttrAuthenticationType);
    } else if (cf_equal(cls, kSecClassKey)) {
        CFDictionaryRemoveValue(d, kSecAttrCreationDate);
        CFDictionaryRemoveValue(d, kSecAttrModificationDate);
        CFDictionaryRemoveValue(d, kSecAttrIsSensitive);
        CFDictionaryRemoveValue(d, kSecAttrIsExtractable);
    }
    return d;
}
static CFTypeRef make_return_value(CFDictionaryRef item, CFDictionaryRef query, const char *kcpath) {
    bool wd, wa, wr, wp;
    int n = return_count(query, &wd, &wa, &wr, &wp);
    if (n == 0) return NULL;
    if (n == 1) {
        if (wa) return (CFTypeRef)return_attrs(item);
        if (wd) {
            CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
            return dv ? (CFTypeRef)CFRetain(dv) : (CFTypeRef)CFDataCreate(kCFAllocatorDefault, NULL, 0);
        }
        if (wr) return ref_for_item(item, kcpath);
        return (CFTypeRef)persistent_for(item);
    }
    CFMutableDictionaryRef d = wa ? return_attrs(item) : CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (wd) {
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (dv) CFDictionarySetValue(d, kSecValueData, dv);
    }
    if (wr) {
        CFTypeRef it = ref_for_item(item, kcpath);
        if (it) { CFDictionarySetValue(d, kSecValueRef, it); CFRelease(it); }
    }
    if (wp) {
        CFDataRef pr = persistent_for(item);
        if (pr) { CFDictionarySetValue(d, kSecValuePersistentRef, pr); CFRelease(pr); }
    }
    return d;
}

static bool is_meta_key(CFStringRef k) {
    return is_return_key(k) || is_match_opt_key(k) || cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef);
}
static CFStringRef class_of_dict(CFDictionaryRef dict) {
    if (!dict || !is_dict(dict)) return NULL;
    CFTypeRef c = CFDictionaryGetValue(dict, kSecClass);
    if (c && CFGetTypeID(c) == CFStringGetTypeID()) return (CFStringRef)c;
    CFTypeRef vr = CFDictionaryGetValue(dict, kSecValueRef);
    if (vr) {
        CFTypeID t = CFGetTypeID(vr);
        if (t == SecKeyGetTypeID()) return kSecClassKey;
        if (t == SecCertificateGetTypeID()) return kSecClassCertificate;
        if (t == SecIdentityGetTypeID()) return kSecClassIdentity;
    }
    return NULL;
}
static bool attr_allowed(CFStringRef k, CFStringRef cls) {
    if (cf_equal(k, kSecClass)) return true;
    if (is_meta_key(k)) return true;
    if (cf_equal(k, CFSTR("sha1"))) return true;
    bool genp = cf_equal(cls, kSecClassGenericPassword);
    bool inet = cf_equal(cls, kSecClassInternetPassword);
    bool cert = cf_equal(cls, kSecClassCertificate);
    bool key = cf_equal(cls, kSecClassKey);
    bool idnt = cf_equal(cls, kSecClassIdentity);
    if (cf_equal(k, kSecAttrSynchronizable) || cf_equal(k, kSecAttrAccessible) || cf_equal(k, kSecAttrAccessControl) || cf_equal(k, kSecAttrAccessGroup) || cf_equal(k, kSecAttrLabel)) {
        if (cert && cf_equal(k, kSecAttrAccessGroup)) return true;
        return genp || inet || cert || key || idnt;
    }
    if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate) || cf_equal(k, kSecAttrDescription) || cf_equal(k, kSecAttrComment) || cf_equal(k, kSecAttrCreator) || cf_equal(k, kSecAttrType) || cf_equal(k, kSecAttrIsInvisible) || cf_equal(k, kSecAttrIsNegative) || cf_equal(k, kSecAttrAccount)) {
        return genp || inet || key || idnt;
    }
    if (cf_equal(k, kSecAttrAccess)) return genp || inet || key || idnt;
    if (cf_equal(k, kSecAttrService) || cf_equal(k, kSecAttrGeneric)) return genp;
    if (cf_equal(k, kSecAttrServer) || cf_equal(k, kSecAttrProtocol) || cf_equal(k, kSecAttrPort) || cf_equal(k, kSecAttrPath) || cf_equal(k, kSecAttrSecurityDomain) || cf_equal(k, kSecAttrAuthenticationType)) return inet;
    if (cf_equal(k, kSecAttrSubject) || cf_equal(k, kSecAttrIssuer) || cf_equal(k, kSecAttrSerialNumber) || cf_equal(k, kSecAttrSubjectKeyID) || cf_equal(k, kSecAttrPublicKeyHash) || cf_equal(k, kSecAttrCertificateType) || cf_equal(k, kSecAttrCertificateEncoding)) return cert || idnt;
    if (cf_equal(k, kSecAttrKeyClass) || cf_equal(k, kSecAttrApplicationLabel) || cf_equal(k, kSecAttrIsPermanent) || cf_equal(k, kSecAttrIsSensitive) || cf_equal(k, kSecAttrIsExtractable) || cf_equal(k, kSecAttrApplicationTag) || cf_equal(k, kSecAttrPRF) || cf_equal(k, kSecAttrSalt) || cf_equal(k, kSecAttrRounds) || cf_equal(k, kSecAttrKeySizeInBits) || cf_equal(k, kSecAttrEffectiveKeySize) || cf_equal(k, kSecAttrCanEncrypt) || cf_equal(k, kSecAttrCanDecrypt) || cf_equal(k, kSecAttrCanDerive) || cf_equal(k, kSecAttrCanSign) || cf_equal(k, kSecAttrCanVerify) || cf_equal(k, kSecAttrCanWrap) || cf_equal(k, kSecAttrCanUnwrap) || cf_equal(k, kSecAttrTokenID)) return key || idnt;
    return false;
}
static OSStatus validate_attrs(CFDictionaryRef dict, CFStringRef cls) {
    CFIndex cnt = CFDictionaryGetCount(dict);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(dict, ks, NULL);
    OSStatus st = 0;
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { st = ERR_PARAM; break; }
        if (is_internal_key(k)) { st = ERR_NO_SUCH_ATTR; break; }
        if (!attr_allowed(k, cls)) { st = ERR_NO_SUCH_ATTR; break; }
    }
    free(ks);
    return st;
}
static OSStatus validate_types(CFDictionaryRef dict, CFStringRef cls, bool isQuery) {
    CFIndex cnt = CFDictionaryGetCount(dict);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(dict, ks, vs);
    OSStatus st = 0;
    bool iskeyclass = cls && cf_equal(cls, kSecClassKey);
    for (CFIndex i = 0; i < cnt && st == 0; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        CFTypeRef v = vs[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { st = ERR_PARAM; break; }
        if (is_return_key(k) || cf_equal(k, kSecMatchLimit) || cf_equal(k, kSecMatchItemList) || cf_equal(k, kSecMatchSearchList) || cf_equal(k, kSecUseItemList) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        CFTypeID vt = v ? CFGetTypeID(v) : 0;
        if (cf_equal(k, kSecValueData)) { if (vt != CFDataGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrAccount)) { if (vt != CFStringGetTypeID() && vt != CFDataGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrService) || cf_equal(k, kSecAttrLabel) || cf_equal(k, kSecAttrServer) || cf_equal(k, kSecAttrProtocol) || cf_equal(k, kSecAttrAuthenticationType) || cf_equal(k, kSecAttrPath) || cf_equal(k, kSecAttrSecurityDomain) || cf_equal(k, kSecAttrDescription) || cf_equal(k, kSecAttrComment) || cf_equal(k, kSecAttrAccessGroup) || cf_equal(k, kSecAttrTokenID)) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrApplicationTag) || cf_equal(k, kSecAttrGeneric) || cf_equal(k, kSecAttrApplicationLabel) || cf_equal(k, kSecAttrSubject) || cf_equal(k, kSecAttrIssuer) || cf_equal(k, kSecAttrSerialNumber) || cf_equal(k, kSecAttrSubjectKeyID) || cf_equal(k, kSecAttrPublicKeyHash)) { if (vt != CFDataGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrPort) || cf_equal(k, kSecAttrKeySizeInBits) || cf_equal(k, kSecAttrEffectiveKeySize) || cf_equal(k, kSecAttrCertificateType) || cf_equal(k, kSecAttrCertificateEncoding) || cf_equal(k, kSecAttrCreator)) { if (vt != CFNumberGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrType)) { if (iskeyclass) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; } else if (vt != CFNumberGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrKeyClass)) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrIsInvisible) || cf_equal(k, kSecAttrIsNegative) || cf_equal(k, kSecAttrIsPermanent) || cf_equal(k, kSecAttrIsSensitive) || cf_equal(k, kSecAttrIsExtractable) || cf_equal(k, kSecAttrCanEncrypt) || cf_equal(k, kSecAttrCanDecrypt) || cf_equal(k, kSecAttrCanDerive) || cf_equal(k, kSecAttrCanSign) || cf_equal(k, kSecAttrCanVerify) || cf_equal(k, kSecAttrCanWrap) || cf_equal(k, kSecAttrCanUnwrap)) { if (vt != CFBooleanGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrSynchronizable)) {
            if (vt == CFBooleanGetTypeID() || vt == CFStringGetTypeID()) {}
            else st = ERR_PARAM;
        }
    }
    free(ks); free(vs);
    return st;
}
static OSStatus validate_query(CFDictionaryRef query, bool *hasClass) {
    if (!is_dict(query)) return ERR_PARAM;
    if (CFDictionaryGetValue(query, kSecValueData)) return ERR_PARAM;
    CFStringRef cls = class_of_dict(query);
    *hasClass = cls != NULL;
    if (cls && !known_class(cls)) return ERR_PARAM;
    { CFTypeRef sl = CFDictionaryGetValue(query, kSecMatchSearchList); if (sl && CFGetTypeID(sl) != CFArrayGetTypeID()) return ERR_PARAM; }
    { CFTypeRef sy = CFDictionaryGetValue(query, kSecAttrSynchronizable); if (sy && CFGetTypeID(sy) == CFBooleanGetTypeID() && CFBooleanGetValue(sy)) return ERR_PARAM; }
    if (!cls) {
        if (CFDictionaryGetValue(query, kSecValuePersistentRef)) return 0;
        return ERR_PARAM;
    }
    OSStatus st = validate_attrs(query, cls);
    if (st) return st;
    return validate_types(query, cls, true);
}
static int der_len(const uint8_t *p, CFIndex avail, CFIndex *hdr) {
    if (avail < 2) return -1;
    uint8_t b = p[1];
    if (b < 0x80) { *hdr = 2; return b; }
    int nb = b & 0x7f;
    if (nb == 0 || nb > 4 || avail < 2 + nb) return -1;
    int v = 0;
    for (int i = 0; i < nb; i++) v = (v << 8) | p[2 + i];
    *hdr = 2 + nb;
    return v;
}
static void enrich_cert(CFMutableDictionaryRef stored) {
    CFTypeRef dv = CFDictionaryGetValue(stored, kSecValueData);
    if (!dv || CFGetTypeID(dv) != CFDataGetTypeID()) return;
    SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
    if (!cert) return;
    CFDataRef subj = SecCertificateCopyNormalizedSubjectSequence(cert);
    if (subj) { CFDictionarySetValue(stored, kSecAttrSubject, subj); CFRelease(subj); }
    CFDataRef iss = SecCertificateCopyNormalizedIssuerSequence(cert);
    if (iss) { CFDictionarySetValue(stored, kSecAttrIssuer, iss); CFRelease(iss); }
    CFDataRef ser = SecCertificateCopySerialNumberData(cert, NULL);
    if (ser) { CFDictionarySetValue(stored, kSecAttrSerialNumber, ser); CFRelease(ser); }
    if (cert->spkiDer && cert->spkiDerLen > 0) {
        uint8_t hash[20];
        if (CC_SHA1(cert->spkiDer, (uint32_t)cert->spkiDerLen, hash)) {
            CFDataRef pk = CFDataCreate(kCFAllocatorDefault, hash, 20);
            if (pk) { CFDictionarySetValue(stored, kSecAttrPublicKeyHash, pk); CFRelease(pk); }
        }
    }
    long ctyp = 1;
    if (cert->tbs && cert->tbsLen > 2) {
        CFIndex thdr = 0;
        int tl = der_len(cert->tbs, cert->tbsLen, &thdr);
        if (tl > 0 && thdr + 4 <= cert->tbsLen && cert->tbs[thdr] == 0xA0) {
            CFIndex vh = 0;
            der_len(cert->tbs + thdr, cert->tbsLen - thdr, &vh);
            if (vh + 2 < cert->tbsLen - thdr) ctyp = (long)cert->tbs[thdr + vh + 2] + 1;
        }
    }
    CFNumberRef cn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &ctyp);
    if (cn) { CFDictionarySetValue(stored, kSecAttrCertificateType, cn); CFRelease(cn); }
    long cenc = 3;
    cn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &cenc);
    if (cn) { CFDictionarySetValue(stored, kSecAttrCertificateEncoding, cn); CFRelease(cn); }
    const uint8_t *der = CFDataGetBytePtr(dv); CFIndex dlen = CFDataGetLength(dv);
    static const uint8_t skidOid[5] = {0x06, 0x03, 0x55, 0x1d, 0x0e};
    for (CFIndex i = 0; i + 5 <= dlen; i++) {
        if (memcmp(der + i, skidOid, 5) != 0) continue;
        CFIndex hdr = 0; CFIndex pos = i + 5;
        int outer = der_len(der + pos, dlen - pos, &hdr);
        if (outer < 0) continue;
        pos += hdr;
        if (pos >= dlen || der[pos] != 0x04) continue;
        int inner = der_len(der + pos, dlen - pos, &hdr);
        if (inner < 0) continue;
        pos += hdr;
        int val = inner;
        if (pos + val <= dlen) {
            CFDataRef sk = CFDataCreate(kCFAllocatorDefault, der + pos, val);
            if (sk) { CFDictionarySetValue(stored, kSecAttrSubjectKeyID, sk); CFRelease(sk); }
        }
        break;
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel) && cert->cn) {
        CFStringRef lbl = CFStringCreateWithCString(kCFAllocatorDefault, cert->cn, kCFStringEncodingUTF8);
        if (lbl) { CFDictionarySetValue(stored, kSecAttrLabel, lbl); CFRelease(lbl); }
    }
    CFRelease(cert);
}
static void copy_key_attrs_if_absent(CFMutableDictionaryRef stored, CFDictionaryRef srcAttrs, SecKeyRef k) {
    if (!k) return;
    CFDictionaryRef ka = SecKeyCopyAttributes(k);
    if (!ka) return;
    CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
    for (int i = 0; i < 14; i++) {
        if (CFDictionaryGetValue(stored, keysList[i])) continue;
        if (srcAttrs && CFDictionaryGetValue(srcAttrs, keysList[i])) continue;
        CFTypeRef v = CFDictionaryGetValue(ka, keysList[i]);
        if (v) CFDictionarySetValue(stored, keysList[i], v);
    }
    CFRelease(ka);
}
static void enrich_key_data(CFMutableDictionaryRef stored, CFTypeRef datav) {
    if (!datav || CFGetTypeID(datav) != CFDataGetTypeID()) return;
    SecKeyRef k = SecKeyCreateWithData((CFDataRef)datav, stored, NULL);
    if (!k) return;
    CFDictionaryRef ka = SecKeyCopyAttributes(k);
    if (ka) {
        static CFStringRef const copyKeys[] = {NULL};
        (void)copyKeys;
        CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
        for (int i = 0; i < 14; i++) {
            if (CFDictionaryGetValue(stored, keysList[i])) continue;
            CFTypeRef v = CFDictionaryGetValue(ka, keysList[i]);
            if (v) CFDictionarySetValue(stored, keysList[i], v);
        }
        CFRelease(ka);
    }
    CFRelease(k);
}
static void enrich_item(CFMutableDictionaryRef stored) {
    CFTypeRef cls = CFDictionaryGetValue(stored, kSecClass);
    if (!cls) return;
    if (cf_equal(cls, kSecClassCertificate)) enrich_cert(stored);
    else if (cf_equal(cls, kSecClassKey)) enrich_key_data(stored, CFDictionaryGetValue(stored, kSecValueData));
    else if (cf_equal(cls, kSecClassIdentity)) {
        enrich_cert(stored);
        CFTypeRef kd = CFDictionaryGetValue(stored, EKKEY);
        if (kd) enrich_key_data(stored, kd);
    }
}

static OSStatus store_add(const char *path, CFMutableDictionaryRef stored, SecKeychainItemRef *outRef) {
    CFMutableArrayRef items = load_store(path);
    CFIndex cnt = CFDictionaryGetCount(stored);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(stored, ks, vs);
    bool dup = false;
    for (CFIndex i = 0; items && i < CFArrayGetCount(items) && !dup; i++) {
        CFDictionaryRef ex = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        CFTypeRef cls = CFDictionaryGetValue(stored, kSecClass);
        if (!cf_equal(CFDictionaryGetValue(ex, kSecClass), cls)) continue;
        CFStringRef prim[8];
        int nprim = 0;
        if (cls && cf_equal(cls, kSecClassGenericPassword)) {
            prim[nprim++] = kSecAttrService; prim[nprim++] = kSecAttrAccount; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassInternetPassword)) {
            prim[nprim++] = kSecAttrServer; prim[nprim++] = kSecAttrAccount; prim[nprim++] = kSecAttrPath;
            prim[nprim++] = kSecAttrProtocol; prim[nprim++] = kSecAttrPort; prim[nprim++] = kSecAttrSecurityDomain;
            prim[nprim++] = kSecAttrAuthenticationType; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassKey)) {
            prim[nprim++] = kSecAttrApplicationTag; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassCertificate)) {
            CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
            CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
            if (sd && ed && cf_equal(sd, ed)) { dup = true; break; }
            prim[nprim++] = kSecAttrSubject; prim[nprim++] = kSecAttrIssuer; prim[nprim++] = kSecAttrSerialNumber;
        } else if (cls && cf_equal(cls, kSecClassIdentity)) {
            CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
            CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
            CFTypeRef sk = CFDictionaryGetValue(stored, EKKEY);
            CFTypeRef ek = CFDictionaryGetValue(ex, EKKEY);
            CFTypeRef sat = CFDictionaryGetValue(stored, kSecAttrApplicationTag);
            CFTypeRef eat = CFDictionaryGetValue(ex, kSecAttrApplicationTag);
            if (sd && ed && cf_equal(sd, ed) && (!sk || !ek || cf_equal(sk, ek)) && (!sat || !eat || cf_equal(sat, eat))) { dup = true; break; }
            prim[nprim++] = kSecAttrApplicationTag;
        }
        int compared = 0;
        dup = true;
        if (nprim > 0) {
            for (int j = 0; j < nprim; j++) {
                CFTypeRef sv = CFDictionaryGetValue(stored, prim[j]);
                if (!sv) continue;
                compared++;
                CFTypeRef ev = CFDictionaryGetValue(ex, prim[j]);
                if (!ev || !cf_equal(ev, sv)) { dup = false; break; }
            }
            if (compared == 0) {
                dup = false;
                if (cls && (cf_equal(cls, kSecClassKey) || cf_equal(cls, kSecClassIdentity))) {
                    CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
                    CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
                    CFTypeRef sk = CFDictionaryGetValue(stored, EKKEY);
                    CFTypeRef ek = CFDictionaryGetValue(ex, EKKEY);
                    if (sd && ed && cf_equal(sd, ed) && (!sk || !ek || cf_equal(sk, ek))) dup = true;
                    if (!dup && sk && ek && cf_equal(sk, ek) && cf_equal(cls, kSecClassKey)) dup = true;
                }
            }
        } else {
            dup = true;
            for (CFIndex j = 0; j < cnt; j++) {
                CFStringRef k = (CFStringRef)ks[j];
                if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
                if (cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate) || cf_equal(k, kSecClass)) continue;
                CFTypeRef ev = CFDictionaryGetValue(ex, k);
                if (!ev || !cf_equal(ev, vs[j])) { dup = false; break; }
            }
        }
    }
    free(ks); free(vs);
    if (dup) { CFRelease(items); return ERR_DUPLICATE; }
    CFRelease(items);
    uint8_t *blob = NULL; size_t blen = 0;
    int rc = -1;
    int64_t rid = 0;
    if (serialize_item_dict(stored, &blob, &blen)) {
        rc = secd_add_item(path, blob, blen, &rid);
        free(blob);
    }
    if (rc == 0 && rid > 0) {
        long long r = (long long)rid;
        CFNumberRef rn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &r);
        if (rn) { CFDictionarySetValue(stored, ROWID_KEY, rn); CFRelease(rn); }
    }
    if (rc == 0 && outRef) *outRef = item_new_with_path(stored, path);
    return rc == 0 ? 0 : -36;
}

static bool primaries_dup(CFDictionaryRef a, CFDictionaryRef b, CFStringRef const *prim, int nprim) {
    bool any = false;
    for (int i = 0; i < nprim; i++) {
        CFTypeRef av = CFDictionaryGetValue(a, prim[i]);
        if (!av) continue;
        CFTypeRef bv = CFDictionaryGetValue(b, prim[i]);
        if (!bv || !cf_equal(av, bv)) return false;
        any = true;
    }
    return any;
}
static bool primary_dup(CFDictionaryRef a, CFDictionaryRef b) {
    CFTypeRef cls = CFDictionaryGetValue(a, kSecClass);
    if (!cls || !cf_equal(cls, CFDictionaryGetValue(b, kSecClass))) return false;
    if (cf_equal(cls, kSecClassGenericPassword)) {
        CFStringRef prim[3] = {kSecAttrService, kSecAttrAccount, kSecAttrAccessGroup};
        return primaries_dup(a, b, prim, 3);
    }
    if (cf_equal(cls, kSecClassInternetPassword)) {
        CFStringRef prim[8] = {kSecAttrServer, kSecAttrAccount, kSecAttrPath, kSecAttrProtocol, kSecAttrPort, kSecAttrSecurityDomain, kSecAttrAuthenticationType, kSecAttrAccessGroup};
        return primaries_dup(a, b, prim, 8);
    }
    if (cf_equal(cls, kSecClassKey)) {
        CFStringRef prim[2] = {kSecAttrApplicationTag, kSecAttrAccessGroup};
        if (primaries_dup(a, b, prim, 2)) return true;
        return data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData));
    }
    if (cf_equal(cls, kSecClassCertificate)) {
        if (data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData))) return true;
        CFStringRef prim[3] = {kSecAttrSubject, kSecAttrIssuer, kSecAttrSerialNumber};
        return primaries_dup(a, b, prim, 3);
    }
    if (cf_equal(cls, kSecClassIdentity)) {
        bool certEq = data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData));
        CFTypeRef ak = CFDictionaryGetValue(a, EKKEY), bk = CFDictionaryGetValue(b, EKKEY);
        CFTypeRef at = CFDictionaryGetValue(a, kSecAttrApplicationTag), bt = CFDictionaryGetValue(b, kSecAttrApplicationTag);
        return certEq && (!ak || !bk || cf_equal(ak, bk)) && (!at || !bt || cf_equal(at, bt));
    }
    return false;
}
static OSStatus SecItemAddOne(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result) {
    if (!is_dict(attributes)) return ERR_PARAM;
    CFTypeRef listv = CFDictionaryGetValue(attributes, kSecUseItemList);
    if (listv) {
        if (CFGetTypeID(listv) != CFArrayGetTypeID()) return ERR_PARAM;
        CFMutableArrayRef out = result ? CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks) : NULL;
        OSStatus st = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(listv); i++) {
            CFMutableDictionaryRef sub = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, attributes);
            CFDictionaryRemoveValue(sub, kSecUseItemList);
            CFDictionarySetValue(sub, kSecValueRef, CFArrayGetValueAtIndex(listv, i));
            CFTypeRef elemRes = NULL;
            st = SecItemAddOne(sub, result ? &elemRes : NULL);
            if (elemRes) { if (out) CFArrayAppendValue(out, elemRes); CFRelease(elemRes); }
            CFRelease(sub);
            if (st != 0) break;
        }
        if (result) {
            if (st == 0 && out) *result = (CFTypeRef)out;
            else if (out) CFRelease(out);
        }
        return st;
    }
    return SecItemAddOne(attributes, result);
}
static OSStatus SecItemAddOne(CFDictionaryRef attributes, CFTypeRef *result) {
    if (!is_dict(attributes)) return ERR_PARAM;
    CFStringRef cls = class_of_dict(attributes);
    if (!cls || !known_class(cls)) return ERR_PARAM;
    CFTypeRef vref = CFDictionaryGetValue(attributes, kSecValueRef);
    if (vref) {
        CFTypeID vt = CFGetTypeID(vref);
        if (vt == SecKeyGetTypeID() && !cf_equal(cls, kSecClassKey)) return ERR_PARAM;
        if (vt == SecCertificateGetTypeID() && !cf_equal(cls, kSecClassCertificate)) return ERR_PARAM;
        if (vt == SecIdentityGetTypeID() && !cf_equal(cls, kSecClassIdentity)) return ERR_PARAM;
    }
    OSStatus vst = validate_attrs(attributes, cls);
    if (vst) return vst;
    vst = validate_types(attributes, cls, false);
    if (vst) return vst;
    if (cf_equal(cls, kSecClassCertificate)) {
        if (!CFDictionaryGetValue(attributes, kSecValueData) && !vref) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassKey)) {
        if (!CFDictionaryGetValue(attributes, kSecValueData) && !vref) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassIdentity)) {
        if (!vref || CFGetTypeID(vref) != SecIdentityGetTypeID()) return ERR_PARAM;
    }
    CFMutableDictionaryRef stored = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex cnt = CFDictionaryGetCount(attributes);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributes, ks, vs);
    CFDataRef converted = NULL;
    CFDataRef convertedKey = NULL;
    if (vref && CFGetTypeID(vref) == SecKeyGetTypeID()) {
        converted = SecKeyCopyExternalRepresentation((SecKeyRef)vref, NULL);
        copy_key_attrs_if_absent(stored, attributes, (SecKeyRef)vref);
    } else if (vref && CFGetTypeID(vref) == SecCertificateGetTypeID()) {
        converted = SecCertificateCopyData((SecCertificateRef)vref);
    } else if (vref && CFGetTypeID(vref) == SecIdentityGetTypeID()) {
        SecCertificateRef cert = NULL; SecKeyRef key = NULL;
        SecIdentityCopyCertificate((SecIdentityRef)vref, &cert);
        SecIdentityCopyPrivateKey((SecIdentityRef)vref, &key);
        converted = cert ? SecCertificateCopyData(cert) : NULL;
        convertedKey = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
        if (key) copy_key_attrs_if_absent(stored, attributes, key);
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
    }
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
        if ((is_return_key(k) || is_match_opt_key(k)) && !cf_equal(k, kSecAttrSynchronizable)) continue;
        if (cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
        if (cf_equal(k, CFSTR("sha1"))) continue;
        CFDictionarySetValue(stored, k, vs[i]);
    }
    free(ks); free(vs);
    CFDictionarySetValue(stored, kSecClass, cls);
    if (converted) { CFDictionarySetValue(stored, kSecValueData, converted); CFRelease(converted); }
    if (convertedKey) { CFDictionarySetValue(stored, EKKEY, convertedKey); CFRelease(convertedKey); }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(stored, kSecAttrCreationDate, now);
        CFDictionarySetValue(stored, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    enrich_item(stored);
    if (!CFDictionaryGetValue(stored, kSecAttrLabel) && cf_equal(cls, kSecClassKey)) {
        CFTypeRef alab = CFDictionaryGetValue(stored, kSecAttrApplicationLabel);
        if (alab) CFDictionarySetValue(stored, kSecAttrLabel, alab);
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel)) {
        CFTypeRef lbl = NULL;
        if (cf_equal(cls, kSecClassInternetPassword)) lbl = CFDictionaryGetValue(stored, kSecAttrServer);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrService);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrAccount);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrApplicationTag);
        if (lbl && CFGetTypeID(lbl) == CFStringGetTypeID()) CFDictionarySetValue(stored, kSecAttrLabel, lbl);
    }
    CFMutableArrayRef paths = paths_from_dict(attributes);
    char *path = path_at(paths, 0);
    CFRelease(paths);
    OSStatus st = store_add(path, stored, NULL);
    if (st == 0 && cf_equal(cls, kSecClassIdentity)) {
        CFTypeRef cdv = CFDictionaryGetValue(stored, kSecValueData);
        CFTypeRef kdv = CFDictionaryGetValue(stored, EKKEY);
        if (cdv) {
            CFMutableDictionaryRef comp = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)clean_attrs(stored));
            CFDictionarySetValue(comp, kSecClass, kSecClassCertificate);
            CFDictionarySetValue(comp, kSecValueData, cdv);
            CFDictionaryRemoveValue(comp, kSecAttrKeyClass);
            CFDictionaryRemoveValue(comp, kSecAttrKeyType);
            CFDictionaryRemoveValue(comp, kSecAttrApplicationTag);
            store_add(path, comp, NULL);
            CFRelease(comp);
        }
        if (kdv) {
            CFMutableDictionaryRef comp = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)clean_attrs(stored));
            CFDictionarySetValue(comp, kSecClass, kSecClassKey);
            CFDictionarySetValue(comp, kSecValueData, kdv);
            CFDictionaryRemoveValue(comp, kSecAttrSubject);
            CFDictionaryRemoveValue(comp, kSecAttrIssuer);
            CFDictionaryRemoveValue(comp, kSecAttrSerialNumber);
            CFDictionaryRemoveValue(comp, kSecAttrCertificateType);
            CFDictionaryRemoveValue(comp, kSecAttrCertificateEncoding);
            CFDictionaryRemoveValue(comp, kSecAttrPublicKeyHash);
            CFDictionaryRemoveValue(comp, kSecAttrSubjectKeyID);
            enrich_item(comp);
            store_add(path, comp, NULL);
            CFRelease(comp);
        }
    }
    if (st == 0 && result) {
        bool wd, wa, wr, wp;
        int n = return_count(attributes, &wd, &wa, &wr, &wp);
        *result = n > 0 ? make_return_value(stored, attributes, path) : ref_for_item(stored, path);
    }
    free(path);
    CFRelease(stored);
    return st;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result) {
    CFTypeRef tmpResult = NULL;
    if (!result) result = &tmpResult;
    if (!is_dict(query)) return ERR_PARAM;
    *result = NULL;
    bool hasClass = false;
    OSStatus vst = validate_query(query, &hasClass);
    if (vst) return vst;
    bool wd, wa, wr, wp;
    int nret = return_count(query, &wd, &wa, &wr, &wp);
    long maxResults = 1;
    bool arrayMode = false;
    CFTypeRef limv = CFDictionaryGetValue(query, kSecMatchLimit);
    if (limv) {
        if (CFGetTypeID(limv) == CFStringGetTypeID()) {
            if (cf_equal(limv, kSecMatchLimitAll)) { arrayMode = true; maxResults = 0x3fffffff; }
        } else if (CFGetTypeID(limv) == CFNumberGetTypeID()) {
            long long x = 0;
            CFNumberGetValue(limv, kCFNumberLongLongType, &x);
            if (x < 0) return ERR_PARAM;
            if (x == 0) return ERR_NOT_FOUND;
            if (x > 1) { arrayMode = true; maxResults = (long)x; }
        } else return ERR_PARAM;
    }
    CFMutableArrayRef paths = paths_from_dict(query);
    CFMutableArrayRef arr = arrayMode ? CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks) : NULL;
    bool found = false;
    long got = 0;
    for (CFIndex pi = 0; pi < (paths ? CFArrayGetCount(paths) : 0); pi++) {
        char *p = path_at(paths, pi);
        if (!p) continue;
        CFMutableArrayRef items = load_store(p);
        for (CFIndex i = 0; items && i < CFArrayGetCount(items); i++) {
            CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (!item_matches(item, query)) continue;
            found = true;
            if (nret == 0) {
                CFTypeRef rv = ref_for_item(item, p);
                if (!arrayMode) { *result = rv; break; }
                if (rv) {
                    CFArrayAppendValue(arr, rv);
                    CFRelease(rv);
                    got++;
                    if (got >= maxResults) break;
                }
                continue;
            }
            CFTypeRef rv = make_return_value(item, query, p);
            if (!rv) continue;
            if (arrayMode) {
                CFArrayAppendValue(arr, rv);
                CFRelease(rv);
                got++;
                if (got >= maxResults) break;
            } else {
                *result = rv;
                break;
            }
        }
        if (items) CFRelease(items);
        free(p);
        if ((!arrayMode && found) || (arrayMode && got >= maxResults)) break;
    }
    if (paths) CFRelease(paths);
    if (!found) {
        if (arr) CFRelease(arr);
        return ERR_NOT_FOUND;
    }
    if (arrayMode) {
        *result = (CFTypeRef)arr;
    }
    if (*result == tmpResult && tmpResult) CFRelease(tmpResult);
    return 0;
}

OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate) {
    if (!is_dict(query) || !is_dict(attributesToUpdate)) return ERR_PARAM;
    bool hasClass = false;
    OSStatus vst = validate_query(query, &hasClass);
    if (vst || !hasClass) return ERR_PARAM;
    CFStringRef cls = class_of_dict(query);
    CFIndex cnt = CFDictionaryGetCount(attributesToUpdate);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributesToUpdate, ks, vs);
    for (CFIndex j = 0; j < cnt; j++) {
        CFStringRef k = (CFStringRef)ks[j];
        if (CFGetTypeID(k) != CFStringGetTypeID() || cf_equal(k, kSecClass) || is_return_key(k) || is_match_opt_key(k) || cf_equal(k, kSecValuePersistentRef)) {
            free(ks); free(vs);
            return ERR_PARAM;
        }
    }
    vst = validate_attrs(attributesToUpdate, cls);
    if (vst) { free(ks); free(vs); return vst; }
    vst = validate_types(attributesToUpdate, cls, false);
    if (vst) { free(ks); free(vs); return vst; }
    CFDataRef converted = NULL;
    CFDataRef convertedKey = NULL;
    CFMutableDictionaryRef urefKeyAttrs = NULL;
    CFTypeRef uref = CFDictionaryGetValue(attributesToUpdate, kSecValueRef);
    if (uref) {
        CFTypeID vt = CFGetTypeID(uref);
        bool bad = (vt == SecKeyGetTypeID() && !cf_equal(cls, kSecClassKey)) ||
                   (vt == SecCertificateGetTypeID() && !cf_equal(cls, kSecClassCertificate)) ||
                   (vt == SecIdentityGetTypeID() && !cf_equal(cls, kSecClassIdentity));
        if (bad) { free(ks); free(vs); return ERR_PARAM; }
        if (vt == SecKeyGetTypeID()) {
            converted = SecKeyCopyExternalRepresentation((SecKeyRef)uref, NULL);
            { CFDictionaryRef ka = SecKeyCopyAttributes((SecKeyRef)uref); if (ka) { urefKeyAttrs = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, ka); CFRelease(ka); } }
        }
        else if (vt == SecCertificateGetTypeID()) converted = SecCertificateCopyData((SecCertificateRef)uref);
        else if (vt == SecIdentityGetTypeID()) {
            SecCertificateRef cert = NULL; SecKeyRef key = NULL;
            SecIdentityCopyCertificate((SecIdentityRef)uref, &cert);
            SecIdentityCopyPrivateKey((SecIdentityRef)uref, &key);
            converted = cert ? SecCertificateCopyData(cert) : NULL;
            convertedKey = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
            if (key) { CFDictionaryRef ka = SecKeyCopyAttributes(key); if (ka) { urefKeyAttrs = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, ka); CFRelease(ka); } }
            if (cert) CFRelease(cert);
            if (key) CFRelease(key);
        }
    }
    CFMutableArrayRef paths = paths_from_dict(query);
    bool any = false;
    int rc = 0;
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char *path = path_at(paths, pi);
        if (!path) continue;
        CFMutableArrayRef items = load_store(path);
        CFMutableArrayRef newItems = CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, items);
        bool storeAny = false;
        OSStatus dupSt = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(items) && dupSt == 0; i++) {
            CFDictionaryRef orig = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (!item_matches(orig, query)) continue;
            storeAny = true;
            any = true;
            CFMutableDictionaryRef item = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, orig);
            for (CFIndex j = 0; j < cnt; j++) {
                CFStringRef k = (CFStringRef)ks[j];
                if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
                if (cf_equal(k, kSecValueRef)) continue;
                CFDictionarySetValue(item, k, vs[j]);
            }
            if (converted) CFDictionarySetValue(item, kSecValueData, converted);
            if (convertedKey) CFDictionarySetValue(item, EKKEY, convertedKey);
            if (urefKeyAttrs) {
                CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
                for (int qi = 0; qi < 14; qi++) {
                    if (CFDictionaryGetValue(attributesToUpdate, keysList[qi])) continue;
                    CFTypeRef qv = CFDictionaryGetValue(urefKeyAttrs, keysList[qi]);
                    if (qv && !CFDictionaryGetValue(item, keysList[qi])) CFDictionarySetValue(item, keysList[qi], qv);
                    else if (qv && (cf_equal(cls, kSecClassKey) || cf_equal(cls, kSecClassIdentity))) CFDictionarySetValue(item, keysList[qi], qv);
                }
            }
            enrich_item(item);
            CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
            if (now) { CFDictionarySetValue(item, kSecAttrModificationDate, now); CFRelease(now); }
            CFArraySetValueAtIndex(newItems, i, item);
            for (CFIndex m = 0; m < CFArrayGetCount(newItems); m++) {
                if (m == i) continue;
                if (primary_dup(item, (CFDictionaryRef)CFArrayGetValueAtIndex(newItems, m))) { dupSt = ERR_DUPLICATE; break; }
            }
            CFRelease(item);
        }
        if (dupSt) { CFRelease(items); CFRelease(newItems); free(path); CFRelease(paths); free(ks); free(vs); if (converted) CFRelease(converted); if (convertedKey) CFRelease(convertedKey); if (urefKeyAttrs) CFRelease(urefKeyAttrs); return dupSt; }
        if (storeAny) {
            bool all_atomic = true;
            for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
                CFDictionaryRef orig = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
                CFDictionaryRef upd = (CFDictionaryRef)CFArrayGetValueAtIndex(newItems, i);
                if (orig == upd) continue;
                int64_t rid = item_rowid(orig);
                if (rid <= 0) { all_atomic = false; break; }
                uint8_t *blob = NULL; size_t blen = 0;
                if (!serialize_item_dict(upd, &blob, &blen) || secd_update_item(path, rid, blob, blen) != 0) {
                    free(blob); rc = -36; break;
                }
                free(blob);
            }
            if (!all_atomic && save_store(path, newItems)) rc = -36;
        }
        CFRelease(items);
        CFRelease(newItems);
        free(path);
    }
    CFRelease(paths);
    free(ks); free(vs);
    if (converted) CFRelease(converted);
    if (convertedKey) CFRelease(convertedKey);
    if (urefKeyAttrs) CFRelease(urefKeyAttrs);
    if (!any) return ERR_NOT_FOUND;
    return rc == 0 ? 0 : -36;
}

OSStatus SecItemDelete(CFDictionaryRef query) {
    if (!is_dict(query)) return ERR_PARAM;
    {
        bool hasClass = false;
        OSStatus vst = validate_query(query, &hasClass);
        if (vst) return vst;
    }
    CFMutableArrayRef paths = paths_from_dict(query);
    bool any = false;
    int rc = 0;
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char *path = path_at(paths, pi);
        if (!path) continue;
        CFMutableArrayRef items = load_store(path);
        bool need_full_save = false;
        for (CFIndex i = (CFIndex)CFArrayGetCount(items) - 1; i >= 0; i--) {
            CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (item_matches(item, query)) {
                int64_t rid = item_rowid(item);
                if (rid > 0) {
                    if (secd_delete_item(path, rid) != 0) rc = -36;
                } else {
                    need_full_save = true;
                }
                CFArrayRemoveValueAtIndex(items, i);
                any = true;
            }
        }
        if (need_full_save && save_store(path, items)) rc = -36;
        CFRelease(items);
        free(path);
    }
    CFRelease(paths);
    if (!any) return ERR_NOT_FOUND;
    return rc == 0 ? 0 : -36;
}

SecIdentityRef SecIdentityCopyPreferred(CFStringRef name, CFArrayRef keyUsage, CFArrayRef validIssuers) {
    (void)keyUsage; (void)validIssuers;
    return sec_identity_preferred_lookup(name);
}

static SecKeychainRef kc_new(const char *path) {
    ensure_types();
    SecKeychainRef kc = (SecKeychainRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, kcTypeID, sizeof(struct __SecKeychain) - sizeof(SecRuntimeBase), NULL);
    if (!kc) return NULL;
    kc->magic = KC_MAGIC;
    kc->path = malloc(strlen(path) + 1);
    if (kc->path) strcpy(kc->path, path);
    kc->locked = false;
    kc->setVersion = 1;
    kc->setLockOnSleep = true;
    kc->setUseLockInterval = false;
    kc->setLockInterval = 0;
    return kc;
}
static bool is_kc(CFTypeRef o) {
    if (!o) return false;
    if (((struct __SecKeychain *)o)->magic == KC_MAGIC) return true;
    return CFGetTypeID(o) == SecKeychainGetTypeID();
}
static const char *kc_path(SecKeychainRef kc, char *buf, size_t bufsz) {
    if (kc && is_kc(kc) && ((struct __SecKeychain *)kc)->path) return ((struct __SecKeychain *)kc)->path;
    char *p = default_keychain_path();
    snprintf(buf, bufsz, "%s", p ? p : "");
    free(p);
    return buf;
}

OSStatus SecKeychainOpen(const char *pathName, SecKeychainRef *keychain) {
    if (!keychain) return ERR_PARAM;
    char *path = NULL;
    if (pathName) path = malloc(strlen(pathName) + 1);
    if (path) strcpy(path, pathName);
    else path = default_keychain_path();
    if (!path) return ERR_PARAM;
    *keychain = kc_new(path);
    free(path);
    return *keychain ? 0 : -36;
}

OSStatus SecKeychainCreate(const char *pathName, uint32_t passwordLength, const void *password, bool promptUser, void *initialAccess, SecKeychainRef *keychain) {
    (void)promptUser; (void)initialAccess;
    if (!keychain) return ERR_PARAM;
    if (!pathName || !pathName[0]) return ERR_PARAM;
    if (!promptUser && passwordLength == 0) return ERR_PARAM;
    char *path = NULL;
    if (pathName) path = malloc(strlen(pathName) + 1);
    if (path) strcpy(path, pathName);
    else path = default_keychain_path();
    if (!path) return ERR_PARAM;
    struct stat stb;
    if (stat(path, &stb) == 0) {
        free(path);
        return ERR_DUPLICATE_KEYCHAIN;
    }
    mkdir_parent(path);
    int rc = secd_create(path, passwordLength ? (const char *)password : NULL, passwordLength);
    if (rc) { free(path); return -36; }
    *keychain = kc_new(path);
    free(path);
    return *keychain ? 0 : -36;
}

OSStatus SecKeychainGetStatus(SecKeychainRef keychain, SecKeychainStatus *status) {
    if (!is_kc(keychain) || !status) return ERR_PARAM;
    { struct stat stb; const char *kp = ((struct __SecKeychain *)keychain)->path; if (!kp || stat(kp, &stb) != 0) return -25294; }
    /* <Security/SecKeychain.h> flag values: the file-backed keychain is
       always readable and writable; unlock state follows the lock. */
    enum { kSecUnlockStateStatus = 1, kSecReadPermStatus = 2, kSecWritePermStatus = 4 };
    *status = kSecReadPermStatus | kSecWritePermStatus;
    if (!((struct __SecKeychain *)keychain)->locked) *status |= kSecUnlockStateStatus;
    return 0;
}
OSStatus SecKeychainLock(SecKeychainRef keychain) {
    if (!is_kc(keychain)) return ERR_PARAM;
    ((struct __SecKeychain *)keychain)->locked = true;
    if (((struct __SecKeychain *)keychain)->path) secd_lock(((struct __SecKeychain *)keychain)->path);
    return 0;
}
OSStatus SecKeychainUnlock(SecKeychainRef keychain, uint32_t passwordLength, const void *password, bool usePassword) {
    if (!is_kc(keychain)) return ERR_PARAM;
    if (usePassword) {
        OSStatus st = kc_check_password(((struct __SecKeychain *)keychain)->path, passwordLength, password);
        if (st) return st;
        secd_unlock(((struct __SecKeychain *)keychain)->path, (const char *)password, passwordLength);
    } else if (((struct __SecKeychain *)keychain)->path) {
        secd_unlock(((struct __SecKeychain *)keychain)->path, NULL, 0);
    }
    ((struct __SecKeychain *)keychain)->locked = false;
    return 0;
}
OSStatus SecKeychainSetUserInteractionAllowed(bool state) {
    uiAllowed = state;
    return 0;
}
OSStatus SecKeychainClose(SecKeychainRef keychain) {
    (void)keychain;
    return 0;
}

static CFStringRef cfstr_from_bytes(const char *p, uint32_t len) {
    char *tmp = malloc(len + 1);
    if (!tmp) return NULL;
    if (len) memcpy(tmp, p, len);
    tmp[len] = 0;
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
    free(tmp);
    return s;
}
static bool keychain_item_matches_legacy(CFDictionaryRef item, CFStringRef cls, CFStringRef *keys, CFTypeRef *vals, int nkeys) {
    CFTypeRef c = CFDictionaryGetValue(item, kSecClass);
    if (!c || !cf_equal(c, cls)) return false;
    for (int i = 0; i < nkeys; i++) {
        if (!keys[i]) continue;
        CFTypeRef iv = CFDictionaryGetValue(item, keys[i]);
        if (!iv || !cf_equal(iv, vals[i])) return false;
    }
    return true;
}
static OSStatus legacy_find(SecKeychainRef kc, CFStringRef cls, CFStringRef *keys, CFTypeRef *vals, int nkeys, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    if (kc && is_kc(kc) && ((struct __SecKeychain *)kc)->locked && passwordData) return -25308;
    char buf[1024];
    const char *path = kc_path(kc, buf, sizeof buf);
    char *pathcopy = malloc(strlen(path) + 1);
    strcpy(pathcopy, path);
    CFMutableArrayRef items = load_store(pathcopy);
    free(pathcopy);
    OSStatus st = ERR_NOT_FOUND;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (!keychain_item_matches_legacy(item, cls, keys, vals, nkeys)) continue;
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (passwordData) {
            CFIndex dl = dv ? CFDataGetLength(dv) : 0;
            uint8_t *copy = malloc(dl ? (size_t)dl : 1);
            if (dl) memcpy(copy, CFDataGetBytePtr(dv), (size_t)dl);
            *passwordData = copy;
            if (passwordLength) *passwordLength = (uint32_t)dl;
        } else if (passwordLength) {
            *passwordLength = 0;
        }
        if (itemRef) *itemRef = item_new_with_path(item, path);
        st = 0;
        break;
    }
    CFRelease(items);
    return st;
}
static OSStatus legacy_add(SecKeychainRef kc, CFMutableDictionaryRef stored, SecKeychainItemRef *itemRef) {
    char buf[1024];
    const char *path = kc_path(kc, buf, sizeof buf);
    char *pathcopy = malloc(strlen(path) + 1);
    strcpy(pathcopy, path);
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(stored, kSecAttrCreationDate, now);
        CFDictionarySetValue(stored, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel)) {
        CFTypeRef lbl = CFDictionaryGetValue(stored, kSecAttrServer);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrService);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrAccount);
        if (lbl) CFDictionarySetValue(stored, kSecAttrLabel, lbl);
    }
    SecKeychainItemRef ref = NULL;
    OSStatus st = store_add(pathcopy, stored, itemRef ? &ref : NULL);
    free(pathcopy);
    if (st == 0 && itemRef) *itemRef = ref;
    else if (ref) CFRelease(ref);
    return st;
}

OSStatus SecKeychainFindGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    CFStringRef keys[2] = {kSecAttrService, kSecAttrAccount};
    CFStringRef sv = serviceName ? cfstr_from_bytes(serviceName, serviceNameLength) : NULL;
    CFStringRef ac = accountName ? cfstr_from_bytes(accountName, accountNameLength) : NULL;
    CFTypeRef vals[2] = {(CFTypeRef)sv, (CFTypeRef)ac};
    int nk = 0;
    if (sv) nk = 1;
    if (sv && ac) nk = 2;
    else if (ac && !sv) { keys[0] = kSecAttrAccount; vals[0] = (CFTypeRef)ac; nk = 1; }
    OSStatus st = legacy_find(keychain, kSecClassGenericPassword, keys, vals, nk, passwordLength, passwordData, itemRef);
    if (sv) CFRelease(sv);
    if (ac) CFRelease(ac);
    return st;
}
OSStatus SecKeychainAddGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef) {
    if (!serviceName || !accountName) return ERR_PARAM;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    CFStringRef sv = cfstr_from_bytes(serviceName, serviceNameLength);
    CFStringRef ac = cfstr_from_bytes(accountName, accountNameLength);
    if (sv) CFDictionarySetValue(d, kSecAttrService, sv);
    if (ac) CFDictionarySetValue(d, kSecAttrAccount, ac);
    if (sv) CFRelease(sv);
    if (ac) CFRelease(ac);
    if (passwordData) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, passwordData, passwordLength);
        CFDictionarySetValue(d, kSecValueData, dd);
        CFRelease(dd);
    }
    OSStatus st = legacy_add(keychain, d, itemRef);
    CFRelease(d);
    return st;
}
static uint32_t auth_fourcc(uint32_t v) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return __builtin_bswap32(v);
#else
    return v;
#endif
}
static CFStringRef fourcc_string(uint32_t v) {
    char tmp[5];
    tmp[0] = (char)(v >> 24); tmp[1] = (char)(v >> 16); tmp[2] = (char)(v >> 8); tmp[3] = (char)v; tmp[4] = 0;
    return CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
}
OSStatus SecKeychainFindInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    CFStringRef keys[7];
    CFTypeRef vals[7];
    CFStringRef owned[7] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
    int nk = 0;
    if (serverName && serverNameLength) { owned[nk] = cfstr_from_bytes(serverName, serverNameLength); keys[nk] = kSecAttrServer; vals[nk] = owned[nk]; nk++; }
    if (securityDomain && securityDomainLength) { owned[nk] = cfstr_from_bytes(securityDomain, securityDomainLength); keys[nk] = kSecAttrSecurityDomain; vals[nk] = owned[nk]; nk++; }
    if (accountName && accountNameLength) { owned[nk] = cfstr_from_bytes(accountName, accountNameLength); keys[nk] = kSecAttrAccount; vals[nk] = owned[nk]; nk++; }
    if (path && pathLength) { owned[nk] = cfstr_from_bytes(path, pathLength); keys[nk] = kSecAttrPath; vals[nk] = owned[nk]; nk++; }
    long portv = port;
    CFNumberRef portn = NULL;
    if (port) { portn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &portv); keys[nk] = kSecAttrPort; vals[nk] = portn; nk++; }
    if (protocol) { owned[nk] = fourcc_string(protocol); keys[nk] = kSecAttrProtocol; vals[nk] = owned[nk]; nk++; }
    if (authenticationType) { owned[nk] = fourcc_string(auth_fourcc(authenticationType)); keys[nk] = kSecAttrAuthenticationType; vals[nk] = owned[nk]; nk++; }
    OSStatus st = legacy_find(keychain, kSecClassInternetPassword, keys, vals, nk, passwordLength, passwordData, itemRef);
    for (int i = 0; i < 7; i++) if (owned[i]) CFRelease(owned[i]);
    if (portn) CFRelease(portn);
    return st;
}
OSStatus SecKeychainAddInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef) {
    if (!serverName) return ERR_PARAM;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassInternetPassword);
    CFStringRef sv = cfstr_from_bytes(serverName, serverNameLength);
    if (sv) { CFDictionarySetValue(d, kSecAttrServer, sv); CFRelease(sv); }
    if (securityDomain && securityDomainLength) { CFStringRef s = cfstr_from_bytes(securityDomain, securityDomainLength); CFDictionarySetValue(d, kSecAttrSecurityDomain, s); CFRelease(s); }
    if (accountName && accountNameLength) { CFStringRef s = cfstr_from_bytes(accountName, accountNameLength); CFDictionarySetValue(d, kSecAttrAccount, s); CFRelease(s); }
    if (path && pathLength) { CFStringRef s = cfstr_from_bytes(path, pathLength); CFDictionarySetValue(d, kSecAttrPath, s); CFRelease(s); }
    if (port) { long pv = port; CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &pv); CFDictionarySetValue(d, kSecAttrPort, pn); CFRelease(pn); }
    if (protocol) { CFStringRef s = fourcc_string(protocol); CFDictionarySetValue(d, kSecAttrProtocol, s); CFRelease(s); }
    if (authenticationType) { CFStringRef s = fourcc_string(auth_fourcc(authenticationType)); CFDictionarySetValue(d, kSecAttrAuthenticationType, s); CFRelease(s); }
    if (passwordData) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, passwordData, passwordLength);
        CFDictionarySetValue(d, kSecValueData, dd);
        CFRelease(dd);
    }
    OSStatus st = legacy_add(keychain, d, itemRef);
    CFRelease(d);
    return st;
}

static bool cfstr_to_buf(CFStringRef s, char *buf, size_t n);
static CFIndex store_find_index(CFMutableArrayRef items, struct __SecKeychainItem *it);
OSStatus SecKeychainItemCopyContent(SecKeychainItemRef itemRef, uint32_t *itemClass, SecKeychainAttributeList *attrList, uint32_t *length, void **outData) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_PARAM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    if (it->kcpath) {
        char path[1024];
        if (cfstr_to_buf(it->kcpath, path, sizeof path)) {
            CFMutableArrayRef items = load_store(path);
            CFIndex idx = store_find_index(items, it);
            CFRelease(items);
            if (idx < 0) return -67701;
        }
    }
    if (itemClass) {
        CFTypeRef c = CFDictionaryGetValue(it->attrs, kSecClass);
        uint32_t v = 0;
        if (c && CFGetTypeID(c) == CFStringGetTypeID()) {
            char tmp[8] = {0};
            CFStringGetCString(c, tmp, sizeof tmp, kCFStringEncodingUTF8);
            v = ((uint32_t)(uint8_t)tmp[0] << 24) | ((uint32_t)(uint8_t)tmp[1] << 16) | ((uint32_t)(uint8_t)tmp[2] << 8) | (uint8_t)tmp[3];
        }
        *itemClass = v;
    }
    if (attrList && attrList->attr && attrList->count) {
        for (uint32_t i = 0; i < attrList->count; i++) {
            uint32_t tag = attrList->attr[i].tag;
            char tb[5];
            tb[0] = (char)(tag >> 24); tb[1] = (char)(tag >> 16); tb[2] = (char)(tag >> 8); tb[3] = (char)tag; tb[4] = 0;
            CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, tb, kCFStringEncodingUTF8);
            CFTypeRef v = key ? CFDictionaryGetValue(it->attrs, key) : NULL;
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
                CFIndex sl = CFStringGetLength(v);
                char *copy = malloc(sl + 1);
                if (copy) CFStringGetCString(v, copy, sl + 1, kCFStringEncodingUTF8);
                attrList->attr[i].data = copy;
                attrList->attr[i].length = (uint32_t)sl;
            } else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
                CFIndex dl = CFDataGetLength(v);
                uint8_t *copy = malloc(dl ? (size_t)dl : 1);
                if (dl) memcpy(copy, CFDataGetBytePtr(v), (size_t)dl);
                attrList->attr[i].data = copy;
                attrList->attr[i].length = (uint32_t)dl;
            } else if (v && CFGetTypeID(v) == CFDateGetTypeID()) {
                CFAbsoluteTime at = CFDateGetAbsoluteTime((CFDateRef)v) + kCFAbsoluteTimeIntervalSince1970;
                time_t secs = (time_t)at;
                struct tm tmv;
                gmtime_r(&secs, &tmv);
                char tmp[32];
                snprintf(tmp, sizeof tmp, "%04d%02d%02d%02d%02d%02dZ", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
                size_t nl = strlen(tmp);
                char *copy = malloc(nl + 1);
                if (copy) memcpy(copy, tmp, nl + 1);
                attrList->attr[i].data = copy;
                attrList->attr[i].length = (uint32_t)(nl + 1);
            } else {
                attrList->attr[i].data = NULL;
                attrList->attr[i].length = 0;
            }
            if (key) CFRelease(key);
        }
    }
    if (outData) {
        CFTypeRef dv = CFDictionaryGetValue(it->attrs, kSecValueData);
        CFIndex dl = (dv && CFGetTypeID(dv) == CFDataGetTypeID()) ? CFDataGetLength(dv) : 0;
        uint8_t *copy = malloc(dl ? (size_t)dl : 1);
        if (dl) memcpy(copy, CFDataGetBytePtr(dv), (size_t)dl);
        *outData = copy;
        if (length) *length = (uint32_t)dl;
    }
    return 0;
}
OSStatus SecKeychainItemFreeContent(SecKeychainAttributeList *attrList, void *data) {
    if (attrList && attrList->attr) {
        for (uint32_t i = 0; i < attrList->count; i++) free(attrList->attr[i].data);
    }
    free(data);
    return 0;
}

/* ---- extended legacy keychain surface (B37) ---- */
#include <time.h>

#define ERR_INVALID_KEYCHAIN -25295
#define ERR_BUFFER_TOO_SMALL -25301
#define ERR_NO_CLASS -25291
#define ERR_INVALID_ITEM -25304
#define ERR_INVALID_SEARCH -25305
#define ERR_AUTH_FAILED -25293

typedef struct __SecKeychainSearch *SecKeychainSearchRef;
struct __SecKeychainSearch {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableArrayRef items;
    CFIndex idx;
};
#define SEARCH_MAGIC 0x5ec00023u

typedef struct SecKeychainAttributeInfo { uint32_t count; uint32_t *tag; uint32_t *format; } SecKeychainAttributeInfo;
typedef struct SecKeychainSettings { uint32_t version; Boolean lockOnSleep; Boolean useLockInterval; uint32_t lockInterval; } SecKeychainSettings;
typedef int SecPreferencesDomain;
typedef uint32_t SecKeychainEvent, SecKeychainEventMask;
typedef struct SecKeychainCallbackInfo { uint32_t version; SecKeychainItemRef item; SecKeychainRef keychain; pid_t pid; } SecKeychainCallbackInfo;
typedef OSStatus (*SecKeychainCallback)(SecKeychainEvent, SecKeychainCallbackInfo *, void *);
typedef uint32_t SecItemClass;
typedef uint32_t CSSM_CSP_HANDLE;
typedef struct cssm_dl_db_handle { uint32_t DLHandle; uint32_t DBHandle; } CSSM_DL_DB_HANDLE;
struct cssm_db_unique_record;
typedef struct cssm_db_unique_record CSSM_DB_UNIQUE_RECORD;

enum { kSecPreferencesDomainUser = 0, kSecPreferencesDomainSystem = 1, kSecPreferencesDomainCommon = 2, kSecPreferencesDomainDynamic = 3 };

extern OSStatus SecAccessCreate(CFStringRef descriptor, CFArrayRef trustedlist, SecAccessRef *accessRef);
extern unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);

static SecKeychainRef g_default_kc = NULL;
static CFMutableArrayRef g_search_list = NULL;
static SecKeychainRef g_dom_default[4] = {NULL, NULL, NULL, NULL};
static CFMutableArrayRef g_dom_search[4] = {NULL, NULL, NULL, NULL};
static SecPreferencesDomain g_pref_domain = 0;
static SecKeychainSettings g_default_settings = {1, true, false, 0};
typedef struct { SecKeychainCallback cb; SecKeychainEventMask mask; void *ctx; } KcCallbackRec;
static KcCallbackRec g_callbacks[16];
static int g_callback_count = 0;
static CFTypeID searchTypeID = 0;
static pthread_once_t searchOnce = PTHREAD_ONCE_INIT;

static char *str_dup(const char *s) {
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}
static bool cfstr_to_buf(CFStringRef s, char *buf, size_t n) {
    return s && CFStringGetCString(s, buf, (CFIndex)n, kCFStringEncodingUTF8);
}
static SecKeychainRef kc_default(void) {
    if (!g_default_kc) {
        char *p = default_keychain_path();
        if (p) {
            struct stat stb;
            if (stat(p, &stb) != 0) {
                secd_create(p, NULL, 0);
            }
            g_default_kc = kc_new(p); free(p);
        }
    }
    return g_default_kc;
}
static char *kc_path_or_default(SecKeychainRef kc) {
    if (kc && is_kc(kc) && ((struct __SecKeychain *)kc)->path) return str_dup(((struct __SecKeychain *)kc)->path);
    return default_keychain_path();
}
static double uid_from_item(CFDictionaryRef item) {
    CFTypeRef d = CFDictionaryGetValue(item, kSecAttrCreationDate);
    return (d && CFGetTypeID(d) == CFDateGetTypeID()) ? CFDateGetAbsoluteTime(d) : 0;
}
static void item_attach(struct __SecKeychainItem *it, const char *path, CFDictionaryRef dict) {
    if (!it) return;
    if (path) it->kcpath = CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    it->uid = dict ? uid_from_item(dict) : 0;
}
static SecKeychainItemRef item_new_with_path(CFDictionaryRef dict, const char *path) {
    SecKeychainItemRef it = item_new_from_dict(dict);
    item_attach((struct __SecKeychainItem *)it, path, dict);
    return it;
}
static CFIndex store_find_index(CFMutableArrayRef items, struct __SecKeychainItem *it) {
    int64_t want_rid = it->attrs ? item_rowid(it->attrs) : 0;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (want_rid > 0 && item_rowid(d) == want_rid) return i;
        double u = uid_from_item(d);
        if (it->uid != 0 && u == it->uid) return i;
        if (it->uid == 0 && CFEqual(d, it->attrs)) return i;
    }
    return -1;
}
static CFStringRef key_from_tag(uint32_t tag) {
    char tb[5];
    tb[0] = (char)(tag >> 24); tb[1] = (char)(tag >> 16); tb[2] = (char)(tag >> 8); tb[3] = (char)tag; tb[4] = 0;
    return CFStringCreateWithCString(kCFAllocatorDefault, tb, kCFStringEncodingUTF8);
}
static bool tag_is_string(uint32_t tag) {
    static const uint32_t tags[] = {'svce','acct','srvr','path','sdmn','ptcl','atyp','desc','icmt','labl','gena','kcls'};
    for (size_t i = 0; i < sizeof tags / sizeof tags[0]; i++) if (tags[i] == tag) return true;
    return false;
}
static bool tag_is_number(uint32_t tag) {
    static const uint32_t tags[] = {'port','type','crtr','ctyp','cenc','psiz','esiz','prim'};
    for (size_t i = 0; i < sizeof tags / sizeof tags[0]; i++) if (tags[i] == tag) return true;
    return false;
}
static bool tag_is_bool(uint32_t tag) { return tag == 'invi' || tag == 'nega'; }
static CFTypeRef value_from_legacy(uint32_t tag, uint32_t len, const void *data) {
    if (!data) return NULL;
    if (tag_is_string(tag)) {
        CFStringRef s = CFStringCreateWithBytes(kCFAllocatorDefault, (const uint8_t *)data, len, kCFStringEncodingUTF8, false);
        if (s) return s;
    } else if (tag_is_number(tag) && (len == 4 || len == 8)) {
        unsigned long long v = 0;
        for (uint32_t i = 0; i < len; i++) v = (v << 8) | ((const uint8_t *)data)[i];
        long long sv = (long long)v;
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &sv);
    } else if (tag_is_bool(tag) && len == 4) {
        const uint8_t *b = (const uint8_t *)data;
        uint32_t v = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
        return v ? (CFTypeRef)CFRetain(kCFBooleanTrue) : (CFTypeRef)CFRetain(kCFBooleanFalse);
    }
    return CFDataCreate(kCFAllocatorDefault, (const uint8_t *)data, len);
}
static void *value_to_legacy(CFTypeRef v, uint32_t *len) {
    *len = 0;
    if (!v) return NULL;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        CFIndex n = CFStringGetLength(v);
        CFIndex cap = n * 4 + 1;
        char *buf = malloc((size_t)cap);
        if (!buf) return NULL;
        if (!CFStringGetCString(v, buf, cap, kCFStringEncodingUTF8)) { free(buf); return NULL; }
        *len = (uint32_t)strlen(buf);
        return buf;
    }
    if (t == CFDataGetTypeID()) {
        CFIndex n = CFDataGetLength(v);
        void *buf = malloc(n ? (size_t)n : 1);
        if (!buf) return NULL;
        if (n) memcpy(buf, CFDataGetBytePtr(v), (size_t)n);
        *len = (uint32_t)n;
        return buf;
    }
    if (t == CFNumberGetTypeID()) {
        long long x = 0;
        CFNumberGetValue(v, kCFNumberLongLongType, &x);
        uint32_t n = (x >= 0 && x <= 0xffffffffLL) ? 4 : 8;
        uint8_t *buf = malloc(n);
        if (!buf) return NULL;
        for (uint32_t i = 0; i < n; i++) buf[n - 1 - i] = (uint8_t)((unsigned long long)x >> (8 * i));
        *len = n;
        return buf;
    }
    if (t == CFBooleanGetTypeID()) {
        uint32_t x = CFBooleanGetValue(v) ? 1 : 0;
        uint8_t *buf = malloc(4);
        if (!buf) return NULL;
        buf[0] = 0; buf[1] = 0; buf[2] = 0; buf[3] = (uint8_t)x;
        *len = 4;
        return buf;
    }
    if (t == CFDateGetTypeID()) {
        CFAbsoluteTime at = CFDateGetAbsoluteTime(v) + kCFAbsoluteTimeIntervalSince1970;
        time_t secs = (time_t)at;
        struct tm tmv;
        gmtime_r(&secs, &tmv);
        char tmp[32];
        snprintf(tmp, sizeof tmp, "%04d%02d%02d%02d%02d%02dZ", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
        size_t n = strlen(tmp);
        char *buf = malloc(n);
        if (!buf) return NULL;
        memcpy(buf, tmp, n);
        *len = (uint32_t)n;
        return buf;
    }
    return NULL;
}
static CFStringRef class_string_from_itemclass(SecItemClass ic) {
    if (ic == 'genp') return kSecClassGenericPassword;
    if (ic == 'inet') return kSecClassInternetPassword;
    if (ic == 'keys') return kSecClassKey;
    if (ic == 'cert' || ic == 0x80001000) return kSecClassCertificate;
    return NULL;
}
static SecItemClass itemclass_from_class(CFStringRef cls) {
    if (cf_equal(cls, kSecClassGenericPassword)) return 'genp';
    if (cf_equal(cls, kSecClassInternetPassword)) return 'inet';
    if (cf_equal(cls, kSecClassKey)) return 'keys';
    if (cf_equal(cls, kSecClassCertificate)) return 0x80001000;
    if (cf_equal(cls, kSecClassIdentity)) return 'idnt';
    return 0;
}

static OSStatus kc_check_password(const char *path, uint32_t len, const void *pw) {
    if (!path) return 0;
    struct stat stb;
    if (stat(path, &stb) != 0) return 0;
    int rc = secd_verify_password(path, pw ? (const char *)pw : "", len);
    if (rc == -2) return ERR_AUTH_FAILED;
    return 0;
}
static void kc_write_password(const char *path, uint32_t len, const void *pw) {
    /* Salted PBKDF2-HMAC-SHA256 key verification is stored inside the encrypted SQLite3 DB;
     * never create unsalted .pw sidecar files. */
    (void)path; (void)len; (void)pw;
}

OSStatus SecKeychainCopyDefault(SecKeychainRef *keychain) {
    if (!keychain) return ERR_PARAM;
    SecKeychainRef d = kc_default();
    if (!d) return ERR_NO_KEYCHAIN;
    *keychain = (SecKeychainRef)CFRetain(d);
    return 0;
}
OSStatus SecKeychainSetDefault(SecKeychainRef keychain) {
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    SecKeychainRef n = NULL;
    if (keychain) n = (SecKeychainRef)CFRetain(keychain);
    else { char *p = default_keychain_path(); if (p) { n = kc_new(p); free(p); } }
    if (!n) return ERR_PARAM;
    if (g_default_kc) CFRelease(g_default_kc);
    g_default_kc = n;
    return 0;
}
OSStatus SecKeychainCopySearchList(CFArrayRef *searchList) {
    if (!searchList) return ERR_PARAM;
    if (g_search_list) {
        *searchList = CFArrayCreateCopy(kCFAllocatorDefault, g_search_list);
        return *searchList ? 0 : ERR_PARAM;
    }
    SecKeychainRef def = kc_default();
    if (!def) return ERR_NO_KEYCHAIN;
    const void *vals[1] = { def };
    *searchList = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    return *searchList ? 0 : -108;
}
OSStatus SecKeychainSetSearchList(CFArrayRef searchList) {
    if (!searchList || CFGetTypeID(searchList) != CFArrayGetTypeID()) return ERR_PARAM;
    for (CFIndex i = 0; i < CFArrayGetCount(searchList); i++)
        if (!is_kc(CFArrayGetValueAtIndex(searchList, i))) return ERR_PARAM;
    if (g_search_list) CFRelease(g_search_list);
    g_search_list = CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, searchList);
    return g_search_list ? 0 : -108;
}
static int domain_index(SecPreferencesDomain d) {
    return (d >= kSecPreferencesDomainUser && d <= kSecPreferencesDomainDynamic) ? (int)d : -1;
}
OSStatus SecKeychainCopyDomainDefault(SecPreferencesDomain domain, SecKeychainRef *keychain) {
    if (!keychain) return ERR_PARAM;
    int di = domain_index(domain);
    if (di < 0) return ERR_PARAM;
    SecKeychainRef k = g_dom_default[di];
    if (!k) {
        if (di != kSecPreferencesDomainUser) return ERR_NO_KEYCHAIN;
        k = kc_default();
    }
    if (!k) return ERR_NO_KEYCHAIN;
    *keychain = (SecKeychainRef)CFRetain(k);
    return 0;
}
OSStatus SecKeychainSetDomainDefault(SecPreferencesDomain domain, SecKeychainRef keychain) {
    int di = domain_index(domain);
    if (di < 0) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    if (g_dom_default[di]) CFRelease(g_dom_default[di]);
    g_dom_default[di] = keychain ? (SecKeychainRef)CFRetain(keychain) : NULL;
    return 0;
}
OSStatus SecKeychainCopyDomainSearchList(SecPreferencesDomain domain, CFArrayRef *searchList) {
    if (!searchList) return ERR_PARAM;
    int di = domain_index(domain);
    if (di < 0) return ERR_PARAM;
    if (g_dom_search[di]) { *searchList = CFArrayCreateCopy(kCFAllocatorDefault, g_dom_search[di]); return *searchList ? 0 : -108; }
    SecKeychainRef k = NULL;
    if (di == kSecPreferencesDomainUser) k = kc_default();
    if (!k) { *searchList = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks); return *searchList ? 0 : -108; }
    const void *v = k;
    *searchList = CFArrayCreate(kCFAllocatorDefault, &v, 1, &kCFTypeArrayCallBacks);
    return *searchList ? 0 : -108;
}
OSStatus SecKeychainSetDomainSearchList(SecPreferencesDomain domain, CFArrayRef searchList) {
    int di = domain_index(domain);
    if (di < 0) return ERR_PARAM;
    if (!searchList || CFGetTypeID(searchList) != CFArrayGetTypeID()) return ERR_PARAM;
    for (CFIndex i = 0; i < CFArrayGetCount(searchList); i++)
        if (!is_kc(CFArrayGetValueAtIndex(searchList, i))) return ERR_PARAM;
    if (g_dom_search[di]) CFRelease(g_dom_search[di]);
    g_dom_search[di] = CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, searchList);
    return g_dom_search[di] ? 0 : -108;
}
OSStatus SecKeychainSetPreferenceDomain(SecPreferencesDomain domain) {
    if (domain_index(domain) < 0) return ERR_PARAM;
    g_pref_domain = domain;
    return 0;
}
OSStatus SecKeychainGetPreferenceDomain(SecPreferencesDomain *domain) {
    if (!domain) return ERR_PARAM;
    *domain = g_pref_domain;
    return 0;
}
OSStatus SecKeychainGetPath(SecKeychainRef keychain, uint32_t *ioPathLength, char *pathName) {
    if (!ioPathLength || !pathName) return ERR_PARAM;
    char buf[1024];
    const char *path = kc_path(keychain, buf, sizeof buf);
    uint32_t n = (uint32_t)strlen(path);
    uint32_t caller = *ioPathLength;
    *ioPathLength = n;
    if (n + 1 > caller) return ERR_BUFFER_TOO_SMALL;
    memcpy(pathName, path, n);
    pathName[n] = 0;
    return 0;
}
OSStatus SecKeychainDelete(SecKeychainRef keychainOrArray) {
    if (!keychainOrArray) return ERR_INVALID_KEYCHAIN;
    if (CFGetTypeID(keychainOrArray) == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)keychainOrArray;
        OSStatus first = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
            OSStatus s = SecKeychainDelete((SecKeychainRef)CFArrayGetValueAtIndex(a, i));
            if (s && !first) first = s;
        }
        return first;
    }
    if (!is_kc(keychainOrArray)) return ERR_INVALID_KEYCHAIN;
    const char *p = ((struct __SecKeychain *)keychainOrArray)->path;
    if (!p) return ERR_INVALID_KEYCHAIN;
    secd_lock(p);
    char side[1100];
    snprintf(side, sizeof side, "%s.pw", p); unlink(side);
    snprintf(side, sizeof side, "%s-wal", p); unlink(side);
    snprintf(side, sizeof side, "%s-shm", p); unlink(side);
    if (unlink(p) != 0 && errno != ENOENT) return -36;
    return 0;
}
OSStatus SecKeychainCopySettings(SecKeychainRef keychain, SecKeychainSettings *outSettings) {
    if (!outSettings) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    if (keychain) {
        struct __SecKeychain *kc = (struct __SecKeychain *)keychain;
        outSettings->version = kc->setVersion;
        outSettings->lockOnSleep = kc->setLockOnSleep;
        outSettings->useLockInterval = kc->setUseLockInterval;
        outSettings->lockInterval = kc->setLockInterval;
    } else {
        *outSettings = g_default_settings;
    }
    return 0;
}
OSStatus SecKeychainSetSettings(SecKeychainRef keychain, const SecKeychainSettings *newSettings) {
    if (!newSettings) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    if (keychain) {
        struct __SecKeychain *kc = (struct __SecKeychain *)keychain;
        kc->setVersion = newSettings->version;
        kc->setLockOnSleep = newSettings->lockOnSleep;
        kc->setUseLockInterval = newSettings->useLockInterval;
        kc->setLockInterval = newSettings->lockInterval;
    } else {
        g_default_settings = *newSettings;
    }
    return 0;
}
OSStatus SecKeychainLockAll(void) {
    if (g_search_list) {
        for (CFIndex i = 0; i < CFArrayGetCount(g_search_list); i++) {
            SecKeychainRef k = (SecKeychainRef)CFArrayGetValueAtIndex(g_search_list, i);
            if (is_kc(k)) ((struct __SecKeychain *)k)->locked = true;
        }
    }
    if (g_default_kc) ((struct __SecKeychain *)g_default_kc)->locked = true;
    return 0;
}
OSStatus SecKeychainGetUserInteractionAllowed(Boolean *state) {
    if (!state) return 4;
    *state = uiAllowed;
    return 0;
}
OSStatus SecKeychainGetVersion(uint32_t *returnVers) {
    if (!returnVers) return 0;
    *returnVers = 0x02028000;
    return 0;
}
OSStatus SecKeychainGetCSPHandle(SecKeychainRef keychain, CSSM_CSP_HANDLE *cspHandle) {
    if (!cspHandle) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    *cspHandle = 1;
    return 0;
}
OSStatus SecKeychainGetDLDBHandle(SecKeychainRef keychain, CSSM_DL_DB_HANDLE *dldbHandle) {
    if (!dldbHandle) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    dldbHandle->DLHandle = 1;
    dldbHandle->DBHandle = 1;
    return 0;
}
OSStatus SecKeychainCopyAccess(SecKeychainRef keychain, SecAccessRef *access) {
    if (!access) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    return SecAccessCreate(CFSTR("keychain"), NULL, access);
}
OSStatus SecKeychainSetAccess(SecKeychainRef keychain, SecAccessRef access) {
    (void)access;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    return 0;
}
OSStatus SecKeychainAddCallback(SecKeychainCallback callbackFunction, SecKeychainEventMask eventMask, void *userContext) {
    if (!callbackFunction) return ERR_PARAM;
    if (g_callback_count >= 16) return ERR_PARAM;
    g_callbacks[g_callback_count].cb = callbackFunction;
    g_callbacks[g_callback_count].mask = eventMask;
    g_callbacks[g_callback_count].ctx = userContext;
    g_callback_count++;
    return 0;
}
OSStatus SecKeychainRemoveCallback(SecKeychainCallback callbackFunction) {
    if (!callbackFunction) return ERR_PARAM;
    for (int i = 0; i < g_callback_count; i++) {
        if (g_callbacks[i].cb == callbackFunction) {
            for (int j = i; j + 1 < g_callback_count; j++) g_callbacks[j] = g_callbacks[j + 1];
            g_callback_count--;
            return 0;
        }
    }
    return 0;
}
static const uint32_t kGenpAttrs[] = {'cdat','mdat','desc','icmt','crtr','type','invi','nega','acct','svce','gena'};
static const uint32_t kInetAttrs[] = {'cdat','mdat','desc','icmt','crtr','type','invi','nega','acct','srvr','ptcl','atyp','port','path','sdmn'};
static const uint32_t kKeyAttrs[] = {'cdat','mdat','desc','icmt','crtr','type','invi','nega','kcls','klbl','prim','psiz','esiz'};
static const uint32_t kCertAttrs[] = {'cdat','mdat','desc','icmt','crtr','type','invi','nega','subj','issu','snbr','skid','pkht','ctyp','cenc'};
OSStatus SecKeychainAttributeInfoForItemID(SecKeychainRef keychain, uint32_t itemID, SecKeychainAttributeInfo **info) {
    if (!info) return ERR_PARAM;
    if (keychain && !is_kc(keychain)) return ERR_INVALID_KEYCHAIN;
    const uint32_t *tags = NULL;
    uint32_t n = 0;
    if (itemID == 'genp') { tags = kGenpAttrs; n = sizeof kGenpAttrs / sizeof kGenpAttrs[0]; }
    else if (itemID == 'inet') { tags = kInetAttrs; n = sizeof kInetAttrs / sizeof kInetAttrs[0]; }
    else if (itemID == 'keys') { tags = kKeyAttrs; n = sizeof kKeyAttrs / sizeof kKeyAttrs[0]; }
    else if (itemID == 'cert' || itemID == 0x80001000) { tags = kCertAttrs; n = sizeof kCertAttrs / sizeof kCertAttrs[0]; }
    else return ERR_NO_CLASS;
    SecKeychainAttributeInfo *ai = malloc(sizeof *ai);
    if (!ai) return -108;
    ai->count = n;
    ai->tag = malloc(n * sizeof(uint32_t));
    ai->format = NULL;
    if (!ai->tag) { free(ai); return -108; }
    memcpy(ai->tag, tags, n * sizeof(uint32_t));
    *info = ai;
    return 0;
}
OSStatus SecKeychainFreeAttributeInfo(SecKeychainAttributeInfo *info) {
    if (!info) return ERR_PARAM;
    free(info->tag);
    free(info->format);
    free(info);
    return 0;
}
OSStatus SecKeychainItemCopyAttributesAndData(SecKeychainItemRef itemRef, SecKeychainAttributeInfo *info, SecItemClass *itemClass, SecKeychainAttributeList **attrList, uint32_t *length, void **outData) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    if (itemClass) {
        CFTypeRef c = CFDictionaryGetValue(it->attrs, kSecClass);
        *itemClass = c ? itemclass_from_class((CFStringRef)c) : 0;
    }
    if (info && attrList) {
        SecKeychainAttributeList *l = malloc(sizeof *l);
        if (!l) return -108;
        l->count = info->count;
        l->attr = info->count ? calloc(info->count, sizeof(SecKeychainAttribute)) : NULL;
        for (uint32_t i = 0; i < info->count; i++) {
            l->attr[i].tag = info->tag[i];
            CFStringRef key = key_from_tag(info->tag[i]);
            CFTypeRef v = key ? CFDictionaryGetValue(it->attrs, key) : NULL;
            l->attr[i].data = value_to_legacy(v, &l->attr[i].length);
            if (key) CFRelease(key);
        }
        *attrList = l;
    }
    if (outData) {
        CFTypeRef dv = CFDictionaryGetValue(it->attrs, kSecValueData);
        CFIndex dl = (dv && CFGetTypeID(dv) == CFDataGetTypeID()) ? CFDataGetLength(dv) : 0;
        void *buf = malloc(dl ? (size_t)dl : 1);
        if (!buf) return -108;
        if (dl) memcpy(buf, CFDataGetBytePtr(dv), (size_t)dl);
        *outData = buf;
        if (length) *length = (uint32_t)dl;
    }
    return 0;
}
OSStatus SecKeychainItemFreeAttributesAndData(SecKeychainAttributeList *attrList, void *data) {
    if (attrList) {
        if (attrList->attr) {
            for (uint32_t i = 0; i < attrList->count; i++) free(attrList->attr[i].data);
            free(attrList->attr);
        }
        free(attrList);
    }
    free(data);
    return 0;
}
OSStatus SecKeychainItemCreateFromContent(SecItemClass itemClass, SecKeychainAttributeList *attrList, uint32_t length, const void *data, SecKeychainRef keychainRef, SecAccessRef initialAccess, SecKeychainItemRef *itemRef) {
    (void)initialAccess;
    if (length != 0 && !data) return ERR_PARAM;
    if (itemRef) *itemRef = NULL;
    if (keychainRef && !is_kc(keychainRef)) return ERR_INVALID_KEYCHAIN;
    CFStringRef cls = class_string_from_itemclass(itemClass);
    if (!cls) return ERR_NO_CLASS;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return -108;
    CFDictionarySetValue(d, kSecClass, cls);
    if (attrList) {
        for (uint32_t i = 0; i < attrList->count; i++) {
            uint32_t tag = attrList->attr[i].tag;
            CFStringRef key = key_from_tag(tag);
            CFTypeRef v = value_from_legacy(tag, attrList->attr[i].length, attrList->attr[i].data);
            if (key && v) CFDictionarySetValue(d, key, v);
            if (v) CFRelease(v);
            if (key) CFRelease(key);
        }
    }
    if (data) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, (const uint8_t *)data, length);
        if (dd) { CFDictionarySetValue(d, kSecValueData, dd); CFRelease(dd); }
    }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(d, kSecAttrCreationDate, now);
        CFDictionarySetValue(d, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    if (!CFDictionaryGetValue(d, kSecAttrLabel)) {
        CFTypeRef lbl = CFDictionaryGetValue(d, kSecAttrService);
        if (!lbl) lbl = CFDictionaryGetValue(d, kSecAttrServer);
        if (!lbl) lbl = CFDictionaryGetValue(d, kSecAttrAccount);
        if (lbl) CFDictionarySetValue(d, kSecAttrLabel, lbl);
    }
    char *path = kc_path_or_default(keychainRef);
    SecKeychainItemRef ref = NULL;
    OSStatus st = path ? store_add(path, d, itemRef ? &ref : NULL) : ERR_NO_KEYCHAIN;
    if (st == 0 && itemRef) {
        item_attach((struct __SecKeychainItem *)ref, path, d);
        *itemRef = ref;
    }
    free(path);
    CFRelease(d);
    return st;
}
OSStatus SecKeychainItemModifyContent(SecKeychainItemRef itemRef, const SecKeychainAttributeList *attrList, uint32_t length, const void *data) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    char path[1024];
    if (!cfstr_to_buf(it->kcpath, path, sizeof path)) return ERR_INVALID_ITEM;
    CFMutableArrayRef items = load_store(path);
    CFIndex idx = store_find_index(items, it);
    if (idx < 0) { CFRelease(items); return ERR_INVALID_ITEM; }
    CFDictionaryRef orig = (CFDictionaryRef)CFArrayGetValueAtIndex(items, idx);
    int64_t rid = item_rowid(orig);
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, orig);
    if (attrList) {
        for (uint32_t i = 0; i < attrList->count; i++) {
            uint32_t tag = attrList->attr[i].tag;
            CFStringRef key = key_from_tag(tag);
            CFTypeRef v = value_from_legacy(tag, attrList->attr[i].length, attrList->attr[i].data);
            if (key && v) { CFDictionarySetValue(d, key, v); CFDictionarySetValue(it->attrs, key, v); }
            if (v) CFRelease(v);
            if (key) CFRelease(key);
        }
    }
    if (data) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, (const uint8_t *)data, length);
        if (dd) { CFDictionarySetValue(d, kSecValueData, dd); CFDictionarySetValue(it->attrs, kSecValueData, dd); CFRelease(dd); }
    }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) { CFDictionarySetValue(d, kSecAttrModificationDate, now); CFDictionarySetValue(it->attrs, kSecAttrModificationDate, now); CFRelease(now); }
    int rc = 0;
    if (rid > 0) {
        uint8_t *blob = NULL; size_t blen = 0;
        if (serialize_item_dict(d, &blob, &blen)) {
            rc = secd_update_item(path, rid, blob, blen);
            free(blob);
        } else rc = -1;
    } else {
        CFArraySetValueAtIndex(items, idx, d);
        rc = save_store(path, items);
    }
    CFRelease(d);
    CFRelease(items);
    return rc ? -36 : 0;
}
OSStatus SecKeychainItemModifyAttributesAndData(SecKeychainItemRef itemRef, const SecKeychainAttributeList *attrList, uint32_t length, const void *data) {
    return SecKeychainItemModifyContent(itemRef, attrList, length, data);
}
OSStatus SecKeychainItemDelete(SecKeychainItemRef itemRef) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    char path[1024];
    if (!cfstr_to_buf(it->kcpath, path, sizeof path)) return ERR_INVALID_ITEM;
    CFMutableArrayRef items = load_store(path);
    CFIndex idx = store_find_index(items, it);
    if (idx < 0) { CFRelease(items); return ERR_INVALID_ITEM; }
    int64_t rid = item_rowid((CFDictionaryRef)CFArrayGetValueAtIndex(items, idx));
    int rc = 0;
    if (rid > 0) {
        rc = secd_delete_item(path, rid);
    } else {
        CFArrayRemoveValueAtIndex(items, idx);
        rc = save_store(path, items);
    }
    CFRelease(items);
    return rc ? -36 : 0;
}
OSStatus SecKeychainItemCopyKeychain(SecKeychainItemRef itemRef, SecKeychainRef *keychainRef) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    if (!keychainRef) return ERR_PARAM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    char path[1024];
    if (!cfstr_to_buf(it->kcpath, path, sizeof path)) return ERR_NO_KEYCHAIN;
    *keychainRef = kc_new(path);
    return *keychainRef ? 0 : ERR_NO_KEYCHAIN;
}
OSStatus SecKeychainItemCreateCopy(SecKeychainItemRef itemRef, SecKeychainRef destKeychainRef, SecAccessRef initialAccess, SecKeychainItemRef *itemCopy) {
    (void)initialAccess;
    if (itemCopy) *itemCopy = NULL;
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    if (destKeychainRef && !is_kc(destKeychainRef)) return ERR_INVALID_KEYCHAIN;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    char *dest = kc_path_or_default(destKeychainRef);
    if (!dest) return ERR_NO_KEYCHAIN;
    CFMutableDictionaryRef d = (CFMutableDictionaryRef)clean_attrs(it->attrs);
    CFDictionaryRemoveValue(d, kSecAttrCreationDate);
    CFDictionaryRemoveValue(d, kSecAttrModificationDate);
    CFTypeRef dv = CFDictionaryGetValue(it->attrs, kSecValueData);
    if (dv) CFDictionarySetValue(d, kSecValueData, dv);
    CFTypeRef ek = CFDictionaryGetValue(it->attrs, EKKEY);
    if (ek) CFDictionarySetValue(d, EKKEY, ek);
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(d, kSecAttrCreationDate, now);
        CFDictionarySetValue(d, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    SecKeychainItemRef ref = NULL;
    OSStatus st = store_add(dest, d, itemCopy ? &ref : NULL);
    if (st == 0 && itemCopy) {
        item_attach((struct __SecKeychainItem *)ref, dest, d);
        *itemCopy = ref;
    }
    CFRelease(d);
    free(dest);
    return st;
}
OSStatus SecKeychainItemCreatePersistentReference(SecKeychainItemRef itemRef, CFDataRef *persistentItemRef) {
    if (!persistentItemRef || !itemRef) return ERR_PARAM;
    *persistentItemRef = NULL;
    if (((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    char path[1024];
    if (!cfstr_to_buf(it->kcpath, path, sizeof path)) return ERR_INVALID_ITEM;
    uint32_t n = (uint32_t)strlen(path);
    CFMutableDataRef d = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!d) return -108;
    CFDataAppendBytes(d, (const uint8_t *)"EDPR1", 5);
    uint8_t lb[4] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
    CFDataAppendBytes(d, lb, 4);
    CFDataAppendBytes(d, (const uint8_t *)path, n);
    uint64_t bits = 0;
    memcpy(&bits, &it->uid, 8);
    uint8_t ub[8];
    for (int i = 0; i < 8; i++) ub[i] = (uint8_t)(bits >> (8 * (7 - i)));
    CFDataAppendBytes(d, ub, 8);
    *persistentItemRef = d;
    return 0;
}
OSStatus SecKeychainItemCopyFromPersistentReference(CFDataRef persistentItemRef, SecKeychainItemRef *itemRef) {
    if (!persistentItemRef || !itemRef) return ERR_PARAM;
    *itemRef = NULL;
    const uint8_t *p = CFDataGetBytePtr(persistentItemRef);
    CFIndex n = CFDataGetLength(persistentItemRef);
    if (n < 17 || memcmp(p, "EDPR1", 5) != 0) return ERR_INVALID_ITEM;
    uint32_t plen = ((uint32_t)p[5] << 24) | ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 8) | p[8];
    if ((CFIndex)(9 + plen + 8) > n) return ERR_INVALID_ITEM;
    char path[1024];
    if (plen >= sizeof path) return ERR_INVALID_ITEM;
    memcpy(path, p + 9, plen);
    path[plen] = 0;
    uint64_t bits = 0;
    for (int i = 0; i < 8; i++) bits = (bits << 8) | p[9 + plen + i];
    double uid = 0;
    memcpy(&uid, &bits, 8);
    CFMutableArrayRef items = load_store(path);
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (uid != 0 && uid_from_item(d) == uid) { *itemRef = item_new_with_path(d, path); break; }
    }
    CFRelease(items);
    return *itemRef ? 0 : ERR_NOT_FOUND;
}
OSStatus SecKeychainItemCopyAccess(SecKeychainItemRef itemRef, SecAccessRef *access) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    if (!access) return ERR_PARAM;
    return SecAccessCreate(CFSTR("item"), NULL, access);
}
OSStatus SecKeychainItemSetAccess(SecKeychainItemRef itemRef, SecAccessRef access) {
    (void)access;
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    return 0;
}
OSStatus SecKeychainItemGetUniqueRecordID(SecKeychainItemRef itemRef, const CSSM_DB_UNIQUE_RECORD **uniqueRecordID) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    if (!uniqueRecordID) return ERR_PARAM;
    sec_unimpl_once("SecKeychainItemGetUniqueRecordID");
    *uniqueRecordID = NULL;
    return ERR_UNIMPL;
}
OSStatus SecKeychainItemGetDLDBHandle(SecKeychainItemRef itemRef, CSSM_DL_DB_HANDLE *dldbHandle) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_INVALID_ITEM;
    if (!dldbHandle) return ERR_PARAM;
    sec_unimpl_once("SecKeychainItemGetDLDBHandle");
    return ERR_UNIMPL;
}
static void search_finalize(CFTypeRef cf) {
    struct __SecKeychainSearch *s = (struct __SecKeychainSearch *)cf;
    if (s->items) CFRelease(s->items);
}
static void register_search(void) {
    static const SecRuntimeClass searchClass = {0, "SecKeychainSearch", NULL, NULL, search_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    searchTypeID = _CFRuntimeRegisterClass(&searchClass);
}
CFTypeID SecKeychainSearchGetTypeID(void) { pthread_once(&searchOnce, register_search); return searchTypeID; }
static CFMutableArrayRef search_paths(void) {
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a) return NULL;
    if (g_search_list) {
        for (CFIndex i = 0; i < CFArrayGetCount(g_search_list); i++) {
            SecKeychainRef k = (SecKeychainRef)CFArrayGetValueAtIndex(g_search_list, i);
            char *p = kc_path_or_default(k);
            if (p) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8); if (s) { CFArrayAppendValue(a, s); CFRelease(s); } free(p); }
        }
    } else {
        char *p = default_keychain_path();
        if (p) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8); if (s) { CFArrayAppendValue(a, s); CFRelease(s); } free(p); }
    }
    return a;
}
OSStatus SecKeychainSearchCreateFromAttributes(CFTypeRef keychainOrArray, SecItemClass itemClass, const SecKeychainAttributeList *attrList, SecKeychainSearchRef *searchRef) {
    if (!searchRef) return ERR_PARAM;
    *searchRef = NULL;
    CFMutableArrayRef paths = NULL;
    if (!keychainOrArray) {
        paths = search_paths();
    } else if (CFGetTypeID(keychainOrArray) == CFArrayGetTypeID()) {
        paths = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFArrayRef a = (CFArrayRef)keychainOrArray;
        for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
            SecKeychainRef k = (SecKeychainRef)CFArrayGetValueAtIndex(a, i);
            if (!is_kc(k)) { CFRelease(paths); return ERR_INVALID_KEYCHAIN; }
            char *p = kc_path_or_default(k);
            if (p) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8); if (s) { CFArrayAppendValue(paths, s); CFRelease(s); } free(p); }
        }
    } else if (is_kc(keychainOrArray)) {
        paths = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        char *p = kc_path_or_default((SecKeychainRef)keychainOrArray);
        if (p) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8); if (s) { CFArrayAppendValue(paths, s); CFRelease(s); } free(p); }
    } else {
        return ERR_INVALID_KEYCHAIN;
    }
    if (!paths) return -108;
    pthread_once(&searchOnce, register_search);
    struct __SecKeychainSearch *s = (struct __SecKeychainSearch *)_CFRuntimeCreateInstance(kCFAllocatorDefault, searchTypeID, sizeof(struct __SecKeychainSearch) - sizeof(SecRuntimeBase), NULL);
    if (!s) { CFRelease(paths); return -108; }
    s->magic = SEARCH_MAGIC;
    s->items = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->idx = 0;
    CFStringRef cls = class_string_from_itemclass(itemClass);
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char path[1024];
        if (!cfstr_to_buf((CFStringRef)CFArrayGetValueAtIndex(paths, pi), path, sizeof path)) continue;
        CFMutableArrayRef items = load_store(path);
        for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
            CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (cls) {
                CFTypeRef c = CFDictionaryGetValue(d, kSecClass);
                if (!c || !cf_equal(c, cls)) continue;
            }
            bool match = true;
            for (uint32_t j = 0; attrList && j < attrList->count && match; j++) {
                uint32_t tag = attrList->attr[j].tag;
                CFStringRef key = key_from_tag(tag);
                CFTypeRef want = value_from_legacy(tag, attrList->attr[j].length, attrList->attr[j].data);
                CFTypeRef got = key ? CFDictionaryGetValue(d, key) : NULL;
                if (!want || !got || !cf_equal(want, got)) match = false;
                if (want) CFRelease(want);
                if (key) CFRelease(key);
            }
            if (!match) continue;
            SecKeychainItemRef it = item_new_with_path(d, path);
            if (it) { CFArrayAppendValue(s->items, it); CFRelease(it); }
        }
        CFRelease(items);
    }
    CFRelease(paths);
    *searchRef = s;
    return 0;
}
OSStatus SecKeychainSearchCopyNext(SecKeychainSearchRef searchRef, SecKeychainItemRef *itemRef) {
    if (!searchRef || ((struct __SecKeychainSearch *)searchRef)->magic != SEARCH_MAGIC) return ERR_INVALID_SEARCH;
    if (!itemRef) return ERR_PARAM;
    struct __SecKeychainSearch *s = (struct __SecKeychainSearch *)searchRef;
    if (s->idx >= CFArrayGetCount(s->items)) { *itemRef = NULL; return ERR_NOT_FOUND; }
    *itemRef = (SecKeychainItemRef)CFRetain(CFArrayGetValueAtIndex(s->items, s->idx));
    s->idx++;
    return 0;
}

/* ---- B45: data-protection keychain entry points (secd-only imports) ---- */

static OSStatus ios_keychain_args(CFDictionaryRef d) {
    if (!d) return ERR_PARAM;
    if (CFDictionaryGetValue(d, kSecUseKeychain)) return ERR_PARAM;
    if (CFDictionaryGetValue(d, kSecMatchSearchList)) return ERR_PARAM;
    return 0;
}

OSStatus SecItemAdd_ios(CFDictionaryRef attributes, CFTypeRef *result) {
    OSStatus st = ios_keychain_args(attributes);
    if (st) return st;
    CFTypeRef saved = result ? *result : NULL;
    st = SecItemAdd(attributes, result);
    if (st && result) *result = saved;
    return st;
}

OSStatus SecItemCopyMatching_ios(CFDictionaryRef query, CFTypeRef *result) {
    OSStatus st = ios_keychain_args(query);
    if (st) return st;
    CFTypeRef saved = result ? *result : NULL;
    st = SecItemCopyMatching(query, result);
    if (st && result) *result = saved;
    return st;
}

OSStatus SecItemUpdate_ios(CFDictionaryRef query, CFDictionaryRef attributesToUpdate) {
    OSStatus st = ios_keychain_args(query);
    if (st) return st;
    return SecItemUpdate(query, attributesToUpdate);
}

OSStatus SecItemDelete_ios(CFDictionaryRef query) {
    OSStatus st = ios_keychain_args(query);
    if (st) return st;
    return SecItemDelete(query);
}

/* ---- B45: SecIdentitySearch ---- */

typedef struct __SecIdentitySearch *SecIdentitySearchRef;

static void identity_search_add(CFMutableArrayRef out, const char *path) {
    CFMutableArrayRef items = load_store(path);
    if (!items) return;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef it = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        CFTypeRef cls = CFDictionaryGetValue(it, kSecClass);
        if (!cls || !cf_equal(cls, kSecClassIdentity)) continue;
        CFTypeRef ref = ref_for_item(it, path);
        if (ref && CFGetTypeID(ref) == SecIdentityGetTypeID()) CFArrayAppendValue(out, ref);
        if (ref) CFRelease(ref);
    }
    CFRelease(items);
}

static CFMutableArrayRef identity_search_new(CFTypeRef keychainOrArray) {
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    if (keychainOrArray && CFGetTypeID(keychainOrArray) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)keychainOrArray) > 0) {
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)keychainOrArray); i++) {
            char *p = path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)keychainOrArray, i));
            if (p) { identity_search_add(out, p); free(p); }
        }
    } else {
        char *p = path_from_ref(keychainOrArray);
        if (!p) p = default_keychain_path();
        if (p) { identity_search_add(out, p); free(p); }
    }
    return out;
}

OSStatus SecIdentitySearchCreate(CFTypeRef keychainOrArray, uint32_t keyUsage, SecIdentitySearchRef *searchRef) {
    (void)keyUsage;
    if (!searchRef) return ERR_PARAM;
    *searchRef = NULL;
    CFMutableArrayRef a = identity_search_new(keychainOrArray);
    if (!a) return ERR_PARAM;
    *searchRef = (SecIdentitySearchRef)a;
    return 0;
}

OSStatus SecIdentitySearchCreateWithPolicy(SecPolicyRef policy, CFStringRef idString, uint32_t keyUsage, CFTypeRef keychainOrArray, Boolean returnOnlyValidIdentities, SecIdentitySearchRef *searchRef) {
    (void)policy; (void)idString; (void)returnOnlyValidIdentities;
    return SecIdentitySearchCreate(keychainOrArray, keyUsage, searchRef);
}

OSStatus SecIdentitySearchCopyNext(SecIdentitySearchRef searchRef, SecIdentityRef *identity) {
    if (!searchRef || !identity) return ERR_PARAM;
    *identity = NULL;
    CFMutableArrayRef a = (CFMutableArrayRef)searchRef;
    if (CFArrayGetCount(a) == 0) return ERR_NOT_FOUND;
    *identity = (SecIdentityRef)CFRetain(CFArrayGetValueAtIndex(a, 0));
    if (!*identity) return ERR_NOT_FOUND;
    CFArrayRemoveValueAtIndex(a, 0);
    return 0;
}
