/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * apptrace.h -- Shared types and interfaces for EdenOS apptrace.
 */
#ifndef APPTRACE_H
#define APPTRACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>

#define APPTRACE_SCHEMA_VERSION 1
#define APPTRACE_DEFAULT_MAX_STREAM_BYTES (16ULL * 1024ULL * 1024ULL)
#define APPTRACE_DEFAULT_MAX_SYSLOG_BYTES (16ULL * 1024ULL * 1024ULL)
#define APPTRACE_DEFAULT_IPS_WAIT_MS 15000
#define APPTRACE_UNIMPL_LIMIT_NOTE \
    "Only stubs using EDEN_UNIMPL_LOG ([EDEN-UNIMPL]) are detected; stubs that do not use this macro are not seen."
#define APPTRACE_ATTACH_LIMIT_NOTE \
    "Attached to a running process: earlier stdout, stderr, and startup output before attach are not available."

#define APPTRACE_PATH_MAX 1024
#define APPTRACE_LINE_CAP 65536

typedef enum {
    APPTRACE_MODE_RUN = 0,
    APPTRACE_MODE_ATTACH = 1,
} apptrace_mode_t;

typedef enum {
    FAIL_NONE = 0,
    FAIL_UNFINISHED_FUNCTION,
    FAIL_MISSING_LIBRARY,
    FAIL_MISSING_SYMBOL,
    FAIL_UNRECOGNIZED_SELECTOR,
    FAIL_OBJC_EXCEPTION,
    FAIL_FATAL_LOG,
    FAIL_PRE_CRASH_ERROR,
    FAIL_CRASH_SIGNAL,
    FAIL_HANG_TIMEOUT,
    FAIL_NONZERO_EXIT,
    FAIL_EXEC_ERROR,
} apptrace_fail_kind_t;

typedef struct {
    char path[APPTRACE_PATH_MAX];
    char bundle_path[APPTRACE_PATH_MAX];
    char executable[APPTRACE_PATH_MAX];
    char name[256];
    char bundle_id[256];
    char short_version[128];
    char bundle_version[128];
    bool is_bundle;
} apptrace_app_info_t;

typedef struct {
    char key[256];
    char value[1024];
    bool redacted;
} apptrace_env_entry_t;

typedef struct {
    pid_t pid;
    pid_t ppid;
    char path[APPTRACE_PATH_MAX];
    int64_t start_wall_ms;
    int64_t end_wall_ms;
    char start_iso[40];
    char end_iso[40];
    bool is_root;
    bool alive;
    bool exited;
    bool has_exit_status;
    int exit_code;
    int exit_signal;
    bool kq_registered;
} apptrace_proc_t;

typedef struct {
    char filename[256];
    char rel_path[320];
    char proc_name[256];
    pid_t pid;
    int crashing_thread;
    char exception_type[128];
    char exception_signal[64];
    char exception_subtype[256];
    char termination_indicator[256];
    char asi[512];
    char top_frame[512];
    char **frames;
    size_t frame_count;
    char capture_time[64];
} apptrace_crash_t;

typedef struct {
    char filename[256];
    char rel_path[320];
    pid_t pid;
    char reason[64];
    char tool[32];
    char timestamp[40];
    char top_frame[512];
    bool main_thread_idle;
} apptrace_spindump_t;

typedef struct {
    apptrace_fail_kind_t kind;
    int64_t order_seq;
    int64_t wall_ms;
    char timestamp[40];
    char rel_time[24];
    char source_file[320];
    uint64_t source_line;
    pid_t pid;
    char key[384];
    char detail[1024];
} apptrace_failure_t;

typedef struct {
    char **paths;
    int64_t *mtimes_ns;
    size_t count;
    size_t cap;
} apptrace_ips_snapshot_t;

typedef struct {
    char report_dir[APPTRACE_PATH_MAX];
    bool report_dir_auto;
    apptrace_mode_t mode;
    bool deep;
    int timeout_sec;
    uint64_t max_stream_bytes;

    char eden_product[128];
    char eden_version[128];
    char eden_build[128];
    char eden_commit[128];
    char os_uname[256];
    char arch[64];

    apptrace_app_info_t app;
    char cwd[APPTRACE_PATH_MAX];
    char **command;
    size_t command_count;

    apptrace_env_entry_t *env_changes;
    size_t env_change_count;
    char **redacted_env_keys;
    size_t redacted_env_count;

    int64_t start_wall_ms;
    int64_t start_mono_ms;
    int64_t end_wall_ms;
    char start_iso[40];
    char start_local_log[32];
    char end_iso[40];
    double duration_sec;
    bool finished;
    bool interrupted;
    bool timed_out;
    int exec_errno;

    uint64_t stdout_bytes_total;
    uint64_t stdout_bytes_written;
    uint64_t stdout_bytes_dropped;
    uint64_t stdout_lines;
    bool stdout_truncated;

    uint64_t stderr_bytes_total;
    uint64_t stderr_bytes_written;
    uint64_t stderr_bytes_dropped;
    uint64_t stderr_lines;
    bool stderr_truncated;

    uint64_t syslog_lines;
    uint64_t syslog_bytes_written;
    bool syslog_truncated;
    bool syslog_available;
    char syslog_status[256];
    int ips_wait_ms;

    apptrace_proc_t *procs;
    size_t proc_count;
    size_t proc_cap;

    apptrace_crash_t *crashes;
    size_t crash_count;
    size_t crash_cap;

    apptrace_spindump_t *spindumps;
    size_t spindump_count;
    size_t spindump_cap;
} apptrace_session_t;

