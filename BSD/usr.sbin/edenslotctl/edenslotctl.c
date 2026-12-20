/* SPDX-License-Identifier: MPL-2.0 */
/*
 * edenslotctl -- Userspace A/B boot slot control CLI for EdenOS.
 *
 * Manages <ESP>/EFI/EDEN/EdenBoot.plist with atomic write + fsync + rename
 * and inspects runtime boot-args (kern.bootargs) via sysctlbyname.
 *
 * Usage:
 *   edenslotctl status [--json] [--esp DIR]
 *   edenslotctl set-pending <A|B> [--tries N] [--esp DIR]
 *   edenslotctl mark-healthy [--esp DIR]
 *   edenslotctl rollback [--esp DIR]
 *   edenslotctl boot-menu-once [--esp DIR]
 */

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

#include "edenboot_common.h"

static void usage(void)
{
    fprintf(stderr,
        "Usage:\n"
        "  edenslotctl status [--json] [--esp DIR]\n"
        "  edenslotctl set-pending <A|B> [--tries N] [--esp DIR]\n"
        "  edenslotctl mark-healthy [--esp DIR]\n"
        "  edenslotctl rollback [--esp DIR]\n"
        "  edenslotctl boot-menu-once [--esp DIR]\n");
}

static int dir_exists(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}

static const char *detect_esp_dir(const char *explicit_esp)
{
    static const char *const candidates[] = {
        "/Volumes/EFI",
        "/boot/efi",
        "/efi"
    };
    size_t i;
    char probe[PATH_MAX];

    if (explicit_esp && explicit_esp[0]) {
        return explicit_esp;
    }
    for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        snprintf(probe, sizeof(probe), "%s/EFI/EDEN/EdenBoot.plist", candidates[i]);
        if (access(probe, F_OK) == 0) {
            return candidates[i];
        }
    }
    for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        snprintf(probe, sizeof(probe), "%s/EFI", candidates[i]);
        if (dir_exists(probe)) {
            return candidates[i];
        }
    }
    return "/Volumes/EFI";
}

static int ensure_dir(const char *path)
{
    if (mkdir(path, 0755) == 0) {
        return 0;
    }
    if (errno == EEXIST && dir_exists(path)) {
        return 0;
    }
    return -1;
}

static int read_plist_file(const char *esp_dir, edenboot_state_t *st, int *found_out)
{
    char path[PATH_MAX];
    char buf[EDENBOOT_PLIST_MAX_BYTES];
    int fd;
    ssize_t n;

    edenboot_state_init(st);
    if (found_out) *found_out = 0;

    snprintf(path, sizeof(path), "%s/EFI/EDEN/EdenBoot.plist", esp_dir);
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        if (errno == ENOENT) {
            return 0;
        }
        return -1;
    }
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n < 0) {
        return -1;
    }
    buf[n] = '\0';
    if (!edenboot_plist_parse(buf, (eb_usize)n, st)) {
        return -1;
    }
    if (found_out) *found_out = 1;
    return 0;
}

