/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * main.c -- /usr/bin/eden-ai-ctl CLI for EdenOS opt-in local AI management.
 *
 * Commands:
 *   eden-ai-ctl status
 *   eden-ai-ctl enable
 *   eden-ai-ctl disable
 *   eden-ai-ctl http enable|disable
 *   eden-ai-ctl models list
 *   eden-ai-ctl models add <path.gguf>
 *   eden-ai-ctl generate [--model <name>] --prompt <text> [--json-schema <file>] [--max-tokens <n>] [--budget-mb <n>]
 */

#include "eden_modeld_proto.h"

#include <dirent.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <xpc/xpc.h>

static void print_usage(void) {
    fprintf(stderr,
        "Usage: eden-ai-ctl <command> [args]\n"
        "Commands:\n"
        "  status\n"
        "  enable\n"
        "  disable\n"
        "  http enable|disable\n"
        "  models list\n"
        "  models add <path.gguf>\n"
        "  generate [--model <name>] --prompt <text> [--json-schema <file>] [--max-tokens <n>] [--budget-mb <n>]\n");
}

static int count_models_in_dir(const char *dir, bool print) {
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *de;
    int count = 0;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        size_t len = strlen(de->d_name);
        if (len < 5 || strcmp(de->d_name + len - 5, ".gguf") != 0) continue;
        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
            count++;
            if (print) {
                printf("%s\t%llu bytes\t%s\n", de->d_name, (unsigned long long)st.st_size, full);
            }
        }
    }
    closedir(dp);
    return count;
}

static int list_all_models(bool print) {
    int total = 0;
    total += count_models_in_dir(EDEN_AI_MODELS_SYSTEM_DIR, print);
    const char *home = getenv("HOME");
    if (home && *home) {
        char udir[1024];
        snprintf(udir, sizeof(udir), "%s/Library/Application Support/EdenAI/models", home);
        total += count_models_in_dir(udir, print);
    }
    return total;
}

/* Check if eden-modeld is running via KERN_PROC_ALL without touching XPC */
static bool is_modeld_running(void) {
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL };
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0) return false;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs) return false;
    bool found = false;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) == 0) {
        size_t n = sz / sizeof(struct kinfo_proc);
        for (size_t i = 0; i < n; i++) {
            if (strcmp(procs[i].kp_proc.p_comm, "eden-modeld") == 0) {
                found = true;
                break;
            }
        }
    }
    free(procs);
    return found;
}

static xpc_object_t send_xpc_op(xpc_object_t msg) {
    dispatch_queue_t q = dispatch_queue_create("org.edenos.aictl.xpc", DISPATCH_QUEUE_SERIAL);
    xpc_connection_t conn = xpc_connection_create_mach_service(EDEN_MODELD_MACH_SERVICE, q, 0);
    if (!conn) {
        dispatch_release(q);
        return NULL;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(conn);
    xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, msg);
    xpc_connection_cancel(conn);
    xpc_release(conn);
    dispatch_release(q);
    return reply;
}

static int cmd_status(void) {
    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    int n_models = list_all_models(false);
    bool running = is_modeld_running();
    printf("enabled=%s\n", prefs.enabled ? "true" : "false");
    printf("http=%s\n", prefs.http_enabled ? "true" : "false");
    printf("http_port=%d\n", prefs.http_port);
    printf("idle_timeout_sec=%d\n", prefs.idle_timeout_sec);
    printf("daemon=%s\n", running ? "running" : "stopped");
    printf("models=%d\n", n_models);
    return 0;
}

static int cmd_set_enabled(bool enable) {
    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    prefs.enabled = enable;
    if (!enable) {
        prefs.http_enabled = false;
    }
    if (!eden_ai_prefs_save(&prefs)) {
        fprintf(stderr, "eden-ai-ctl: failed to save preferences\n");
        return 1;
    }
    if (!enable && is_modeld_running()) {
        xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "op", "shutdown");
        xpc_object_t rep = send_xpc_op(msg);
        xpc_release(msg);
        if (rep) xpc_release(rep);
    }
    printf("enabled=%s\n", prefs.enabled ? "true" : "false");
    return 0;
}

