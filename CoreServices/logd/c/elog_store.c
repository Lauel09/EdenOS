/* SPDX-License-Identifier: MPL-2.0 */
/* Zstd-blocked persistent segment store (.elog2), SQLite WAL Bloom index,
 * O(1) oldest-segment rotation, /var/log/system.log mirror, and /var/run/logd.policy publisher.
 */

#include "elog_store.h"
#include <errno.h>
#include <fcntl.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zstd.h>

#define TIER_PERSIST 0
#define TIER_SPECIAL 1
#define NUM_TIERS    2

#define SEG_MAX_BYTES      (4ULL * 1024ULL * 1024ULL)
#define CAP_PERSIST_BYTES  (256ULL * 1024ULL * 1024ULL)
#define CAP_SPECIAL_BYTES  (64ULL * 1024ULL * 1024ULL)
#define SYSLOG_MIRROR_CAP  (10ULL * 1024ULL * 1024ULL)
#define FLUSH_INTERVAL_NS  1000000000ULL /* 1s */

typedef struct {
    int tier;
    char dir_path[512];
    uint64_t cap_bytes;
    uint32_t seg_seq;
    int64_t seg_id;
    int seg_fd;
    uint64_t seg_offset;
    char seg_path[512];

    uint8_t *raw_buf;
    size_t raw_len;
    uint32_t rec_count;
    uint64_t first_mono_ns;
    uint64_t ts_first_ns;
    uint64_t ts_last_ns;
    uint32_t level_mask;
    uint32_t source_mask;
    uint64_t pid_bloom64;
    uint64_t subsys_bloom64;
    uint64_t cat_bloom64;
} elog_tier_t;

struct elog_store {
    char diag_dir[512];
    char db_path[512];
    char policy_path[512];
    char conf_path[512];
    uint64_t boot_id;
    sqlite3 *db;
    sqlite3_stmt *stmt_ins_seg;
    sqlite3_stmt *stmt_upd_seg;
    sqlite3_stmt *stmt_ins_blk;
    elog_tier_t tiers[NUM_TIERS];

    uint8_t *comp_buf;
    size_t comp_cap;

    int policy_fd;
    elog_policy_page_t *policy;

    int syslog_fd;
    uint64_t syslog_size;
};

