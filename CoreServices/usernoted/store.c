/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * store.c -- SQLite3 WAL persistence layer for EdenOS usernoted.
 */

#include "store.h"

#include <errno.h>
#include <libgen.h>
#include <math.h>
#include <pthread.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct un_store {
    sqlite3 *db;
    pthread_mutex_t mu;
    char *path;
};

static char *col_str(sqlite3_stmt *stmt, int col) {
    const unsigned char *t = sqlite3_column_text(stmt, col);
    return strdup(t ? (const char *)t : "");
}

static void mkdir_p(const char *path) {
    char *tmp = strdup(path);
    if (!tmp)
        return;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
    free(tmp);
}

static const char *kSchemaSQL =
    "PRAGMA journal_mode=WAL;"
    "PRAGMA synchronous=NORMAL;"
    "PRAGMA busy_timeout=5000;"
    "CREATE TABLE IF NOT EXISTS delivered ("
    "  id TEXT PRIMARY KEY,"
    "  bundle_id TEXT NOT NULL,"
    "  thread_id TEXT NOT NULL DEFAULT '',"
    "  category_id TEXT NOT NULL DEFAULT '',"
    "  title TEXT NOT NULL DEFAULT '',"
    "  subtitle TEXT NOT NULL DEFAULT '',"
    "  body TEXT NOT NULL DEFAULT '',"
    "  user_info BLOB,"
    "  sound TEXT NOT NULL DEFAULT '',"
    "  badge INTEGER NOT NULL DEFAULT 0,"
    "  delivered_at REAL NOT NULL,"
    "  read_flag INTEGER NOT NULL DEFAULT 0,"
    "  dismissed_flag INTEGER NOT NULL DEFAULT 0,"
    "  dnd_suppressed INTEGER NOT NULL DEFAULT 0"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_delivered_bundle ON delivered(bundle_id, delivered_at DESC);"
    "CREATE TABLE IF NOT EXISTS pending ("
    "  id TEXT PRIMARY KEY,"
    "  bundle_id TEXT NOT NULL,"
    "  thread_id TEXT NOT NULL DEFAULT '',"
    "  category_id TEXT NOT NULL DEFAULT '',"
    "  title TEXT NOT NULL DEFAULT '',"
    "  subtitle TEXT NOT NULL DEFAULT '',"
    "  body TEXT NOT NULL DEFAULT '',"
    "  user_info BLOB,"
    "  sound TEXT NOT NULL DEFAULT '',"
    "  badge INTEGER NOT NULL DEFAULT 0,"
    "  trigger_type INTEGER NOT NULL DEFAULT 1,"
    "  fire_at REAL NOT NULL,"
    "  interval_sec REAL NOT NULL DEFAULT 0,"
    "  repeats INTEGER NOT NULL DEFAULT 0"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_pending_fire ON pending(fire_at ASC);"
    "CREATE TABLE IF NOT EXISTS app_prefs ("
    "  bundle_id TEXT PRIMARY KEY,"
    "  enabled INTEGER NOT NULL DEFAULT 1,"
    "  style INTEGER NOT NULL DEFAULT 1,"
    "  sound INTEGER NOT NULL DEFAULT 1,"
    "  badge INTEGER NOT NULL DEFAULT 1"
    ");"
    "CREATE TABLE IF NOT EXISTS focus_state ("
    "  key TEXT PRIMARY KEY,"
    "  value TEXT NOT NULL"
    ");";

un_store_t *un_store_open(const char *db_path) {
    if (!db_path || !*db_path)
        return NULL;
    char *dir_copy = strdup(db_path);
    if (dir_copy) {
        char *d = dirname(dir_copy);
        if (d && *d)
            mkdir_p(d);
        free(dir_copy);
    }

    un_store_t *st = (un_store_t *)calloc(1, sizeof(*st));
    if (!st)
        return NULL;
    pthread_mutex_init(&st->mu, NULL);
    st->path = strdup(db_path);

    int rc = sqlite3_open_v2(
        db_path, &st->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, NULL);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "usernoted: sqlite3_open(%s) failed: %s\n", db_path,
                st->db ? sqlite3_errmsg(st->db) : "oom");
        if (st->db)
            sqlite3_close(st->db);
        pthread_mutex_destroy(&st->mu);
        free(st->path);
        free(st);
        return NULL;
    }

    char *errmsg = NULL;
    rc = sqlite3_exec(st->db, kSchemaSQL, NULL, NULL, &errmsg);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "usernoted: schema init failed: %s\n", errmsg ? errmsg : "unknown");
        sqlite3_free(errmsg);
        sqlite3_close(st->db);
        pthread_mutex_destroy(&st->mu);
        free(st->path);
        free(st);
        return NULL;
    }
    return st;
}