static int write_plist_atomic(const char *esp_dir, const edenboot_state_t *st)
{
    char dir_efi[PATH_MAX];
    char dir_eden[PATH_MAX];
    char final_path[PATH_MAX];
    char tmp_path[PATH_MAX];
    char xml[EDENBOOT_PLIST_MAX_BYTES];
    eb_usize xml_len;
    int fd, dirfd;
    ssize_t off = 0;

    xml_len = edenboot_plist_serialize(st, xml, sizeof(xml));
    if (xml_len == 0) {
        fprintf(stderr, "edenslotctl: failed to serialize EdenBoot.plist\n");
        return -1;
    }

    if (ensure_dir(esp_dir) != 0) {
        fprintf(stderr, "edenslotctl: cannot create %s: %s\n", esp_dir, strerror(errno));
        return -1;
    }
    snprintf(dir_efi, sizeof(dir_efi), "%s/EFI", esp_dir);
    if (ensure_dir(dir_efi) != 0) {
        fprintf(stderr, "edenslotctl: cannot create %s: %s\n", dir_efi, strerror(errno));
        return -1;
    }
    snprintf(dir_eden, sizeof(dir_eden), "%s/EFI/EDEN", esp_dir);
    if (ensure_dir(dir_eden) != 0) {
        fprintf(stderr, "edenslotctl: cannot create %s: %s\n", dir_eden, strerror(errno));
        return -1;
    }

    snprintf(final_path, sizeof(final_path), "%s/EdenBoot.plist", dir_eden);
    snprintf(tmp_path, sizeof(tmp_path), "%s/.EdenBoot.plist.tmp.%ld",
             dir_eden, (long)getpid());

    fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "edenslotctl: open(%s) failed: %s\n", tmp_path, strerror(errno));
        return -1;
    }
    while ((eb_usize)off < xml_len) {
        ssize_t w = write(fd, xml + off, (size_t)(xml_len - (eb_usize)off));
        if (w < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "edenslotctl: write(%s) failed: %s\n", tmp_path, strerror(errno));
            close(fd);
            unlink(tmp_path);
            return -1;
        }
        off += w;
    }
    if (fsync(fd) != 0) {
        fprintf(stderr, "edenslotctl: fsync(%s) failed: %s\n", tmp_path, strerror(errno));
        close(fd);
        unlink(tmp_path);
        return -1;
    }
    if (close(fd) != 0) {
        fprintf(stderr, "edenslotctl: close(%s) failed: %s\n", tmp_path, strerror(errno));
        unlink(tmp_path);
        return -1;
    }
    if (rename(tmp_path, final_path) != 0) {
        fprintf(stderr, "edenslotctl: rename(%s -> %s) failed: %s\n",
                tmp_path, final_path, strerror(errno));
        unlink(tmp_path);
        return -1;
    }

    dirfd = open(dir_eden, O_RDONLY);
    if (dirfd >= 0) {
        (void)fsync(dirfd);
        close(dirfd);
    }
    return 0;
}

static void read_bootargs(char *out, size_t cap)
{
    size_t sz = cap - 1;
    out[0] = '\0';
    if (sysctlbyname("kern.bootargs", out, &sz, NULL, 0) == 0) {
        if (sz >= cap) sz = cap - 1;
        out[sz] = '\0';
    }
}

static void extract_arg_value(const char *args, const char *key, char *out, size_t cap)
{
    size_t klen = strlen(key);
    const char *p = args;

    out[0] = '\0';
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, key, klen) == 0) {
            size_t i = 0;
            p += klen;
            while (*p && *p != ' ' && *p != '\t' && i + 1 < cap) {
                out[i++] = *p++;
            }
            out[i] = '\0';
            return;
        }
        while (*p && *p != ' ' && *p != '\t') p++;
    }
}

static void print_json_escaped(const char *s)
{
    putchar('"');
    while (*s) {
        if (*s == '"' || *s == '\\') {
            putchar('\\');
            putchar(*s);
        } else if (*s == '\n') {
            fputs("\\n", stdout);
        } else if (*s == '\r') {
            fputs("\\r", stdout);
        } else if (*s == '\t') {
            fputs("\\t", stdout);
        } else {
            putchar(*s);
        }
        s++;
    }
    putchar('"');
}

