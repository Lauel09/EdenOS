/* SPDX-License-Identifier: MPL-2.0 */
/*
 * journal.c - Per-volume WAL SQLite event journal for /usr/libexec/fseventsd.
 *
 * Stores volume UUID mappings in <db_dir>/volumes.sqlite and per-volume event
 * histories in <db_dir>/<vol-uuid>.sqlite (WAL mode). Never opens files on
 * watched volumes so external/removable mounts unmount cleanly with 0 EBUSY.
 */

#include "journal.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sqlite3.h"

#define FSED_MAX_VOLUMES     64
#define FSED_MAX_ROWS_PER_DB 200000

typedef struct {
    int      in_use;
    dev_t    dev;
    int32_t  fsid0;
    int32_t  fsid1;
    uint8_t  uuid[16];
    char     uuid_str[40];
    char     mount_point[PATH_MAX];
    sqlite3 *db;
    sqlite3_stmt *ins_stmt;
    uint64_t row_count;
} fsed_vol_t;

struct fsed_journal {
    pthread_mutex_t lock;
    char            db_dir[PATH_MAX];
    sqlite3        *meta_db;
    fsed_vol_t      vols[FSED_MAX_VOLUMES];
};

static void
uuid_format(const uint8_t u[16], char out[40])
{
    snprintf(out, 40,
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7],
        u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
}

static int
uuid_parse(const char *s, uint8_t out[16])
{
    unsigned int b[16];
    if (!s)
        return -1;
    if (sscanf(s,
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6], &b[7],
        &b[8], &b[9], &b[10], &b[11], &b[12], &b[13], &b[14], &b[15]) != 16) {
        return -1;
    }
    for (int i = 0; i < 16; i++)
        out[i] = (uint8_t)b[i];
    return 0;
}

static void
uuid_generate_v4(uint8_t out[16])
{
    arc4random_buf(out, 16);
    out[6] = (uint8_t)((out[6] & 0x0f) | 0x40);
    out[8] = (uint8_t)((out[8] & 0x3f) | 0x80);
}

static int
mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp))
        return -1;
    memcpy(tmp, path, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST)
                return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST)
        return -1;
    return 0;
}

static int
configure_wal_db(sqlite3 *db)
{
    sqlite3_busy_timeout(db, 5000);
    if (sqlite3_exec(db,
        "PRAGMA journal_mode=WAL;"
        "PRAGMA synchronous=NORMAL;"
        "PRAGMA temp_store=MEMORY;",
        NULL, NULL, NULL) != SQLITE_OK) {
        return -1;
    }
    return 0;
}

static int
lookup_mount_for_dev(dev_t dev, int32_t *fsid0, int32_t *fsid1,
                     char *mnt_out, size_t mnt_sz)
{
    struct statfs *mnts = NULL;
    int n = getmntinfo(&mnts, MNT_NOWAIT);
    for (int i = 0; i < n; i++) {
        /* Avoid stat() on hung/unmounting remote mounts if f_fsid matches,
         * or match f_fsid.val[0] directly (on Darwin dev_t == f_fsid.val[0]
         * for local/HFS+/tmpfs/VirtIOFS mounts). */
        if ((dev_t)mnts[i].f_fsid.val[0] == dev) {
            *fsid0 = mnts[i].f_fsid.val[0];
            *fsid1 = mnts[i].f_fsid.val[1];
            snprintf(mnt_out, mnt_sz, "%s", mnts[i].f_mntonname);
            return 0;
        }
    }
    *fsid0 = (int32_t)dev;
    *fsid1 = 0;
    snprintf(mnt_out, mnt_sz, "dev-%d", (int)dev);
    return -1;
}

static int
open_vol_db(fsed_journal_t *j, fsed_vol_t *v, uint64_t *max_id_out)
{
    char db_path[PATH_MAX];
    if (snprintf(db_path, sizeof(db_path), "%s/%s.sqlite",
                 j->db_dir, v->uuid_str) >= (int)sizeof(db_path)) {
        return -1;
    }
    sqlite3 *db = NULL;
    if (sqlite3_open_v2(db_path, &db,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
            NULL) != SQLITE_OK) {
        if (db)
            sqlite3_close(db);
        return -1;
    }
    configure_wal_db(db);
    const char *schema =
        "CREATE TABLE IF NOT EXISTS events ("
        "  event_id INTEGER PRIMARY KEY,"
        "  ts_unix  REAL NOT NULL,"
        "  flags    INTEGER NOT NULL,"
        "  ino      INTEGER NOT NULL,"
        "  pid      INTEGER NOT NULL,"
        "  path     TEXT NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_events_ts ON events(ts_unix);";
    if (sqlite3_exec(db, schema, NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        return -1;
    }

    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db,
            "SELECT COALESCE(MAX(event_id), 0), COUNT(*) FROM events;",
            -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            uint64_t m = (uint64_t)sqlite3_column_int64(st, 0);
            v->row_count = (uint64_t)sqlite3_column_int64(st, 1);
            if (max_id_out && m > *max_id_out)
                *max_id_out = m;
        }
        sqlite3_finalize(st);
    }

    if (sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO events "
            "(event_id, ts_unix, flags, ino, pid, path) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6);",
            -1, &v->ins_stmt, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        return -1;
    }

    v->db = db;
    return 0;
}