void un_store_close(un_store_t *st) {
    if (!st)
        return;
    pthread_mutex_lock(&st->mu);
    if (st->db) {
        sqlite3_close(st->db);
        st->db = NULL;
    }
    pthread_mutex_unlock(&st->mu);
    pthread_mutex_destroy(&st->mu);
    free(st->path);
    free(st);
}

const char *un_store_path(const un_store_t *st) {
    return st ? st->path : "";
}

bool un_store_insert_delivered(un_store_t *st, const un_delivered_rec_t *rec) {
    if (!st || !rec || !rec->id || !rec->bundle_id)
        return false;
    static const char *sql =
        "INSERT OR REPLACE INTO delivered "
        "(id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, sound, badge, "
        " delivered_at, read_flag, dismissed_flag, dnd_suppressed) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    bool ok = false;
    if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, rec->id, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, rec->bundle_id, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, rec->thread_id ? rec->thread_id : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, rec->category_id ? rec->category_id : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, rec->title ? rec->title : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, rec->subtitle ? rec->subtitle : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, rec->body ? rec->body : "", -1, SQLITE_TRANSIENT);
        if (rec->user_info && rec->user_info_len > 0) {
            sqlite3_bind_blob(stmt, 8, rec->user_info, (int)rec->user_info_len, SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(stmt, 8);
        }
        sqlite3_bind_text(stmt, 9, rec->sound ? rec->sound : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 10, rec->badge);
        sqlite3_bind_double(stmt, 11, rec->delivered_at);
        sqlite3_bind_int(stmt, 12, rec->read_flag);
        sqlite3_bind_int(stmt, 13, rec->dismissed_flag);
        sqlite3_bind_int(stmt, 14, rec->dnd_suppressed);
        ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);
    return ok;
}

bool un_store_insert_pending(un_store_t *st, const un_pending_rec_t *rec) {
    if (!st || !rec || !rec->id || !rec->bundle_id)
        return false;
    static const char *sql =
        "INSERT OR REPLACE INTO pending "
        "(id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, sound, badge, "
        " trigger_type, fire_at, interval_sec, repeats) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    bool ok = false;
    if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, rec->id, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, rec->bundle_id, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, rec->thread_id ? rec->thread_id : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, rec->category_id ? rec->category_id : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, rec->title ? rec->title : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, rec->subtitle ? rec->subtitle : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, rec->body ? rec->body : "", -1, SQLITE_TRANSIENT);
        if (rec->user_info && rec->user_info_len > 0) {
            sqlite3_bind_blob(stmt, 8, rec->user_info, (int)rec->user_info_len, SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(stmt, 8);
        }
        sqlite3_bind_text(stmt, 9, rec->sound ? rec->sound : "", -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 10, rec->badge);
        sqlite3_bind_int(stmt, 11, rec->trigger_type);
        sqlite3_bind_double(stmt, 12, rec->fire_at);
        sqlite3_bind_double(stmt, 13, rec->interval_sec);
        sqlite3_bind_int(stmt, 14, rec->repeats);
        ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);
    return ok;
}

static void fill_delivered_from_stmt(sqlite3_stmt *stmt, un_delivered_rec_t *r) {
    memset(r, 0, sizeof(*r));
    r->id = col_str(stmt, 0);
    r->bundle_id = col_str(stmt, 1);
    r->thread_id = col_str(stmt, 2);
    r->category_id = col_str(stmt, 3);
    r->title = col_str(stmt, 4);
    r->subtitle = col_str(stmt, 5);
    r->body = col_str(stmt, 6);
    const void *blob = sqlite3_column_blob(stmt, 7);
    int blen = sqlite3_column_bytes(stmt, 7);
    if (blob && blen > 0) {
        r->user_info = (uint8_t *)malloc((size_t)blen);
        if (r->user_info) {
            memcpy(r->user_info, blob, (size_t)blen);
            r->user_info_len = (size_t)blen;
        }
    }
    r->sound = col_str(stmt, 8);
    r->badge = sqlite3_column_int64(stmt, 9);
    r->delivered_at = sqlite3_column_double(stmt, 10);
    r->read_flag = sqlite3_column_int(stmt, 11);
    r->dismissed_flag = sqlite3_column_int(stmt, 12);
    r->dnd_suppressed = sqlite3_column_int(stmt, 13);
}