static int cmd_status(const char *esp_dir, int json)
{
    edenboot_state_t st;
    int plist_found = 0;
    char bootargs[1024];
    char booted_slot[16];
    char rollback_from[16];

    if (read_plist_file(esp_dir, &st, &plist_found) != 0) {
        fprintf(stderr, "edenslotctl: failed to read %s/EFI/EDEN/EdenBoot.plist: %s\n",
                esp_dir, strerror(errno));
        return 1;
    }

    read_bootargs(bootargs, sizeof(bootargs));
    extract_arg_value(bootargs, "eden_slot=", booted_slot, sizeof(booted_slot));
    extract_arg_value(bootargs, "eden_rollback_from=", rollback_from, sizeof(rollback_from));

    if (json) {
        fputs("{\n", stdout);
        fputs("  \"esp_dir\": ", stdout); print_json_escaped(esp_dir); fputs(",\n", stdout);
        printf("  \"plist_present\": %s,\n", plist_found ? "true" : "false");
        fputs("  \"active_slot\": ", stdout); print_json_escaped(st.active_slot); fputs(",\n", stdout);
        fputs("  \"pending_slot\": ", stdout); print_json_escaped(st.pending_slot); fputs(",\n", stdout);
        printf("  \"tries_remaining\": %d,\n", st.tries_remaining);
        fputs("  \"last_failed_slot\": ", stdout); print_json_escaped(st.last_failed_slot); fputs(",\n", stdout);
        printf("  \"boot_menu_once\": %s,\n", st.boot_menu_once ? "true" : "false");
        fputs("  \"booted_slot\": ", stdout); print_json_escaped(booted_slot); fputs(",\n", stdout);
        fputs("  \"rollback_from\": ", stdout); print_json_escaped(rollback_from); fputs(",\n", stdout);
        fputs("  \"default_boot_args\": ", stdout); print_json_escaped(st.default_boot_args); fputs(",\n", stdout);
        fputs("  \"slot_a_uuid\": ", stdout); print_json_escaped(st.slot_a_uuid); fputs(",\n", stdout);
        fputs("  \"slot_b_uuid\": ", stdout); print_json_escaped(st.slot_b_uuid); fputs(",\n", stdout);
        fputs("  \"data_uuid\": ", stdout); print_json_escaped(st.data_uuid); fputs("\n", stdout);
        fputs("}\n", stdout);
    } else {
        printf("ESP:              %s (%s)\n", esp_dir,
               plist_found ? "EdenBoot.plist present" : "no EdenBoot.plist, defaults");
        printf("ActiveSlot:       %s\n", st.active_slot[0] ? st.active_slot : "A");
        printf("PendingSlot:      %s\n", st.pending_slot[0] ? st.pending_slot : "(none)");
        printf("TriesRemaining:   %d\n", st.tries_remaining);
        printf("LastFailedSlot:   %s\n", st.last_failed_slot[0] ? st.last_failed_slot : "(none)");
        printf("BootMenuOnce:     %s\n", st.boot_menu_once ? "true" : "false");
        printf("BootedSlot:       %s\n", booted_slot[0] ? booted_slot : "(legacy)");
        if (rollback_from[0]) {
            printf("RollbackFrom:     %s\n", rollback_from);
        }
    }
    return 0;
}

static int cmd_set_pending(const char *esp_dir, const char *slot_arg, int tries)
{
    edenboot_state_t st;
    int found = 0;
    char slot;

    if (!slot_arg || (slot_arg[0] != 'A' && slot_arg[0] != 'B' &&
                      slot_arg[0] != 'a' && slot_arg[0] != 'b') || slot_arg[1] != '\0') {
        fprintf(stderr, "edenslotctl: invalid slot '%s' (expected A or B)\n",
                slot_arg ? slot_arg : "");
        return 1;
    }
    slot = (slot_arg[0] == 'a') ? 'A' : ((slot_arg[0] == 'b') ? 'B' : slot_arg[0]);
    if (tries < 1) tries = 1;
    if (tries > 10) tries = 10;

    if (read_plist_file(esp_dir, &st, &found) != 0) {
        fprintf(stderr, "edenslotctl: failed to read existing plist: %s\n", strerror(errno));
        return 1;
    }
    st.pending_slot[0] = slot;
    st.pending_slot[1] = '\0';
    st.tries_remaining = tries;
    if (st.last_failed_slot[0] == slot) {
        st.last_failed_slot[0] = '\0';
    }
    if (write_plist_atomic(esp_dir, &st) != 0) {
        return 1;
    }
    printf("PendingSlot=%s TriesRemaining=%d (ActiveSlot=%s)\n",
           st.pending_slot, st.tries_remaining, st.active_slot);
    return 0;
}