/* Caller holds j->lock */
static fsed_vol_t *
get_or_create_vol_locked(fsed_journal_t *j, dev_t dev, uint64_t *max_id_out)
{
    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        if (j->vols[i].in_use && j->vols[i].dev == dev)
            return &j->vols[i];
    }

    int slot = -1;
    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        if (!j->vols[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return NULL;

    fsed_vol_t *v = &j->vols[slot];
    memset(v, 0, sizeof(*v));
    v->dev = dev;
    lookup_mount_for_dev(dev, &v->fsid0, &v->fsid1,
                         v->mount_point, sizeof(v->mount_point));

    int found = 0;
    if (j->meta_db) {
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(j->meta_db,
                "SELECT uuid FROM volumes WHERE mount_point = ?1 LIMIT 1;",
                -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_text(st, 1, v->mount_point, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) == SQLITE_ROW) {
                const char *u = (const char *)sqlite3_column_text(st, 0);
                if (u && uuid_parse(u, v->uuid) == 0) {
                    snprintf(v->uuid_str, sizeof(v->uuid_str), "%s", u);
                    found = 1;
                }
            }
            sqlite3_finalize(st);
        }
    }

    if (!found) {
        uuid_generate_v4(v->uuid);
        uuid_format(v->uuid, v->uuid_str);
        if (j->meta_db) {
            sqlite3_stmt *st = NULL;
            if (sqlite3_prepare_v2(j->meta_db,
                    "INSERT OR REPLACE INTO volumes "
                    "(mount_point, fsid0, fsid1, uuid) VALUES (?1, ?2, ?3, ?4);",
                    -1, &st, NULL) == SQLITE_OK) {
                sqlite3_bind_text(st, 1, v->mount_point, -1, SQLITE_TRANSIENT);
                sqlite3_bind_int(st, 2, v->fsid0);
                sqlite3_bind_int(st, 3, v->fsid1);
                sqlite3_bind_text(st, 4, v->uuid_str, -1, SQLITE_TRANSIENT);
                sqlite3_step(st);
                sqlite3_finalize(st);
            }
        }
    }

    if (open_vol_db(j, v, max_id_out) != 0)
        return NULL;

    v->in_use = 1;
    return v;
}

fsed_journal_t *
fsed_journal_open(const char *db_dir, uint64_t *max_event_id)
{
    if (max_event_id)
        *max_event_id = 0;

    if (mkdir_p(db_dir, 0755) != 0)
        return NULL;

    fsed_journal_t *j = calloc(1, sizeof(*j));
    if (!j)
        return NULL;
    pthread_mutex_init(&j->lock, NULL);
    snprintf(j->db_dir, sizeof(j->db_dir), "%s", db_dir);

    char meta_path[PATH_MAX];
    snprintf(meta_path, sizeof(meta_path), "%s/volumes.sqlite", db_dir);
    if (sqlite3_open_v2(meta_path, &j->meta_db,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
            NULL) != SQLITE_OK) {
        if (j->meta_db)
            sqlite3_close(j->meta_db);
        pthread_mutex_destroy(&j->lock);
        free(j);
        return NULL;
    }
    configure_wal_db(j->meta_db);
    sqlite3_exec(j->meta_db,
        "CREATE TABLE IF NOT EXISTS volumes ("
        "  mount_point TEXT PRIMARY KEY,"
        "  fsid0       INTEGER NOT NULL,"
        "  fsid1       INTEGER NOT NULL,"
        "  uuid        TEXT NOT NULL"
        ");",
        NULL, NULL, NULL);

    /* Pre-open currently mounted volumes so max_event_id is recovered across
     * daemon restarts. */
    struct statfs *mnts = NULL;
    int n = getmntinfo(&mnts, MNT_NOWAIT);
    pthread_mutex_lock(&j->lock);
    for (int i = 0; i < n; i++) {
        if (strcmp(mnts[i].f_fstypename, "devfs") == 0)
            continue;
        dev_t d = (dev_t)mnts[i].f_fsid.val[0];
        if (d != 0)
            get_or_create_vol_locked(j, d, max_event_id);
    }
    pthread_mutex_unlock(&j->lock);

    return j;
}