bool un_store_get_delivered(un_store_t *st, const char *bundle_id, un_delivered_rec_t **out_recs,
                            size_t *out_count) {
    if (!st || !out_recs || !out_count)
        return false;
    *out_recs = NULL;
    *out_count = 0;

    bool filter = (bundle_id && *bundle_id);
    const char *sql =
        filter ? "SELECT id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, "
                 "sound, badge, "
                 "delivered_at, read_flag, dismissed_flag, dnd_suppressed FROM delivered "
                 "WHERE bundle_id = ? ORDER BY delivered_at DESC;"
               : "SELECT id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, "
                 "sound, badge, "
                 "delivered_at, read_flag, dismissed_flag, dnd_suppressed FROM delivered "
                 "ORDER BY delivered_at DESC;";

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    un_delivered_rec_t *arr = NULL;
    size_t count = 0, cap = 0;
    bool ok = false;

    if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (filter)
            sqlite3_bind_text(stmt, 1, bundle_id, -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (count == cap) {
                size_t ncap = cap ? cap * 2 : 16;
                un_delivered_rec_t *na = (un_delivered_rec_t *)realloc(arr, ncap * sizeof(*na));
                if (!na) {
                    un_delivered_list_free(arr, count);
                    sqlite3_finalize(stmt);
                    pthread_mutex_unlock(&st->mu);
                    return false;
                }
                arr = na;
                cap = ncap;
            }
            fill_delivered_from_stmt(stmt, &arr[count]);
            count++;
        }
        sqlite3_finalize(stmt);
        ok = true;
    }
    pthread_mutex_unlock(&st->mu);
    *out_recs = arr;
    *out_count = count;
    return ok;
}

bool un_store_find_delivered(un_store_t *st, const char *bundle_id, const char *id,
                             un_delivered_rec_t *out_rec) {
    if (!st || !id || !out_rec)
        return false;
    memset(out_rec, 0, sizeof(*out_rec));

    bool filter = (bundle_id && *bundle_id);
    const char *sql =
        filter ? "SELECT id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, "
                 "sound, badge, "
                 "delivered_at, read_flag, dismissed_flag, dnd_suppressed FROM delivered "
                 "WHERE id = ? AND bundle_id = ? LIMIT 1;"
               : "SELECT id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, "
                 "sound, badge, "
                 "delivered_at, read_flag, dismissed_flag, dnd_suppressed FROM delivered "
                 "WHERE id = ? LIMIT 1;";

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    bool found = false;
    if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
        if (filter)
            sqlite3_bind_text(stmt, 2, bundle_id, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            fill_delivered_from_stmt(stmt, out_rec);
            found = true;
        }
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);
    return found;
}

void un_delivered_free(un_delivered_rec_t *r) {
    if (!r)
        return;
    free(r->id);
    free(r->bundle_id);
    free(r->thread_id);
    free(r->category_id);
    free(r->title);
    free(r->subtitle);
    free(r->body);
    free(r->sound);
    free(r->user_info);
    memset(r, 0, sizeof(*r));
}

void un_delivered_list_free(un_delivered_rec_t *recs, size_t count) {
    if (!recs)
        return;
    for (size_t i = 0; i < count; i++) {
        un_delivered_free(&recs[i]);
    }
    free(recs);
}

