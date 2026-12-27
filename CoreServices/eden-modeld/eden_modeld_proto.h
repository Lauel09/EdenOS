/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * eden_modeld_proto.h -- Shared IPC protocol, error codes, and org.edenos.ai
 * preferences helpers for eden-modeld, FoundationModels.framework, and eden-ai-ctl.
 */
#ifndef EDEN_MODELD_PROTO_H
#define EDEN_MODELD_PROTO_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define EDEN_MODELD_MACH_SERVICE "org.edenos.modeld"
#define EDEN_MODELD_XPC_ALT_SERVICE "org.edenos.modeld.xpc"
#define EDEN_AI_PREFS_SYSTEM_PATH "/Library/Preferences/org.edenos.ai.plist"
#define EDEN_AI_MODELS_SYSTEM_DIR "/Library/Application Support/EdenAI/models"
#define EDEN_AI_DEFAULT_HTTP_PORT 11435
#define EDEN_AI_DEFAULT_IDLE_TIMEOUT 120

/* Structured EdenAI error codes */
#define EDEN_AI_OK 0
#define EDEN_AI_ERR_NOT_ENABLED -1001
#define EDEN_AI_ERR_INSUFFICIENT_MEMORY -1002
#define EDEN_AI_ERR_MODEL_NOT_FOUND -1003
#define EDEN_AI_ERR_MODEL_LOAD_FAILED -1004
#define EDEN_AI_ERR_GRAMMAR_INVALID -1005
#define EDEN_AI_ERR_INFERENCE_FAILED -1006
#define EDEN_AI_ERR_INVALID_REQUEST -1007
#define EDEN_AI_ERR_DAEMON_UNAVAILABLE -1008

static inline const char *eden_ai_error_name(int code) {
    switch (code) {
    case EDEN_AI_OK:
        return "EDEN_AI_OK";
    case EDEN_AI_ERR_NOT_ENABLED:
        return "EDEN_AI_ERR_NOT_ENABLED";
    case EDEN_AI_ERR_INSUFFICIENT_MEMORY:
        return "EDEN_AI_ERR_INSUFFICIENT_MEMORY";
    case EDEN_AI_ERR_MODEL_NOT_FOUND:
        return "EDEN_AI_ERR_MODEL_NOT_FOUND";
    case EDEN_AI_ERR_MODEL_LOAD_FAILED:
        return "EDEN_AI_ERR_MODEL_LOAD_FAILED";
    case EDEN_AI_ERR_GRAMMAR_INVALID:
        return "EDEN_AI_ERR_GRAMMAR_INVALID";
    case EDEN_AI_ERR_INFERENCE_FAILED:
        return "EDEN_AI_ERR_INFERENCE_FAILED";
    case EDEN_AI_ERR_INVALID_REQUEST:
        return "EDEN_AI_ERR_INVALID_REQUEST";
    case EDEN_AI_ERR_DAEMON_UNAVAILABLE:
        return "EDEN_AI_ERR_DAEMON_UNAVAILABLE";
    default:
        return "EDEN_AI_ERR_UNKNOWN";
    }
}

typedef struct {
    bool enabled;
    bool http_enabled;
    int http_port;
    int idle_timeout_sec;
    char default_model[256];
} eden_ai_prefs_t;

static inline void eden_ai_prefs_init_defaults(eden_ai_prefs_t *p) {
    memset(p, 0, sizeof(*p));
    /* STRICTLY OPT-IN BY DEFAULT */
    p->enabled = false;
    p->http_enabled = false;
    p->http_port = EDEN_AI_DEFAULT_HTTP_PORT;
    p->idle_timeout_sec = EDEN_AI_DEFAULT_IDLE_TIMEOUT;
    p->default_model[0] = '\0';
}