static int cmd_http(const char *sub) {
    bool enable;
    if (strcmp(sub, "enable") == 0) enable = true;
    else if (strcmp(sub, "disable") == 0) enable = false;
    else {
        print_usage();
        return 2;
    }

    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    if (enable && !prefs.enabled) {
        fprintf(stderr, "eden-ai-ctl: cannot enable HTTP while local AI is disabled (run 'eden-ai-ctl enable' first)\n");
        return 1;
    }
    prefs.http_enabled = enable;
    if (!eden_ai_prefs_save(&prefs)) {
        fprintf(stderr, "eden-ai-ctl: failed to save preferences\n");
        return 1;
    }

    /* Notify eden-modeld (activating it if enabling HTTP, or stopping HTTP if running) */
    if (enable || is_modeld_running()) {
        xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "op", "set_http");
        xpc_dictionary_set_bool(msg, "enabled", enable);
        xpc_object_t rep = send_xpc_op(msg);
        xpc_release(msg);
        if (!rep || xpc_get_type(rep) != XPC_TYPE_DICTIONARY || !xpc_dictionary_get_bool(rep, "ok")) {
            if (rep) xpc_release(rep);
            if (enable) {
                fprintf(stderr, "eden-ai-ctl: failed to start loopback HTTP server on 127.0.0.1:%d\n", prefs.http_port);
                return 1;
            }
        } else {
            xpc_release(rep);
        }
    }

    printf("http=%s\n", enable ? "true" : "false");
    printf("http_bind=127.0.0.1:%d\n", prefs.http_port);
    return 0;
}

static void mkdir_p(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int cmd_models_add(const char *src_path) {
    int in_fd = open(src_path, O_RDONLY);
    if (in_fd < 0) {
        fprintf(stderr, "eden-ai-ctl: cannot open %s: %s\n", src_path, strerror(errno));
        return 1;
    }
    char magic[4] = {0};
    if (read(in_fd, magic, 4) != 4 || memcmp(magic, "GGUF", 4) != 0) {
        close(in_fd);
        fprintf(stderr, "eden-ai-ctl: %s is not a valid GGUF file (missing GGUF magic)\n", src_path);
        return 1;
    }
    lseek(in_fd, 0, SEEK_SET);

    const char *base = strrchr(src_path, '/');
    base = base ? (base + 1) : src_path;

    char dest_dir[1024];
    snprintf(dest_dir, sizeof(dest_dir), "%s", EDEN_AI_MODELS_SYSTEM_DIR);
    mkdir_p(dest_dir);

    char dest_path[1024];
    snprintf(dest_path, sizeof(dest_path), "%s/%s", dest_dir, base);

    int out_fd = open(dest_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) {
        const char *home = getenv("HOME");
        if (home && *home) {
            snprintf(dest_dir, sizeof(dest_dir), "%s/Library/Application Support/EdenAI/models", home);
            mkdir_p(dest_dir);
            snprintf(dest_path, sizeof(dest_path), "%s/%s", dest_dir, base);
            out_fd = open(dest_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        }
    }
    if (out_fd < 0) {
        close(in_fd);
        fprintf(stderr, "eden-ai-ctl: cannot create %s: %s\n", dest_path, strerror(errno));
        return 1;
    }

    char buf[65536];
    ssize_t n;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out_fd, buf + w, (size_t)(n - w));
            if (r <= 0) {
                close(in_fd);
                close(out_fd);
                fprintf(stderr, "eden-ai-ctl: write failed: %s\n", strerror(errno));
                return 1;
            }
            w += r;
        }
    }
    close(in_fd);
    close(out_fd);

    printf("added=%s\n", dest_path);
    return 0;
}

static char *read_entire_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 0 || sz > 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[nr] = '\0';
    return buf;
}