bool un_store_get_pending(un_store_t *st, const char *bundle_id, un_pending_rec_t **out_recs,
                          size_t *out_count) {
    if (!st || !out_recs || !out_count)
        return false;
    *out_recs = NULL;
    *out_count = 0;

    bool filter = (bundle_id && *bundle_id);
    const char *sql = filter ? "SELECT id, bundle_id, thread_id, category_id, title, subtitle, "
                               "body, user_info, sound, badge, "
                               "trigger_type, fire_at, interval_sec, repeats FROM pending "
                               "WHERE bundle_id = ? ORDER BY fire_at ASC;"
                             : "SELECT id, bundle_id, thread_id, category_id, title, subtitle, "
                               "body, user_info, sound, badge, "
                               "trigger_type, fire_at, interval_sec, repeats FROM pending "
                               "ORDER BY fire_at ASC;";

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    un_pending_rec_t *arr = NULL;
    size_t count = 0, cap = 0;
    bool ok = false;

    if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (filter)
            sqlite3_bind_text(stmt, 1, bundle_id, -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (count == cap) {
                size_t ncap = cap ? cap * 2 : 16;
                un_pending_rec_t *na = (un_pending_rec_t *)realloc(arr, ncap * sizeof(*na));
                if (!na) {
                    un_pending_list_free(arr, count);
                    sqlite3_finalize(stmt);
                    pthread_mutex_unlock(&st->mu);
                    return false;
                }
                arr = na;
                cap = ncap;
            }
            un_pending_rec_t *r = &arr[count];
            memset(r, 0, sizeof(*r));
            r->id = col_str(stmt, 0);
            r->bundle_id = col_str(stmt, 1);
            r->thread_id = col_str(stmt, 2);
            r->category_id = col_str(stmt, 3);
            r->title = col_str(stmt, 4);
            r->subtitle = col_str(stmt, 5);
            r->body = col_str(stmt, 6);
            const void *blob = sqlite3_column_blob(stmt, 7);
            int blen = sqlite3_column_bytes(stmt, 7);
            if (blob && blen > 0) {
                r->user_info = (uint8_t *)malloc((size_t)blen);
                if (r->user_info) {
                    memcpy(r->user_info, blob, (size_t)blen);
                    r->user_info_len = (size_t)blen;
                }
            }
            r->sound = col_str(stmt, 8);
            r->badge = sqlite3_column_int64(stmt, 9);
            r->trigger_type = sqlite3_column_int(stmt, 10);
            r->fire_at = sqlite3_column_double(stmt, 11);
            r->interval_sec = sqlite3_column_double(stmt, 12);
            r->repeats = sqlite3_column_int(stmt, 13);
            count++;
        }
        sqlite3_finalize(stmt);
        ok = true;
    }
    pthread_mutex_unlock(&st->mu);
    *out_recs = arr;
    *out_count = count;
    return ok;
}

void un_pending_list_free(un_pending_rec_t *recs, size_t count) {
    if (!recs)
        return;
    for (size_t i = 0; i < count; i++) {
        free(recs[i].id);
        free(recs[i].bundle_id);
        free(recs[i].thread_id);
        free(recs[i].category_id);
        free(recs[i].title);
        free(recs[i].subtitle);
        free(recs[i].body);
        free(recs[i].sound);
        free(recs[i].user_info);
    }
    free(recs);
}

static bool remove_from_table(un_store_t *st, const char *table, const char *bundle_id,
                              const char *const *ids, size_t id_count) {
    if (!st)
        return false;
    pthread_mutex_lock(&st->mu);
    bool ok = true;
    char sql[256];
    if (id_count == 0) {
        if (bundle_id && *bundle_id) {
            snprintf(sql, sizeof(sql), "DELETE FROM %s WHERE bundle_id = ?;", table);
            sqlite3_stmt *stmt = NULL;
            if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, bundle_id, -1, SQLITE_TRANSIENT);
                ok = (sqlite3_step(stmt) == SQLITE_DONE);
                sqlite3_finalize(stmt);
            } else {
                ok = false;
            }
        } else {
            snprintf(sql, sizeof(sql), "DELETE FROM %s;", table);
            ok = (sqlite3_exec(st->db, sql, NULL, NULL, NULL) == SQLITE_OK);
        }
    } else {
        if (bundle_id && *bundle_id) {
            snprintf(sql, sizeof(sql), "DELETE FROM %s WHERE bundle_id = ? AND id = ?;", table);
        } else {
            snprintf(sql, sizeof(sql), "DELETE FROM %s WHERE id = ?;", table);
        }
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            for (size_t i = 0; i < id_count; i++) {
                sqlite3_reset(stmt);
                if (bundle_id && *bundle_id) {
                    sqlite3_bind_text(stmt, 1, bundle_id, -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 2, ids[i] ? ids[i] : "", -1, SQLITE_TRANSIENT);
                } else {
                    sqlite3_bind_text(stmt, 1, ids[i] ? ids[i] : "", -1, SQLITE_TRANSIENT);
                }
                if (sqlite3_step(stmt) != SQLITE_DONE)
                    ok = false;
            }
            sqlite3_finalize(stmt);
        } else {
            ok = false;
        }
    }
    pthread_mutex_unlock(&st->mu);
    return ok;
}