static uint64_t store_mono_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void mkdir_p(const char *path) {
    char tmp[512];
    size_t len = strnlen(path, sizeof(tmp) - 1);
    memcpy(tmp, path, len);
    tmp[len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static bool write_all_raw(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n > 0) {
            off += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

static void init_schema(sqlite3 *db) {
    const char *sql =
        "PRAGMA journal_mode=WAL;"
        "PRAGMA synchronous=NORMAL;"
        "PRAGMA temp_store=MEMORY;"
        "CREATE TABLE IF NOT EXISTS segments ("
        "  seg_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  tier INTEGER NOT NULL,"
        "  boot_id INTEGER NOT NULL,"
        "  seq INTEGER NOT NULL,"
        "  path TEXT NOT NULL UNIQUE,"
        "  size_bytes INTEGER NOT NULL DEFAULT 0"
        ");"
        "CREATE TABLE IF NOT EXISTS blocks ("
        "  block_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  seg_id INTEGER NOT NULL,"
        "  file_offset INTEGER NOT NULL,"
        "  compressed_len INTEGER NOT NULL,"
        "  raw_len INTEGER NOT NULL,"
        "  ts_first_ns INTEGER NOT NULL,"
        "  ts_last_ns INTEGER NOT NULL,"
        "  level_mask INTEGER NOT NULL,"
        "  source_mask INTEGER NOT NULL,"
        "  pid_bloom64 INTEGER NOT NULL,"
        "  subsys_bloom64 INTEGER NOT NULL,"
        "  cat_bloom64 INTEGER NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_blocks_ts ON blocks(ts_first_ns, ts_last_ns);"
        "CREATE INDEX IF NOT EXISTS idx_blocks_seg ON blocks(seg_id);";
    (void)sqlite3_exec(db, sql, NULL, NULL, NULL);
}

static void prune_tier_cap(elog_store_t *st, elog_tier_t *t) {
    if (!st->db)
        return;
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(st->db,
            "SELECT COALESCE(SUM(size_bytes), 0) FROM segments WHERE tier = ?1;",
            -1, &q, NULL) != SQLITE_OK)
        return;
    sqlite3_bind_int(q, 1, t->tier);
    uint64_t total = 0;
    if (sqlite3_step(q) == SQLITE_ROW)
        total = (uint64_t)sqlite3_column_int64(q, 0);
    sqlite3_finalize(q);

    while (total > t->cap_bytes) {
        sqlite3_stmt *oldest = NULL;
        if (sqlite3_prepare_v2(st->db,
                "SELECT seg_id, path, size_bytes FROM segments WHERE tier = ?1 AND seg_id != ?2 "
                "ORDER BY seg_id ASC LIMIT 1;",
                -1, &oldest, NULL) != SQLITE_OK)
            break;
        sqlite3_bind_int(oldest, 1, t->tier);
        sqlite3_bind_int64(oldest, 2, t->seg_id);
        int rc = sqlite3_step(oldest);
        if (rc != SQLITE_ROW) {
            sqlite3_finalize(oldest);
            break;
        }
        int64_t sid = sqlite3_column_int64(oldest, 0);
        const char *spath = (const char *)sqlite3_column_text(oldest, 1);
        uint64_t ssz = (uint64_t)sqlite3_column_int64(oldest, 2);
        char unlink_path[512];
        unlink_path[0] = '\0';
        if (spath)
            snprintf(unlink_path, sizeof(unlink_path), "%s", spath);
        sqlite3_finalize(oldest);

        if (unlink_path[0])
            (void)unlink(unlink_path);

        sqlite3_stmt *d1 = NULL, *d2 = NULL;
        if (sqlite3_prepare_v2(st->db, "DELETE FROM blocks WHERE seg_id = ?1;", -1, &d1, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(d1, 1, sid);
            (void)sqlite3_step(d1);
            sqlite3_finalize(d1);
        }
        if (sqlite3_prepare_v2(st->db, "DELETE FROM segments WHERE seg_id = ?1;", -1, &d2, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(d2, 1, sid);
            (void)sqlite3_step(d2);
            sqlite3_finalize(d2);
        }
        if (total >= ssz)
            total -= ssz;
        else
            total = 0;
    }
}

static bool open_next_segment(elog_store_t *st, elog_tier_t *t) {
    if (t->seg_fd >= 0) {
        close(t->seg_fd);
        t->seg_fd = -1;
    }
    const char *sub = (t->tier == TIER_PERSIST) ? "Persist" : "Special";
    snprintf(t->seg_path, sizeof(t->seg_path), "%s/%s/boot-%016llx-%04u.elog2",
             st->diag_dir, sub, (unsigned long long)st->boot_id, t->seg_seq++);
    int fd = open(t->seg_path, O_CREAT | O_RDWR | O_APPEND, 0644);
    if (fd < 0)
        return false;
    struct stat sb;
    t->seg_offset = (fstat(fd, &sb) == 0 && sb.st_size > 0) ? (uint64_t)sb.st_size : 0;
    t->seg_fd = fd;
    t->seg_id = 0;

    if (st->db && st->stmt_ins_seg) {
        sqlite3_reset(st->stmt_ins_seg);
        sqlite3_bind_int(st->stmt_ins_seg, 1, t->tier);
        sqlite3_bind_int64(st->stmt_ins_seg, 2, (sqlite3_int64)st->boot_id);
        sqlite3_bind_int(st->stmt_ins_seg, 3, (int)(t->seg_seq - 1));
        sqlite3_bind_text(st->stmt_ins_seg, 4, t->seg_path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st->stmt_ins_seg, 5, (sqlite3_int64)t->seg_offset);
        if (sqlite3_step(st->stmt_ins_seg) == SQLITE_DONE) {
            t->seg_id = sqlite3_last_insert_rowid(st->db);
        } else {
            /* Row may already exist on same-boot restart */
            sqlite3_stmt *q = NULL;
            if (sqlite3_prepare_v2(st->db, "SELECT seg_id FROM segments WHERE path = ?1;", -1, &q, NULL) == SQLITE_OK) {
                sqlite3_bind_text(q, 1, t->seg_path, -1, SQLITE_TRANSIENT);
                if (sqlite3_step(q) == SQLITE_ROW)
                    t->seg_id = sqlite3_column_int64(q, 0);
                sqlite3_finalize(q);
            }
        }
    }
    prune_tier_cap(st, t);
    return true;
}

static void reset_tier_block(elog_tier_t *t) {
    t->raw_len = 0;
    t->rec_count = 0;
    t->first_mono_ns = 0;
    t->ts_first_ns = 0;
    t->ts_last_ns = 0;
    t->level_mask = 0;
    t->source_mask = 0;
    t->pid_bloom64 = 0;
    t->subsys_bloom64 = 0;
    t->cat_bloom64 = 0;
}

static void flush_tier(elog_store_t *st, elog_tier_t *t) {
    if (t->raw_len == 0 || t->rec_count == 0)
        return;
    if (t->seg_fd < 0 || t->seg_offset >= SEG_MAX_BYTES) {
        if (!open_next_segment(st, t)) {
            reset_tier_block(t);
            return;
        }
    }
    size_t comp_sz = ZSTD_compress(st->comp_buf, st->comp_cap, t->raw_buf, t->raw_len, 3);
    if (ZSTD_isError(comp_sz)) {
        reset_tier_block(t);
        return;
    }

    uint8_t hdr[ELOG_ZBLK_HDR_SIZE];
    elog_put_u32_le(hdr + 0, ELOG_ZBLK_MAGIC);
    elog_put_u32_le(hdr + 4, (uint32_t)t->raw_len);
    elog_put_u32_le(hdr + 8, (uint32_t)comp_sz);
    elog_put_u32_le(hdr + 12, elog_crc32_c(st->comp_buf, comp_sz));
    elog_put_u32_le(hdr + 16, t->rec_count);
    elog_put_u32_le(hdr + 20, 0);

    uint64_t blk_offset = t->seg_offset;
    if (write_all_raw(t->seg_fd, hdr, sizeof(hdr)) &&
        write_all_raw(t->seg_fd, st->comp_buf, comp_sz)) {
        t->seg_offset += sizeof(hdr) + comp_sz;

        if (st->db && st->stmt_ins_blk && t->seg_id > 0) {
            sqlite3_reset(st->stmt_ins_blk);
            sqlite3_bind_int64(st->stmt_ins_blk, 1, t->seg_id);
            sqlite3_bind_int64(st->stmt_ins_blk, 2, (sqlite3_int64)blk_offset);
            sqlite3_bind_int64(st->stmt_ins_blk, 3, (sqlite3_int64)comp_sz);
            sqlite3_bind_int64(st->stmt_ins_blk, 4, (sqlite3_int64)t->raw_len);
            sqlite3_bind_int64(st->stmt_ins_blk, 5, (sqlite3_int64)t->ts_first_ns);
            sqlite3_bind_int64(st->stmt_ins_blk, 6, (sqlite3_int64)t->ts_last_ns);
            sqlite3_bind_int(st->stmt_ins_blk, 7, (int)t->level_mask);
            sqlite3_bind_int(st->stmt_ins_blk, 8, (int)t->source_mask);
            sqlite3_bind_int64(st->stmt_ins_blk, 9, (sqlite3_int64)t->pid_bloom64);
            sqlite3_bind_int64(st->stmt_ins_blk, 10, (sqlite3_int64)t->subsys_bloom64);
            sqlite3_bind_int64(st->stmt_ins_blk, 11, (sqlite3_int64)t->cat_bloom64);
            (void)sqlite3_step(st->stmt_ins_blk);
        }
        if (st->db && st->stmt_upd_seg && t->seg_id > 0) {
            sqlite3_reset(st->stmt_upd_seg);
            sqlite3_bind_int64(st->stmt_upd_seg, 1, (sqlite3_int64)t->seg_offset);
            sqlite3_bind_int64(st->stmt_upd_seg, 2, t->seg_id);
            (void)sqlite3_step(st->stmt_upd_seg);
        }
    }
    reset_tier_block(t);
}

/* ---- Policy Page & /etc/eden/log.conf ---- */

static uint8_t parse_level_str(const char *s) {
    if (!s) return ELOG_POLICY_INHERIT;
    if (strcasecmp(s, "debug") == 0) return ELOG_LEVEL_DEBUG;
    if (strcasecmp(s, "info") == 0) return ELOG_LEVEL_INFO;
    if (strcasecmp(s, "default") == 0 || strcasecmp(s, "notice") == 0) return ELOG_LEVEL_DEFAULT;
    if (strcasecmp(s, "error") == 0) return ELOG_LEVEL_ERROR;
    if (strcasecmp(s, "fault") == 0) return ELOG_LEVEL_FAULT;
    if (strcasecmp(s, "off") == 0) return 5;
    return ELOG_POLICY_INHERIT;
}

static const char *level_to_str(uint8_t l) {
    switch (l) {
        case ELOG_LEVEL_DEBUG:   return "debug";
        case ELOG_LEVEL_INFO:    return "info";
        case ELOG_LEVEL_DEFAULT: return "default";
        case ELOG_LEVEL_ERROR:   return "error";
        case ELOG_LEVEL_FAULT:   return "fault";
        case 5:                  return "off";
        default:                 return "inherit";
    }
}

static void policy_reset_defaults(elog_policy_page_t *p) {
    if (!p) return;
    p->magic = ELOG_POLICY_MAGIC;
    p->version = ELOG_POLICY_VERSION;
    __atomic_store_n(&p->private_data, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&p->default_level, ELOG_LEVEL_INFO, __ATOMIC_RELEASE);
    __atomic_store_n(&p->default_persist, ELOG_LEVEL_DEFAULT, __ATOMIC_RELEASE);
    p->sub_count = 0;
    memset(p->subs, 0, sizeof(p->subs));
    __atomic_add_fetch(&p->generation, 1, __ATOMIC_ACQ_REL);
}

static void policy_apply_mode_str(elog_policy_page_t *p, const char *subsys, const char *mode_spec) {
    if (!p || !mode_spec) return;
    elog_policy_sub_t *target = NULL;
    if (subsys && *subsys && strcmp(subsys, "*") != 0) {
        for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB; i++) {
            if (p->subs[i].in_use && strcmp(p->subs[i].subsystem, subsys) == 0) {
                target = &p->subs[i];
                break;
            }
        }
        if (!target) {
            for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB; i++) {
                if (!p->subs[i].in_use) {
                    target = &p->subs[i];
                    memset(target, 0, sizeof(*target));
                    snprintf(target->subsystem, sizeof(target->subsystem), "%s", subsys);
                    target->level = ELOG_POLICY_INHERIT;
                    target->persist = ELOG_POLICY_INHERIT;
                    target->private_data = ELOG_POLICY_INHERIT;
                    target->in_use = 1;
                    p->sub_count++;
                    break;
                }
            }
        }
    }

    char copy[256];
    snprintf(copy, sizeof(copy), "%s", mode_spec);
    char *saveptr = NULL;
    for (char *tok = strtok_r(copy, ", ", &saveptr); tok; tok = strtok_r(NULL, ", ", &saveptr)) {
        char *colon = strchr(tok, ':');
        if (!colon) continue;
        *colon = '\0';
        const char *k = tok;
        const char *v = colon + 1;
        if (strcasecmp(k, "private-data") == 0 || strcasecmp(k, "private_data") == 0) {
            uint8_t on = (strcasecmp(v, "on") == 0 || strcmp(v, "1") == 0 || strcasecmp(v, "true") == 0) ? 1 : 0;
            if (target)
                __atomic_store_n(&target->private_data, on, __ATOMIC_RELEASE);
            else
                __atomic_store_n(&p->private_data, on, __ATOMIC_RELEASE);
        } else if (strcasecmp(k, "level") == 0) {
            uint8_t lv = parse_level_str(v);
            if (lv != ELOG_POLICY_INHERIT) {
                if (target)
                    __atomic_store_n(&target->level, lv, __ATOMIC_RELEASE);
                else
                    __atomic_store_n(&p->default_level, lv, __ATOMIC_RELEASE);
            }
        } else if (strcasecmp(k, "persist") == 0) {
            uint8_t pv = parse_level_str(v);
            if (pv != ELOG_POLICY_INHERIT) {
                if (target)
                    __atomic_store_n(&target->persist, pv, __ATOMIC_RELEASE);
                else
                    __atomic_store_n(&p->default_persist, pv, __ATOMIC_RELEASE);
            }
        }
    }
    __atomic_add_fetch(&p->generation, 1, __ATOMIC_ACQ_REL);
}

static void policy_save_conf(elog_store_t *st) {
    if (!st->policy || !st->conf_path[0])
        return;
    char dir[512];
    snprintf(dir, sizeof(dir), "%s", st->conf_path);
    char *sl = strrchr(dir, '/');
    if (sl) {
        *sl = '\0';
        mkdir_p(dir);
    }
    FILE *f = fopen(st->conf_path, "w");
    if (!f) return;
    fprintf(f, "# EdenOS Unified Logging Policy (/etc/eden/log.conf)\n");
    fprintf(f, "* private-data:%s,level:%s,persist:%s\n",
            st->policy->private_data ? "on" : "off",
            level_to_str(st->policy->default_level),
            level_to_str(st->policy->default_persist));
    for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB; i++) {
        elog_policy_sub_t *s = &st->policy->subs[i];
        if (!s->in_use) continue;
        fprintf(f, "%s ", s->subsystem);
        bool first = true;
        if (s->private_data != ELOG_POLICY_INHERIT) {
            fprintf(f, "private-data:%s", s->private_data ? "on" : "off");
            first = false;
        }
        if (s->level != ELOG_POLICY_INHERIT) {
            fprintf(f, "%slevel:%s", first ? "" : ",", level_to_str(s->level));
            first = false;
        }
        if (s->persist != ELOG_POLICY_INHERIT) {
            fprintf(f, "%spersist:%s", first ? "" : ",", level_to_str(s->persist));
        }
        fprintf(f, "\n");
    }
    fclose(f);
}

static void policy_load_conf(elog_store_t *st) {
    if (!st->policy || !st->conf_path[0])
        return;
    FILE *f = fopen(st->conf_path, "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\0') continue;
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char *sp = strchr(p, ' ');
        if (!sp) continue;
        *sp = '\0';
        policy_apply_mode_str(st->policy, p, sp + 1);
    }
    fclose(f);
}

static void policy_init(elog_store_t *st) {
    st->policy_fd = -1;
    st->policy = NULL;
    if (!st->policy_path[0]) return;
    int fd = open(st->policy_path, O_CREAT | O_RDWR, 0644);
    if (fd < 0) return;
    (void)chmod(st->policy_path, 0644);
    if (ftruncate(fd, (off_t)sizeof(elog_policy_page_t)) != 0) {
        close(fd);
        return;
    }
    void *m = mmap(NULL, sizeof(elog_policy_page_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) {
        close(fd);
        return;
    }
    st->policy_fd = fd;
    st->policy = (elog_policy_page_t *)m;
    memset(st->policy, 0, sizeof(elog_policy_page_t));
    policy_reset_defaults(st->policy);
    policy_load_conf(st);
}

/* ---- Public API ---- */

elog_store_t *elog_store_open(const char *diag_dir, uint64_t boot_id,
                              const char *policy_path, const char *conf_path) {
    elog_store_t *st = (elog_store_t *)calloc(1, sizeof(elog_store_t));
    if (!st) return NULL;
    st->boot_id = boot_id;
    snprintf(st->diag_dir, sizeof(st->diag_dir), "%s", diag_dir ? diag_dir : ELOG_DIAG_DIR);
    snprintf(st->db_path, sizeof(st->db_path), "%s/index.sqlite3", st->diag_dir);
    snprintf(st->policy_path, sizeof(st->policy_path), "%s", policy_path ? policy_path : ELOG_POLICY_PATH);
    snprintf(st->conf_path, sizeof(st->conf_path), "%s", conf_path ? conf_path : ELOG_CONF_PATH);
    st->policy_fd = -1;
    st->syslog_fd = -1;

    mkdir_p(st->diag_dir);
    char pdir[512], sdir[512];
    snprintf(pdir, sizeof(pdir), "%s/Persist", st->diag_dir);
    snprintf(sdir, sizeof(sdir), "%s/Special", st->diag_dir);
    mkdir_p(pdir);
    mkdir_p(sdir);

    st->comp_cap = ZSTD_compressBound(ELOG_ZBLK_RAW_CAP);
    st->comp_buf = (uint8_t *)malloc(st->comp_cap);

    for (int i = 0; i < NUM_TIERS; i++) {
        elog_tier_t *t = &st->tiers[i];
        t->tier = i;
        snprintf(t->dir_path, sizeof(t->dir_path), "%s", i == TIER_PERSIST ? pdir : sdir);
        t->cap_bytes = (i == TIER_PERSIST) ? CAP_PERSIST_BYTES : CAP_SPECIAL_BYTES;
        t->seg_fd = -1;
        t->raw_buf = (uint8_t *)malloc(ELOG_ZBLK_RAW_CAP);
    }

    if (sqlite3_open(st->db_path, &st->db) == SQLITE_OK) {
        sqlite3_busy_timeout(st->db, 2000);
        init_schema(st->db);
        /* Resume seg_seq past any existing segments for this boot_id */
        for (int i = 0; i < NUM_TIERS; i++) {
            sqlite3_stmt *q = NULL;
            if (sqlite3_prepare_v2(st->db,
                    "SELECT COALESCE(MAX(seq) + 1, 0) FROM segments WHERE tier = ?1 AND boot_id = ?2;",
                    -1, &q, NULL) == SQLITE_OK) {
                sqlite3_bind_int(q, 1, i);
                sqlite3_bind_int64(q, 2, (sqlite3_int64)boot_id);
                if (sqlite3_step(q) == SQLITE_ROW)
                    st->tiers[i].seg_seq = (uint32_t)sqlite3_column_int(q, 0);
                sqlite3_finalize(q);
            }
        }
        (void)sqlite3_prepare_v2(st->db,
            "INSERT INTO segments(tier, boot_id, seq, path, size_bytes) VALUES(?1, ?2, ?3, ?4, ?5);",
            -1, &st->stmt_ins_seg, NULL);
        (void)sqlite3_prepare_v2(st->db,
            "UPDATE segments SET size_bytes = ?1 WHERE seg_id = ?2;",
            -1, &st->stmt_upd_seg, NULL);
        (void)sqlite3_prepare_v2(st->db,
            "INSERT INTO blocks(seg_id, file_offset, compressed_len, raw_len, "
            "ts_first_ns, ts_last_ns, level_mask, source_mask, pid_bloom64, subsys_bloom64, cat_bloom64) "
            "VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);",
            -1, &st->stmt_ins_blk, NULL);
    }

    policy_init(st);

    mkdir_p("/var/log");
    st->syslog_fd = open("/var/log/system.log", O_CREAT | O_WRONLY | O_APPEND, 0644);
    if (st->syslog_fd >= 0) {
        struct stat sb;
        if (fstat(st->syslog_fd, &sb) == 0 && sb.st_size > 0)
            st->syslog_size = (uint64_t)sb.st_size;
    }
    return st;
}

void elog_store_close(elog_store_t *st) {
    if (!st) return;
    elog_store_flush(st, true);
    for (int i = 0; i < NUM_TIERS; i++) {
        if (st->tiers[i].seg_fd >= 0) close(st->tiers[i].seg_fd);
        free(st->tiers[i].raw_buf);
    }
    free(st->comp_buf);
    if (st->stmt_ins_seg) sqlite3_finalize(st->stmt_ins_seg);
    if (st->stmt_upd_seg) sqlite3_finalize(st->stmt_upd_seg);
    if (st->stmt_ins_blk) sqlite3_finalize(st->stmt_ins_blk);
    if (st->db) sqlite3_close(st->db);
    if (st->policy) munmap(st->policy, sizeof(elog_policy_page_t));
    if (st->policy_fd >= 0) close(st->policy_fd);
    if (st->syslog_fd >= 0) close(st->syslog_fd);
    free(st);
}

void elog_store_append(elog_store_t *st, const uint8_t *frame, size_t len) {
    if (!st || !frame || len < ELOG_MIN_FRAME_V1 || len > ELOG_MAX_FRAME_SIZE)
        return;
    elog_parsed_t rec;
    if (!elog_parse_frame(frame, len, &rec, false))
        return;

    /* Route to Persist vs Special tier */
    int tier = TIER_SPECIAL;
    if (rec.source == ELOG_SOURCE_KERNEL ||
        rec.source == ELOG_SOURCE_ACTIVITY ||
        rec.source == ELOG_SOURCE_SYSLOG ||
        rec.level >= ELOG_LEVEL_DEFAULT) {
        tier = TIER_PERSIST;
    }
    elog_tier_t *t = &st->tiers[tier];
    if (!t->raw_buf)
        return;

    size_t need = 4 + len;
    if (t->raw_len + need > ELOG_ZBLK_RAW_CAP) {
        flush_tier(st, t);
    }
    if (need > ELOG_ZBLK_RAW_CAP)
        return;

    elog_put_u32_le(t->raw_buf + t->raw_len, (uint32_t)len);
    memcpy(t->raw_buf + t->raw_len + 4, frame, len);
    t->raw_len += need;
    if (t->rec_count == 0) {
        t->first_mono_ns = store_mono_ns();
        t->ts_first_ns = rec.wall_ns;
        t->ts_last_ns = rec.wall_ns;
    } else {
        if (rec.wall_ns < t->ts_first_ns) t->ts_first_ns = rec.wall_ns;
        if (rec.wall_ns > t->ts_last_ns) t->ts_last_ns = rec.wall_ns;
    }
    t->rec_count++;
    if (rec.level < 32) t->level_mask |= (1u << rec.level);
    if (rec.source < 32) t->source_mask |= (1u << rec.source);
    t->pid_bloom64 |= elog_bloom64_u32(rec.pid);
    t->subsys_bloom64 |= elog_bloom64_bytes(rec.subsystem, rec.sub_len);
    t->cat_bloom64 |= elog_bloom64_bytes(rec.category, rec.cat_len);

    if (rec.source == ELOG_SOURCE_KERNEL || rec.source == ELOG_SOURCE_SYSLOG) {
        if (rec.level >= ELOG_LEVEL_DEFAULT)
            elog_store_mirror_syslog(st, &rec);
    }
}

void elog_store_flush(elog_store_t *st, bool force) {
    if (!st) return;
    (void)force;
    for (int i = 0; i < NUM_TIERS; i++)
        flush_tier(st, &st->tiers[i]);
}

void elog_store_tick(elog_store_t *st, uint64_t now_mono_ns) {
    if (!st) return;
    for (int i = 0; i < NUM_TIERS; i++) {
        elog_tier_t *t = &st->tiers[i];
        if (t->rec_count > 0 && t->first_mono_ns > 0 &&
            now_mono_ns >= t->first_mono_ns &&
            (now_mono_ns - t->first_mono_ns) >= FLUSH_INTERVAL_NS) {
            flush_tier(st, t);
        }
    }
}

void elog_store_mirror_syslog(elog_store_t *st, const elog_parsed_t *rec) {
    if (!st || st->syslog_fd < 0 || !rec)
        return;
    if (st->syslog_size >= SYSLOG_MIRROR_CAP) {
        close(st->syslog_fd);
        (void)rename("/var/log/system.log", "/var/log/system.log.0");
        st->syslog_fd = open("/var/log/system.log", O_CREAT | O_WRONLY | O_TRUNC, 0644);
        st->syslog_size = 0;
        if (st->syslog_fd < 0) return;
    }
    time_t sec = (time_t)(rec->wall_ns / 1000000000ULL);
    struct tm tm;
    localtime_r(&sec, &tm);
    char tbuf[32];
    strftime(tbuf, sizeof(tbuf), "%b %e %H:%M:%S", &tm);
    char line[1024];
    int n = snprintf(line, sizeof(line), "%s %.*s[%u]: %.*s\n",
                     tbuf, (int)rec->proc_len, rec->process, rec->pid,
                     (int)(rec->msg_len < 800 ? rec->msg_len : 800), rec->message);
    if (n > 0) {
        size_t w = (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1;
        if (write_all_raw(st->syslog_fd, line, w))
            st->syslog_size += w;
    }
}

size_t elog_store_handle_config(elog_store_t *st, const char *cmd, char *out, size_t out_cap) {
    if (!st || !st->policy || !out || out_cap == 0)
        return 0;
    if (!cmd || strcmp(cmd, "status") == 0) {
        size_t off = (size_t)snprintf(out, out_cap,
            "Mode for 'System'  INFO PERSIST_DEFAULT%s\n"
            "  level=%s persist=%s private-data=%s generation=%u\n",
            st->policy->private_data ? " PRIVATE_DATA" : "",
            level_to_str(st->policy->default_level),
            level_to_str(st->policy->default_persist),
            st->policy->private_data ? "on" : "off",
            st->policy->generation);
        for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB && off + 128 < out_cap; i++) {
            elog_policy_sub_t *s = &st->policy->subs[i];
            if (!s->in_use) continue;
            off += (size_t)snprintf(out + off, out_cap - off,
                "  subsystem=%s level=%s persist=%s private-data=%s\n",
                s->subsystem,
                level_to_str(s->level),
                level_to_str(s->persist),
                s->private_data == ELOG_POLICY_INHERIT ? "inherit" : (s->private_data ? "on" : "off"));
        }
        return off;
    }
    if (strcmp(cmd, "reset") == 0) {
        policy_reset_defaults(st->policy);
        policy_save_conf(st);
        return (size_t)snprintf(out, out_cap, "OK reset generation=%u\n", st->policy->generation);
    }
    if (strncmp(cmd, "set ", 4) == 0) {
        const char *rest = cmd + 4;
        const char *sp = strchr(rest, ' ');
        if (!sp) {
            return (size_t)snprintf(out, out_cap, "ERR usage: set <subsystem|*> <mode>\n");
        }
        char sub[64];
        size_t slen = (size_t)(sp - rest);
        if (slen >= sizeof(sub)) slen = sizeof(sub) - 1;
        memcpy(sub, rest, slen);
        sub[slen] = '\0';
        policy_apply_mode_str(st->policy, sub, sp + 1);
        policy_save_conf(st);
        return (size_t)snprintf(out, out_cap, "OK generation=%u private-data=%s\n",
                                st->policy->generation,
                                st->policy->private_data ? "on" : "off");
    }
    return (size_t)snprintf(out, out_cap, "ERR unknown config command\n");
}

void elog_store_get_totals(elog_store_t *st, uint64_t *seg_count, uint64_t *seg_bytes) {
    uint64_t cnt = 0, bytes = 0;
    if (st && st->db) {
        sqlite3_stmt *q = NULL;
        if (sqlite3_prepare_v2(st->db,
                "SELECT COUNT(*), COALESCE(SUM(size_bytes), 0) FROM segments;",
                -1, &q, NULL) == SQLITE_OK) {
            if (sqlite3_step(q) == SQLITE_ROW) {
                cnt = (uint64_t)sqlite3_column_int64(q, 0);
                bytes = (uint64_t)sqlite3_column_int64(q, 1);
            }
            sqlite3_finalize(q);
        }
    }
    if (seg_count) *seg_count = cnt;
    if (seg_bytes) *seg_bytes = bytes;
}
