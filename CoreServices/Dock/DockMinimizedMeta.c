/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockMinimizedMeta.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static void dock_copy_bounded(char *dst, size_t dst_sz, const char *src, size_t len) {
    if (!dst || dst_sz == 0u)
        return;
    if (!src || len == 0u) {
        dst[0] = '\0';
        return;
    }
    if (len >= dst_sz)
        len = dst_sz - 1u;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void dock_trim_span(const char *s, const char **out_start, size_t *out_len) {
    *out_start = "";
    *out_len = 0u;
    if (!s)
        return;
    const char *p = s;
    while (*p && isspace((unsigned char)*p))
        p++;
    size_t len = strlen(p);
    while (len > 0u && isspace((unsigned char)p[len - 1u]))
        len--;
    *out_start = p;
    *out_len = len;
}

static bool dock_contains_case_insensitive(const char *hay, size_t hay_len, const char *needle,
                                           size_t needle_len) {
    if (!hay || !needle || needle_len == 0u || needle_len > hay_len)
        return false;
    for (size_t i = 0u; i + needle_len <= hay_len; i++) {
        size_t j = 0u;
        while (j < needle_len &&
               tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == needle_len)
            return true;
    }
    return false;
}

static bool dock_is_safe_bundle_stem(const char *s, size_t len) {
    if (!s || len == 0u || len > 120u)
        return false;
    if (s[0] == '.')
        return false;
    for (size_t i = 0u; i < len; i++) {
        if (s[i] == '/' || s[i] == '\0')
            return false;
    }
    return true;
}

bool dock_extract_app_bundle_from_exec_path(const char *exec_path, char *out_bundle,
                                            size_t out_bundle_sz, char *out_app_name,
                                            size_t out_app_sz) {
    if (out_bundle && out_bundle_sz > 0u)
        out_bundle[0] = '\0';
    if (out_app_name && out_app_sz > 0u)
        out_app_name[0] = '\0';
    if (!exec_path || !exec_path[0])
        return false;

    const char *dot_app = strstr(exec_path, ".app/Contents/");
    if (!dot_app)
        dot_app = strstr(exec_path, ".app/");
    if (!dot_app) {
        size_t total = strlen(exec_path);
        if (total > 4u && strcmp(exec_path + total - 4u, ".app") == 0)
            dot_app = exec_path + total - 4u;
    }
    if (!dot_app || dot_app == exec_path)
        return false;

    size_t bundle_len = (size_t)(dot_app - exec_path) + 4u;
    const char *stem_start = dot_app;
    while (stem_start > exec_path && stem_start[-1] != '/')
        stem_start--;
    size_t stem_len = (size_t)(dot_app - stem_start);
    if (stem_len == 0u)
        return false;

    if (out_bundle && out_bundle_sz > 0u)
        dock_copy_bounded(out_bundle, out_bundle_sz, exec_path, bundle_len);
    if (out_app_name && out_app_sz > 0u)
        dock_copy_bounded(out_app_name, out_app_sz, stem_start, stem_len);
    return true;
}

void dock_format_minimized_label(const char *win_title, const char *app_name, char *out_label,
                                 size_t out_sz) {
    if (!out_label || out_sz == 0u)
        return;

    const char *t_start = NULL;
    size_t t_len = 0u;
    const char *a_start = NULL;
    size_t a_len = 0u;
    dock_trim_span(win_title, &t_start, &t_len);
    dock_trim_span(app_name, &a_start, &a_len);

    if (t_len > 0u && a_len > 0u) {
        if (dock_contains_case_insensitive(t_start, t_len, a_start, a_len)) {
            dock_copy_bounded(out_label, out_sz, t_start, t_len);
        } else {
            /* UTF-8 em-dash: " — " */
            snprintf(out_label, out_sz, "%.*s \xe2\x80\x94 %.*s", (int)t_len, t_start, (int)a_len,
                     a_start);
        }
        return;
    }
    if (t_len > 0u) {
        dock_copy_bounded(out_label, out_sz, t_start, t_len);
        return;
    }
    if (a_len > 0u) {
        dock_copy_bounded(out_label, out_sz, a_start, a_len);
        return;
    }
    dock_copy_bounded(out_label, out_sz, "Window", 6u);
}

static bool dock_try_bundle_dirs(const char *stem, size_t stem_len,
                                 dock_file_exists_fn file_exists_fn, void *ctx, char *out_bundle,
                                 size_t out_bundle_sz, char *out_app_name, size_t out_app_sz) {
    static const char *const kSearchDirs[] = {
        "/Applications",           "/System/Applications", "/System/Library/CoreServices",
        "/usr/local/Applications", "/usr/local/share",
    };

    if (!file_exists_fn || !dock_is_safe_bundle_stem(stem, stem_len))
        return false;

    for (size_t i = 0u; i < sizeof(kSearchDirs) / sizeof(kSearchDirs[0]); i++) {
        char cand[512];
        int n = snprintf(cand, sizeof(cand), "%s/%.*s.app", kSearchDirs[i], (int)stem_len, stem);
        if (n <= 0 || (size_t)n >= sizeof(cand))
            continue;
        if (file_exists_fn(cand, ctx)) {
            if (out_bundle && out_bundle_sz > 0u)
                dock_copy_bounded(out_bundle, out_bundle_sz, cand, (size_t)n);
            if (out_app_name && out_app_sz > 0u && out_app_name[0] == '\0')
                dock_copy_bounded(out_app_name, out_app_sz, stem, stem_len);
            return true;
        }
    }
    return false;
}

bool dock_resolve_minimized_bundle_path(pid_t owner_pid, const char *app_name,
                                        const char *win_title, dock_pidpath_fn pidpath_fn,
                                        dock_file_exists_fn file_exists_fn, void *ctx,
                                        char *out_bundle, size_t out_bundle_sz, char *out_app_name,
                                        size_t out_app_sz) {
    if (out_bundle && out_bundle_sz > 0u)
        out_bundle[0] = '\0';
    if (out_app_name && out_app_sz > 0u)
        out_app_name[0] = '\0';

    const char *a_start = NULL;
    size_t a_len = 0u;
    const char *t_start = NULL;
    size_t t_len = 0u;
    dock_trim_span(app_name, &a_start, &a_len);
    dock_trim_span(win_title, &t_start, &t_len);

    if (a_len > 0u && out_app_name && out_app_sz > 0u)
        dock_copy_bounded(out_app_name, out_app_sz, a_start, a_len);

    /* 1. Resolve directly from owning PID executable path (.app bundle). */
    if (owner_pid > 0 && pidpath_fn != NULL) {
        char exec_buf[1024];
        exec_buf[0] = '\0';
        if (pidpath_fn(owner_pid, exec_buf, sizeof(exec_buf), ctx) > 0 && exec_buf[0] != '\0') {
            char extracted_bundle[512];
            char extracted_app[128];
            if (dock_extract_app_bundle_from_exec_path(exec_buf, extracted_bundle,
                                                       sizeof(extracted_bundle), extracted_app,
                                                       sizeof(extracted_app))) {
                if (!file_exists_fn || file_exists_fn(extracted_bundle, ctx)) {
                    if (out_bundle && out_bundle_sz > 0u)
                        dock_copy_bounded(out_bundle, out_bundle_sz, extracted_bundle,
                                          strlen(extracted_bundle));
                    if (out_app_name && out_app_sz > 0u && extracted_app[0] != '\0')
                        dock_copy_bounded(out_app_name, out_app_sz, extracted_app,
                                          strlen(extracted_app));
                    return true;
                }
            }
        }
    }

    /* 2. Search standard bundle directories by app_name, then by win_title. */
    if (a_len > 0u && dock_try_bundle_dirs(a_start, a_len, file_exists_fn, ctx, out_bundle,
                                           out_bundle_sz, out_app_name, out_app_sz)) {
        return true;
    }

    if (t_len > 0u &&
        (a_len != t_len || !dock_contains_case_insensitive(t_start, t_len, a_start, a_len))) {
        if (dock_try_bundle_dirs(t_start, t_len, file_exists_fn, ctx, out_bundle, out_bundle_sz,
                                 out_app_name, out_app_sz)) {
            return true;
        }
    }

    return false;
}