bool un_store_remove_delivered(un_store_t *st, const char *bundle_id, const char *const *ids,
                               size_t id_count) {
    return remove_from_table(st, "delivered", bundle_id, ids, id_count);
}

bool un_store_remove_pending(un_store_t *st, const char *bundle_id, const char *const *ids,
                             size_t id_count) {
    return remove_from_table(st, "pending", bundle_id, ids, id_count);
}

size_t un_store_promote_due(un_store_t *st, double now, bool dnd_active) {
    if (!st)
        return 0;
    pthread_mutex_lock(&st->mu);

    const char *sel_sql =
        "SELECT id, bundle_id, thread_id, category_id, title, subtitle, body, user_info, sound, "
        "badge, "
        "trigger_type, fire_at, interval_sec, repeats FROM pending WHERE fire_at <= ?;";
    sqlite3_stmt *sel = NULL;
    un_pending_rec_t *due = NULL;
    size_t count = 0, cap = 0;

    if (sqlite3_prepare_v2(st->db, sel_sql, -1, &sel, NULL) == SQLITE_OK) {
        sqlite3_bind_double(sel, 1, now);
        while (sqlite3_step(sel) == SQLITE_ROW) {
            if (count == cap) {
                size_t ncap = cap ? cap * 2 : 8;
                un_pending_rec_t *na = (un_pending_rec_t *)realloc(due, ncap * sizeof(*na));
                if (!na)
                    break;
                due = na;
                cap = ncap;
            }
            un_pending_rec_t *r = &due[count];
            memset(r, 0, sizeof(*r));
            r->id = col_str(sel, 0);
            r->bundle_id = col_str(sel, 1);
            r->thread_id = col_str(sel, 2);
            r->category_id = col_str(sel, 3);
            r->title = col_str(sel, 4);
            r->subtitle = col_str(sel, 5);
            r->body = col_str(sel, 6);
            const void *blob = sqlite3_column_blob(sel, 7);
            int blen = sqlite3_column_bytes(sel, 7);
            if (blob && blen > 0) {
                r->user_info = (uint8_t *)malloc((size_t)blen);
                if (r->user_info) {
                    memcpy(r->user_info, blob, (size_t)blen);
                    r->user_info_len = (size_t)blen;
                }
            }
            r->sound = col_str(sel, 8);
            r->badge = sqlite3_column_int64(sel, 9);
            r->trigger_type = sqlite3_column_int(sel, 10);
            r->fire_at = sqlite3_column_double(sel, 11);
            r->interval_sec = sqlite3_column_double(sel, 12);
            r->repeats = sqlite3_column_int(sel, 13);
            count++;
        }
        sqlite3_finalize(sel);
    }

    if (count > 0) {
        sqlite3_exec(st->db, "BEGIN IMMEDIATE;", NULL, NULL, NULL);
        const char *ins_sql = "INSERT OR REPLACE INTO delivered "
                              "(id, bundle_id, thread_id, category_id, title, subtitle, body, "
                              "user_info, sound, badge, "
                              " delivered_at, read_flag, dismissed_flag, dnd_suppressed) "
                              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, 0, ?);";
        const char *del_sql = "DELETE FROM pending WHERE id = ?;";
        const char *upd_sql = "UPDATE pending SET fire_at = ? WHERE id = ?;";

        sqlite3_stmt *ins = NULL, *del = NULL, *upd = NULL;
        sqlite3_prepare_v2(st->db, ins_sql, -1, &ins, NULL);
        sqlite3_prepare_v2(st->db, del_sql, -1, &del, NULL);
        sqlite3_prepare_v2(st->db, upd_sql, -1, &upd, NULL);

        for (size_t i = 0; i < count; i++) {
            un_pending_rec_t *r = &due[i];
            if (ins) {
                sqlite3_reset(ins);
                sqlite3_bind_text(ins, 1, r->id, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 2, r->bundle_id, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 3, r->thread_id, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 4, r->category_id, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 5, r->title, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 6, r->subtitle, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(ins, 7, r->body, -1, SQLITE_TRANSIENT);
                if (r->user_info && r->user_info_len > 0) {
                    sqlite3_bind_blob(ins, 8, r->user_info, (int)r->user_info_len,
                                      SQLITE_TRANSIENT);
                } else {
                    sqlite3_bind_null(ins, 8);
                }
                sqlite3_bind_text(ins, 9, r->sound, -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(ins, 10, r->badge);
                sqlite3_bind_double(ins, 11, now);
                sqlite3_bind_int(ins, 12, dnd_active ? 1 : 0);
                sqlite3_step(ins);
            }
            if (r->repeats && r->interval_sec > 0.0) {
                if (upd) {
                    sqlite3_reset(upd);
                    sqlite3_bind_double(upd, 1, now + r->interval_sec);
                    sqlite3_bind_text(upd, 2, r->id, -1, SQLITE_TRANSIENT);
                    sqlite3_step(upd);
                }
            } else {
                if (del) {
                    sqlite3_reset(del);
                    sqlite3_bind_text(del, 1, r->id, -1, SQLITE_TRANSIENT);
                    sqlite3_step(del);
                }
            }
        }
        if (ins)
            sqlite3_finalize(ins);
        if (del)
            sqlite3_finalize(del);
        if (upd)
            sqlite3_finalize(upd);
        sqlite3_exec(st->db, "COMMIT;", NULL, NULL, NULL);
    }

    pthread_mutex_unlock(&st->mu);
    un_pending_list_free(due, count);
    return count;
}

bool un_store_next_fire_at(un_store_t *st, double *out_fire_at) {
    if (!st || !out_fire_at)
        return false;
    bool found = false;
    double earliest = 0.0;

    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(st->db, "SELECT MIN(fire_at) FROM pending;", -1, &stmt, NULL) ==
        SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW && sqlite3_column_type(stmt, 0) != SQLITE_NULL) {
            earliest = sqlite3_column_double(stmt, 0);
            found = true;
        }
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);

    if (found)
        *out_fire_at = earliest;
    return found;
}