void
fsed_journal_close(fsed_journal_t *j)
{
    if (!j)
        return;
    pthread_mutex_lock(&j->lock);
    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        if (j->vols[i].in_use) {
            if (j->vols[i].ins_stmt)
                sqlite3_finalize(j->vols[i].ins_stmt);
            if (j->vols[i].db)
                sqlite3_close(j->vols[i].db);
            j->vols[i].in_use = 0;
        }
    }
    if (j->meta_db) {
        sqlite3_close(j->meta_db);
        j->meta_db = NULL;
    }
    pthread_mutex_unlock(&j->lock);
    pthread_mutex_destroy(&j->lock);
    free(j);
}

int
fsed_journal_get_uuid(fsed_journal_t *j, dev_t dev, uint8_t uuid_out[16])
{
    if (!j || !uuid_out)
        return -1;
    pthread_mutex_lock(&j->lock);
    fsed_vol_t *v = get_or_create_vol_locked(j, dev, NULL);
    if (!v) {
        pthread_mutex_unlock(&j->lock);
        return -1;
    }
    memcpy(uuid_out, v->uuid, 16);
    pthread_mutex_unlock(&j->lock);
    return 0;
}

int
fsed_journal_append_batch(fsed_journal_t *j,
                          const fsed_journal_event_t *events,
                          size_t count)
{
    if (!j || !events || count == 0)
        return 0;

    pthread_mutex_lock(&j->lock);

    /* Group writes by volume with a single WAL transaction per volume. */
    int started[FSED_MAX_VOLUMES];
    memset(started, 0, sizeof(started));

    for (size_t i = 0; i < count; i++) {
        const fsed_journal_event_t *ev = &events[i];
        fsed_vol_t *v = get_or_create_vol_locked(j, ev->dev, NULL);
        if (!v || !v->db || !v->ins_stmt)
            continue;
        int idx = (int)(v - j->vols);
        if (!started[idx]) {
            if (sqlite3_exec(v->db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) == SQLITE_OK)
                started[idx] = 1;
            else
                continue;
        }
        sqlite3_stmt *st = v->ins_stmt;
        sqlite3_reset(st);
        sqlite3_clear_bindings(st);
        sqlite3_bind_int64(st, 1, (sqlite3_int64)ev->event_id);
        sqlite3_bind_double(st, 2, ev->unix_ts);
        sqlite3_bind_int64(st, 3, (sqlite3_int64)ev->flags);
        sqlite3_bind_int64(st, 4, (sqlite3_int64)ev->ino);
        sqlite3_bind_int(st, 5, ev->pid);
        sqlite3_bind_text(st, 6, ev->path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_DONE)
            v->row_count++;
    }

    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        if (!started[i])
            continue;
        fsed_vol_t *v = &j->vols[i];
        sqlite3_exec(v->db, "COMMIT;", NULL, NULL, NULL);
        if (v->row_count > FSED_MAX_ROWS_PER_DB + 10000) {
            sqlite3_stmt *trim = NULL;
            if (sqlite3_prepare_v2(v->db,
                    "DELETE FROM events WHERE event_id IN ("
                    "  SELECT event_id FROM events ORDER BY event_id ASC LIMIT ?1"
                    ");", -1, &trim, NULL) == SQLITE_OK) {
                sqlite3_bind_int64(trim, 1, (sqlite3_int64)(v->row_count - FSED_MAX_ROWS_PER_DB));
                if (sqlite3_step(trim) == SQLITE_DONE)
                    v->row_count = FSED_MAX_ROWS_PER_DB;
                sqlite3_finalize(trim);
            }
        }
    }

    pthread_mutex_unlock(&j->lock);
    return 0;
}

typedef struct {
    fsed_journal_event_t *items;
    size_t                count;
    size_t                cap;
} replay_vec_t;

static int
replay_cmp(const void *a, const void *b)
{
    const fsed_journal_event_t *ea = (const fsed_journal_event_t *)a;
    const fsed_journal_event_t *eb = (const fsed_journal_event_t *)b;
    if (ea->event_id < eb->event_id) return -1;
    if (ea->event_id > eb->event_id) return 1;
    return 0;
}