static inline bool eden_ai_prefs_parse_xml(const char *xml, eden_ai_prefs_t *p) {
    if (!xml || !p)
        return false;

    const char *k;
    if ((k = strstr(xml, "<key>Enabled</key>")) != NULL) {
        const char *t = strstr(k, "<true/>");
        const char *f = strstr(k, "<false/>");
        const char *nextk = strstr(k + 18, "<key>");
        if (t && (!nextk || t < nextk) && (!f || t < f))
            p->enabled = true;
        else if (f && (!nextk || f < nextk))
            p->enabled = false;
    }
    if ((k = strstr(xml, "<key>HTTPEnabled</key>")) != NULL) {
        const char *t = strstr(k, "<true/>");
        const char *f = strstr(k, "<false/>");
        const char *nextk = strstr(k + 22, "<key>");
        if (t && (!nextk || t < nextk) && (!f || t < f))
            p->http_enabled = true;
        else if (f && (!nextk || f < nextk))
            p->http_enabled = false;
    }
    if ((k = strstr(xml, "<key>HTTPPort</key>")) != NULL) {
        const char *s = strstr(k, "<integer>");
        if (s) {
            int port = atoi(s + 9);
            if (port > 0 && port < 65536)
                p->http_port = port;
        }
    }
    if ((k = strstr(xml, "<key>IdleTimeoutSec</key>")) != NULL) {
        const char *s = strstr(k, "<integer>");
        if (s) {
            int sec = atoi(s + 9);
            if (sec > 0 && sec <= 86400)
                p->idle_timeout_sec = sec;
        }
    }
    if ((k = strstr(xml, "<key>DefaultModel</key>")) != NULL) {
        const char *s = strstr(k, "<string>");
        const char *e = s ? strstr(s + 8, "</string>") : NULL;
        if (s && e && e > s + 8) {
            size_t n = (size_t)(e - (s + 8));
            if (n >= sizeof(p->default_model))
                n = sizeof(p->default_model) - 1;
            memcpy(p->default_model, s + 8, n);
            p->default_model[n] = '\0';
        }
    }
    return true;
}

static inline bool eden_ai_prefs_load_file(const char *path, eden_ai_prefs_t *p) {
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return false;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 65536) {
        fclose(fp);
        return false;
    }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return false;
    }
    size_t nr = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[nr] = '\0';
    bool ok = eden_ai_prefs_parse_xml(buf, p);
    free(buf);
    return ok;
}

static inline void eden_ai_prefs_load(eden_ai_prefs_t *p) {
    eden_ai_prefs_init_defaults(p);
    /* System preferences first */
    eden_ai_prefs_load_file(EDEN_AI_PREFS_SYSTEM_PATH, p);
    /* Per-user override if HOME is set and non-root or present */
    const char *home = getenv("HOME");
    if (home && *home) {
        char upath[1024];
        snprintf(upath, sizeof(upath), "%s/Library/Preferences/org.edenos.ai.plist", home);
        eden_ai_prefs_load_file(upath, p);
    }
    /* Environment override for deterministic idle timeout testing */
    const char *env_idle = getenv("EDEN_MODELD_IDLE_TIMEOUT_SEC");
    if (env_idle && *env_idle) {
        int sec = atoi(env_idle);
        if (sec > 0 && sec <= 86400)
            p->idle_timeout_sec = sec;
    }
}

static inline bool eden_ai_prefs_save_file(const char *path, const eden_ai_prefs_t *p) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", path, (int)getpid());
    FILE *fp = fopen(tmp, "wb");
    if (!fp)
        return false;
    fprintf(fp,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
            "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            "<plist version=\"1.0\">\n"
            "<dict>\n"
            "\t<key>Enabled</key>\n"
            "\t<%s/>\n"
            "\t<key>HTTPEnabled</key>\n"
            "\t<%s/>\n"
            "\t<key>HTTPPort</key>\n"
            "\t<integer>%d</integer>\n"
            "\t<key>IdleTimeoutSec</key>\n"
            "\t<integer>%d</integer>\n"
            "\t<key>DefaultModel</key>\n"
            "\t<string>%s</string>\n"
            "</dict>\n"
            "</plist>\n",
            p->enabled ? "true" : "false", p->http_enabled ? "true" : "false",
            p->http_port > 0 ? p->http_port : EDEN_AI_DEFAULT_HTTP_PORT,
            p->idle_timeout_sec > 0 ? p->idle_timeout_sec : EDEN_AI_DEFAULT_IDLE_TIMEOUT,
            p->default_model);
    fclose(fp);
    chmod(tmp, 0644);
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static inline bool eden_ai_prefs_save(const eden_ai_prefs_t *p) {
    mkdir("/Library", 0755);
    mkdir("/Library/Preferences", 0755);
    if (eden_ai_prefs_save_file(EDEN_AI_PREFS_SYSTEM_PATH, p)) {
        return true;
    }
    if (geteuid() != 0) {
        const char *home = getenv("HOME");
        if (home && *home) {
            char d1[1024], d2[1024], upath[1024];
            snprintf(d1, sizeof(d1), "%s/Library", home);
            snprintf(d2, sizeof(d2), "%s/Library/Preferences", home);
            snprintf(upath, sizeof(upath), "%s/Library/Preferences/org.edenos.ai.plist", home);
            mkdir(d1, 0700);
            mkdir(d2, 0700);
            return eden_ai_prefs_save_file(upath, p);
        }
    }
    return false;
}

#endif /* EDEN_MODELD_PROTO_H */