uint64_t un_timer_compute_delay_ns(bool has_next, double next_fire_at, double now) {
    if (!has_next || !isfinite(next_fire_at) || !isfinite(now)) {
        return UN_TIMER_DISARMED;
    }
    double delta_sec = next_fire_at - now;
    if (delta_sec <= 0.0) {
        return 0ULL;
    }
    double max_sec = (double)UN_TIMER_MAX_SLEEP_NS / 1e9;
    if (delta_sec >= max_sec) {
        return UN_TIMER_MAX_SLEEP_NS;
    }
    double ns = ceil(delta_sec * 1e9);
    if (ns <= 0.0) {
        return 0ULL;
    }
    if (ns >= (double)UN_TIMER_MAX_SLEEP_NS) {
        return UN_TIMER_MAX_SLEEP_NS;
    }
    return (uint64_t)ns;
}

bool un_store_get_dnd(un_store_t *st) {
    if (!st)
        return false;
    bool dnd = false;
    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(st->db, "SELECT value FROM focus_state WHERE key = 'dnd';", -1, &stmt,
                           NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *v = sqlite3_column_text(stmt, 0);
            if (v && (strcmp((const char *)v, "1") == 0 || strcmp((const char *)v, "true") == 0)) {
                dnd = true;
            }
        }
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);
    return dnd;
}

bool un_store_set_dnd(un_store_t *st, bool enabled) {
    if (!st)
        return false;
    pthread_mutex_lock(&st->mu);
    sqlite3_stmt *stmt = NULL;
    bool ok = false;
    if (sqlite3_prepare_v2(st->db,
                           "INSERT OR REPLACE INTO focus_state (key, value) VALUES ('dnd', ?);", -1,
                           &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, enabled ? "1" : "0", -1, SQLITE_STATIC);
        ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
    }
    pthread_mutex_unlock(&st->mu);
    return ok;
}