/* util.c */
int64_t apptrace_now_wall_ms(void);
int64_t apptrace_now_mono_ms(void);
void apptrace_format_iso_utc(int64_t wall_ms, char *buf, size_t cap);
void apptrace_format_local_log_time(int64_t wall_ms, char *buf, size_t cap);
int64_t apptrace_parse_iso_utc_ms(const char *s);
int apptrace_mkdir_p(const char *path, mode_t mode);
int apptrace_write_file_atomic(const char *path, const char *data, size_t len);
char *apptrace_read_file_all(const char *path, size_t max_bytes, size_t *out_len);
void apptrace_json_escape_fp(FILE *fp, const char *s);
bool apptrace_json_get_string(const char *json, const char *key, char *out, size_t cap);
bool apptrace_json_get_int64(const char *json, const char *key, int64_t *out);
bool apptrace_json_get_bool(const char *json, const char *key, bool *out);
bool apptrace_env_is_sensitive(const char *key, const char *val);
const char *apptrace_signal_name(int sig);
void apptrace_collect_system_info(apptrace_session_t *sess);
bool apptrace_resolve_target(const char *target, apptrace_app_info_t *info,
                             char ***out_default_args, size_t *out_default_argc);
void apptrace_free_session(apptrace_session_t *sess);

/* proc_track.c */
apptrace_proc_t *apptrace_proc_find(apptrace_session_t *sess, pid_t pid);
bool apptrace_proc_is_tracked(const apptrace_session_t *sess, pid_t pid);
apptrace_proc_t *apptrace_proc_add(apptrace_session_t *sess, pid_t pid, pid_t ppid,
                                   const char *path_hint, int64_t start_wall_ms,
                                   bool is_root, int kq_fd, FILE *proc_log_fp);
void apptrace_proc_mark_exit(apptrace_session_t *sess, pid_t pid, int wait_status,
                             bool has_status, FILE *proc_log_fp);
void apptrace_proc_scan_tree(apptrace_session_t *sess, int kq_fd, FILE *proc_log_fp);
void apptrace_proc_drain_kqueue(apptrace_session_t *sess, int kq_fd, FILE *proc_log_fp);
bool apptrace_proc_any_alive(const apptrace_session_t *sess);
void apptrace_proc_signal_all(const apptrace_session_t *sess, int sig);
bool apptrace_proc_get_info(pid_t pid, pid_t *out_ppid, char *out_path, size_t path_cap,
                            int64_t *out_start_ms);

void apptrace_ips_snapshot_init(apptrace_ips_snapshot_t *snap);
void apptrace_ips_snapshot_free(apptrace_ips_snapshot_t *snap);
void apptrace_ips_snapshot_take(apptrace_ips_snapshot_t *snap);
void apptrace_parse_ips_details(const char *data, apptrace_crash_t *cr);
void apptrace_free_crash(apptrace_crash_t *cr);
size_t apptrace_ips_collect_new(apptrace_session_t *sess, const apptrace_ips_snapshot_t *before);
bool apptrace_signal_expects_ips(int sig);

bool apptrace_spindump_main_thread_idle(const char *path);
bool apptrace_run_spindump(apptrace_session_t *sess, pid_t pid, const char *reason);
pid_t apptrace_syslog_stream_start(int *out_fd, int *out_err_fd);
void apptrace_syslog_backfill(apptrace_session_t *sess, FILE *syslog_fp);
bool apptrace_syslog_line_matches(const apptrace_session_t *sess, const char *line, pid_t *out_pid);

/* analyze.c */
const char *apptrace_fail_kind_str(apptrace_fail_kind_t kind);
int apptrace_write_meta(const apptrace_session_t *sess);
int apptrace_generate_report(apptrace_session_t *sess, bool print_to_stdout);
int apptrace_cmd_summary(const char *report_dir, bool reanalyze);

/* zip_export.c */
int apptrace_cmd_export(const char *report_dir, const char *zip_path);

#endif /* APPTRACE_H */