static int cmd_mark_healthy(const char *esp_dir)
{
    edenboot_state_t st;
    int found = 0;

    if (read_plist_file(esp_dir, &st, &found) != 0) {
        fprintf(stderr, "edenslotctl: failed to read existing plist: %s\n", strerror(errno));
        return 1;
    }
    if (st.pending_slot[0] == 'A' || st.pending_slot[0] == 'B') {
        st.active_slot[0] = st.pending_slot[0];
        st.active_slot[1] = '\0';
        if (st.last_failed_slot[0] == st.active_slot[0]) {
            st.last_failed_slot[0] = '\0';
        }
        st.pending_slot[0] = '\0';
        st.tries_remaining = 0;
    } else {
        st.tries_remaining = 0;
    }
    if (write_plist_atomic(esp_dir, &st) != 0) {
        return 1;
    }
    printf("Healthy: ActiveSlot=%s PendingSlot=(none)\n", st.active_slot);
    return 0;
}

static int cmd_rollback(const char *esp_dir)
{
    edenboot_state_t st;
    int found = 0;

    if (read_plist_file(esp_dir, &st, &found) != 0) {
        fprintf(stderr, "edenslotctl: failed to read existing plist: %s\n", strerror(errno));
        return 1;
    }
    if (st.pending_slot[0] == 'A' || st.pending_slot[0] == 'B') {
        st.last_failed_slot[0] = st.pending_slot[0];
        st.last_failed_slot[1] = '\0';
        st.pending_slot[0] = '\0';
        st.tries_remaining = 0;
    } else {
        char prev = (st.active_slot[0] == 'B') ? 'B' : 'A';
        char next = (prev == 'A') ? 'B' : 'A';
        st.last_failed_slot[0] = prev;
        st.last_failed_slot[1] = '\0';
        st.active_slot[0] = next;
        st.active_slot[1] = '\0';
        st.pending_slot[0] = '\0';
        st.tries_remaining = 0;
    }
    if (write_plist_atomic(esp_dir, &st) != 0) {
        return 1;
    }
    printf("Rollback: ActiveSlot=%s LastFailedSlot=%s\n",
           st.active_slot, st.last_failed_slot);
    return 0;
}

static int cmd_boot_menu_once(const char *esp_dir)
{
    edenboot_state_t st;
    int found = 0;

    if (read_plist_file(esp_dir, &st, &found) != 0) {
        fprintf(stderr, "edenslotctl: failed to read existing plist: %s\n", strerror(errno));
        return 1;
    }
    st.boot_menu_once = 1;
    if (write_plist_atomic(esp_dir, &st) != 0) {
        return 1;
    }
    printf("BootMenuOnce=true\n");
    return 0;
}

int main(int argc, char **argv)
{
    const char *cmd;
    const char *esp_arg = NULL;
    const char *esp_dir;
    int json = 0;
    int tries = 3;
    const char *slot_arg = NULL;
    int i;

    if (argc < 2) {
        usage();
        return 2;
    }
    cmd = argv[1];
    if (strcmp(cmd, "-h") == 0 || strcmp(cmd, "--help") == 0) {
        usage();
        return 0;
    }

    for (i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json = 1;
        } else if (strcmp(argv[i], "--esp") == 0 && i + 1 < argc) {
            esp_arg = argv[++i];
        } else if (strcmp(argv[i], "--tries") == 0 && i + 1 < argc) {
            tries = atoi(argv[++i]);
        } else if (argv[i][0] != '-' && !slot_arg) {
            slot_arg = argv[i];
        } else {
            fprintf(stderr, "edenslotctl: unknown option '%s'\n", argv[i]);
            usage();
            return 2;
        }
    }

    esp_dir = detect_esp_dir(esp_arg);

    if (strcmp(cmd, "status") == 0) {
        return cmd_status(esp_dir, json);
    } else if (strcmp(cmd, "set-pending") == 0) {
        return cmd_set_pending(esp_dir, slot_arg, tries);
    } else if (strcmp(cmd, "mark-healthy") == 0) {
        return cmd_mark_healthy(esp_dir);
    } else if (strcmp(cmd, "rollback") == 0) {
        return cmd_rollback(esp_dir);
    } else if (strcmp(cmd, "boot-menu-once") == 0) {
        return cmd_boot_menu_once(esp_dir);
    }

    fprintf(stderr, "edenslotctl: unknown subcommand '%s'\n", cmd);
    usage();
    return 2;
}