static void
collect_from_vol(fsed_vol_t *v, uint64_t since_id, replay_vec_t *vec)
{
    if (!v->in_use || !v->db)
        return;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(v->db,
            "SELECT event_id, ts_unix, flags, ino, pid, path "
            "FROM events WHERE event_id > ?1 ORDER BY event_id ASC;",
            -1, &st, NULL) != SQLITE_OK) {
        return;
    }
    sqlite3_bind_int64(st, 1, (sqlite3_int64)since_id);
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (vec->count == vec->cap) {
            size_t ncap = vec->cap ? vec->cap * 2 : 256;
            fsed_journal_event_t *ni = realloc(vec->items, ncap * sizeof(*ni));
            if (!ni)
                break;
            vec->items = ni;
            vec->cap = ncap;
        }
        fsed_journal_event_t *ev = &vec->items[vec->count++];
        ev->event_id = (uint64_t)sqlite3_column_int64(st, 0);
        ev->unix_ts  = sqlite3_column_double(st, 1);
        ev->dev      = v->dev;
        ev->flags    = (uint32_t)sqlite3_column_int64(st, 2);
        ev->ino      = (uint64_t)sqlite3_column_int64(st, 3);
        ev->pid      = (int32_t)sqlite3_column_int(st, 4);
        const char *p = (const char *)sqlite3_column_text(st, 5);
        snprintf(ev->path, sizeof(ev->path), "%s", p ? p : "");
    }
    sqlite3_finalize(st);
}

int
fsed_journal_replay(fsed_journal_t *j,
                    dev_t dev,
                    uint64_t since_id,
                    fsed_replay_cb cb,
                    void *ctx)
{
    if (!j || !cb)
        return -1;

    replay_vec_t vec = { NULL, 0, 0 };

    pthread_mutex_lock(&j->lock);
    if (dev != 0) {
        for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
            if (j->vols[i].in_use && j->vols[i].dev == dev) {
                collect_from_vol(&j->vols[i], since_id, &vec);
                break;
            }
        }
    } else {
        for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
            if (j->vols[i].in_use)
                collect_from_vol(&j->vols[i], since_id, &vec);
        }
    }
    pthread_mutex_unlock(&j->lock);

    if (vec.count > 1)
        qsort(vec.items, vec.count, sizeof(vec.items[0]), replay_cmp);

    for (size_t i = 0; i < vec.count; i++) {
        if (cb(&vec.items[i], ctx) != 0)
            break;
    }
    free(vec.items);
    return 0;
}

uint64_t
fsed_journal_last_id_before_time(fsed_journal_t *j,
                                 dev_t dev,
                                 double target_unix_ts)
{
    if (!j)
        return 0;
    uint64_t best = 0;
    pthread_mutex_lock(&j->lock);
    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        fsed_vol_t *v = &j->vols[i];
        if (!v->in_use || !v->db)
            continue;
        if (dev != 0 && v->dev != dev)
            continue;
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(v->db,
                "SELECT COALESCE(MAX(event_id), 0) FROM events WHERE ts_unix <= ?1;",
                -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_double(st, 1, target_unix_ts);
            if (sqlite3_step(st) == SQLITE_ROW) {
                uint64_t m = (uint64_t)sqlite3_column_int64(st, 0);
                if (m > best)
                    best = m;
            }
            sqlite3_finalize(st);
        }
    }
    pthread_mutex_unlock(&j->lock);
    return best;
}

int
fsed_journal_purge(fsed_journal_t *j, dev_t dev, uint64_t up_to_event_id)
{
    if (!j)
        return -1;
    pthread_mutex_lock(&j->lock);
    for (int i = 0; i < FSED_MAX_VOLUMES; i++) {
        fsed_vol_t *v = &j->vols[i];
        if (!v->in_use || !v->db)
            continue;
        if (dev != 0 && v->dev != dev)
            continue;
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(v->db,
                "DELETE FROM events WHERE event_id <= ?1;",
                -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(st, 1, (sqlite3_int64)up_to_event_id);
            sqlite3_step(st);
            sqlite3_finalize(st);
        }
        sqlite3_stmt *cnt = NULL;
        if (sqlite3_prepare_v2(v->db, "SELECT COUNT(*) FROM events;", -1, &cnt, NULL) == SQLITE_OK) {
            if (sqlite3_step(cnt) == SQLITE_ROW)
                v->row_count = (uint64_t)sqlite3_column_int64(cnt, 0);
            sqlite3_finalize(cnt);
        }
    }
    pthread_mutex_unlock(&j->lock);
    return 0;
}