static int cmd_generate(int argc, char **argv) {
    const char *model = NULL;
    const char *prompt = NULL;
    const char *schema_file = NULL;
    int max_tokens = 64;
    uint64_t budget_mb = 0;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--model") == 0 && i + 1 < argc) {
            model = argv[++i];
        } else if (strcmp(argv[i], "--prompt") == 0 && i + 1 < argc) {
            prompt = argv[++i];
        } else if (strcmp(argv[i], "--json-schema") == 0 && i + 1 < argc) {
            schema_file = argv[++i];
        } else if (strcmp(argv[i], "--max-tokens") == 0 && i + 1 < argc) {
            max_tokens = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--budget-mb") == 0 && i + 1 < argc) {
            budget_mb = (uint64_t)strtoull(argv[++i], NULL, 10);
        }
    }

    if (!prompt) {
        fprintf(stderr, "eden-ai-ctl: --prompt is required\n");
        return 2;
    }

    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    if (!prefs.enabled) {
        fprintf(stderr, "eden-ai-ctl: %s: local AI is disabled (run 'eden-ai-ctl enable')\n",
                eden_ai_error_name(EDEN_AI_ERR_NOT_ENABLED));
        return 1;
    }

    char *schema_buf = NULL;
    if (schema_file) {
        schema_buf = read_entire_file(schema_file);
        if (!schema_buf) {
            fprintf(stderr, "eden-ai-ctl: failed to read schema file %s\n", schema_file);
            return 1;
        }
    }

    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "generate");
    if (model) xpc_dictionary_set_string(msg, "model", model);
    xpc_dictionary_set_string(msg, "prompt", prompt);
    if (schema_buf) xpc_dictionary_set_string(msg, "json_schema", schema_buf);
    xpc_dictionary_set_int64(msg, "max_tokens", max_tokens);
    if (budget_mb > 0) {
        xpc_dictionary_set_uint64(msg, "budget_override_bytes", budget_mb * 1024ULL * 1024ULL);
    }

    xpc_object_t rep = send_xpc_op(msg);
    xpc_release(msg);
    free(schema_buf);

    if (!rep || xpc_get_type(rep) != XPC_TYPE_DICTIONARY) {
        if (rep) xpc_release(rep);
        fprintf(stderr, "eden-ai-ctl: EDEN_AI_ERR_DAEMON_UNAVAILABLE: no reply from eden-modeld\n");
        return 1;
    }

    bool ok = xpc_dictionary_get_bool(rep, "ok");
    if (!ok) {
        const char *ename = xpc_dictionary_get_string(rep, "error_name");
        const char *emsg = xpc_dictionary_get_string(rep, "error");
        fprintf(stderr, "eden-ai-ctl: %s: %s\n",
                ename ? ename : "EDEN_AI_ERR_INFERENCE_FAILED",
                emsg ? emsg : "unknown error");
        xpc_release(rep);
        return 1;
    }

    const char *txt = xpc_dictionary_get_string(rep, "text");
    printf("%s\n", txt ? txt : "");
    xpc_release(rep);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 2;
    }

    if (strcmp(argv[1], "status") == 0) {
        return cmd_status();
    } else if (strcmp(argv[1], "enable") == 0) {
        return cmd_set_enabled(true);
    } else if (strcmp(argv[1], "disable") == 0) {
        return cmd_set_enabled(false);
    } else if (strcmp(argv[1], "http") == 0 && argc >= 3) {
        return cmd_http(argv[2]);
    } else if (strcmp(argv[1], "models") == 0 && argc >= 3) {
        if (strcmp(argv[2], "list") == 0) {
            list_all_models(true);
            return 0;
        } else if (strcmp(argv[2], "add") == 0 && argc >= 4) {
            return cmd_models_add(argv[3]);
        }
    } else if (strcmp(argv[1], "generate") == 0) {
        return cmd_generate(argc - 2, argv + 2);
    }

    print_usage();
    return 2;
}
