/* SPDX-License-Identifier: MPL-2.0 */
/*
 * edenboot_common.c -- Architecture-neutral UEFI 2.10 core for EdenBoot.
 *
 * Freestanding C (no libc dependencies): compiles directly into BOOTX64.EFI,
 * BOOTAA64.EFI, and host unit tests (-DEDENBOOT_HOST_TEST).
 */
#include "edenboot_common.h"

static void eb_zero(void *p, eb_usize n) {
    eb_u8 *b = (eb_u8 *)p;
    for (eb_usize i = 0; i < n; i++) b[i] = 0;
}

static eb_usize eb_strlen(const char *s) {
    eb_usize n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static int eb_streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void eb_strlcpy(char *dst, const char *src, eb_usize cap) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    eb_usize i = 0;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int eb_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int eb_is_valid_slot(const char *s) {
    return s && ((s[0] == 'A' || s[0] == 'B') && s[1] == '\0');
}

static char eb_normalize_slot_char(const char *s, char fallback) {
    if (!s) return fallback;
    if (s[0] == 'A' || s[0] == 'a') return 'A';
    if (s[0] == 'B' || s[0] == 'b') return 'B';
    return fallback;
}

static void eb_set_slot_str(char dst[4], char slot) {
    if (slot == 'A' || slot == 'B') {
        dst[0] = slot;
        dst[1] = '\0';
    } else {
        dst[0] = '\0';
    }
    dst[2] = '\0';
    dst[3] = '\0';
}

void edenboot_state_init(edenboot_state_t *st) {
    if (!st) return;
    eb_zero(st, sizeof(*st));
    st->active_slot[0] = 'A';
    st->active_slot[1] = '\0';
    st->pending_slot[0] = '\0';
    st->tries_remaining = 0;
    st->boot_menu_once = 0;
    st->last_failed_slot[0] = '\0';
    st->loaded_from_plist = 0;
}

/* ---------------------------------------------------------------------- */
/* Minimal XML plist parser (Apple plist-1.0 <dict> flat key/value pairs) */
/* ---------------------------------------------------------------------- */

static eb_usize eb_skip_ws(const char *buf, eb_usize len, eb_usize pos) {
    while (pos < len && eb_is_space(buf[pos])) pos++;
    return pos;
}

static int eb_match_lit(const char *buf, eb_usize len, eb_usize pos, const char *lit) {
    eb_usize i = 0;
    while (lit[i]) {
        if (pos + i >= len || buf[pos + i] != lit[i]) return 0;
        i++;
    }
    return 1;
}

/* Find substring `needle` starting at `pos`. Returns offset or `len` if not found. */
static eb_usize eb_find_lit(const char *buf, eb_usize len, eb_usize pos, const char *needle) {
    eb_usize nlen = eb_strlen(needle);
    if (nlen == 0 || pos + nlen > len) return len;
    for (eb_usize i = pos; i + nlen <= len; i++) {
        if (eb_match_lit(buf, len, i, needle)) return i;
    }
    return len;
}

/* Decode minimal XML entities (&amp; &lt; &gt; &quot; &apos;) into dst. */
static void eb_copy_xml_text(const char *src, eb_usize slen, char *dst, eb_usize cap) {
    if (!dst || cap == 0) return;
    eb_usize di = 0;
    eb_usize si = 0;
    while (si < slen && di + 1 < cap) {
        if (src[si] == '&') {
            if (si + 5 <= slen && eb_match_lit(src, slen, si, "&amp;")) {
                dst[di++] = '&'; si += 5; continue;
            }
            if (si + 4 <= slen && eb_match_lit(src, slen, si, "&lt;")) {
                dst[di++] = '<'; si += 4; continue;
            }
            if (si + 4 <= slen && eb_match_lit(src, slen, si, "&gt;")) {
                dst[di++] = '>'; si += 4; continue;
            }
            if (si + 6 <= slen && eb_match_lit(src, slen, si, "&quot;")) {
                dst[di++] = '"'; si += 6; continue;
            }
            if (si + 6 <= slen && eb_match_lit(src, slen, si, "&apos;")) {
                dst[di++] = '\''; si += 6; continue;
            }
        }
        dst[di++] = src[si++];
    }
    dst[di] = '\0';
}

static int eb_parse_int(const char *s) {
    int neg = 0;
    int val = 0;
    while (*s && eb_is_space(*s)) s++;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return neg ? -val : val;
}

int edenboot_plist_parse(const char *buf, eb_usize len, edenboot_state_t *st) {
    if (!buf || len == 0 || !st) return 0;
    edenboot_state_init(st);

    eb_usize dict_start = eb_find_lit(buf, len, 0, "<dict>");
    if (dict_start >= len) return 0;
    eb_usize pos = dict_start + 6;
    eb_usize dict_end = eb_find_lit(buf, len, pos, "</dict>");
    if (dict_end >= len) dict_end = len;

    int parsed_any = 0;

    while (pos < dict_end) {
        eb_usize kstart = eb_find_lit(buf, dict_end, pos, "<key>");
        if (kstart >= dict_end) break;
        kstart += 5;
        eb_usize kend = eb_find_lit(buf, dict_end, kstart, "</key>");
        if (kend >= dict_end) break;

        char key[64];
        eb_copy_xml_text(buf + kstart, kend - kstart, key, sizeof(key));
        pos = eb_skip_ws(buf, dict_end, kend + 6);
        if (pos >= dict_end) break;

        char val_str[EDENBOOT_ARGS_MAX];
        val_str[0] = '\0';
        int val_is_bool = 0;
        int val_bool = 0;
        int val_is_int = 0;

        if (eb_match_lit(buf, dict_end, pos, "<string/>")) {
            pos += 9;
        } else if (eb_match_lit(buf, dict_end, pos, "<string>")) {
            eb_usize vstart = pos + 8;
            eb_usize vend = eb_find_lit(buf, dict_end, vstart, "</string>");
            if (vend >= dict_end) break;
            eb_copy_xml_text(buf + vstart, vend - vstart, val_str, sizeof(val_str));
            pos = vend + 9;
        } else if (eb_match_lit(buf, dict_end, pos, "<integer>")) {
            eb_usize vstart = pos + 9;
            eb_usize vend = eb_find_lit(buf, dict_end, vstart, "</integer>");
            if (vend >= dict_end) break;
            eb_copy_xml_text(buf + vstart, vend - vstart, val_str, sizeof(val_str));
            val_is_int = 1;
            pos = vend + 10;
        } else if (eb_match_lit(buf, dict_end, pos, "<true/>")) {
            val_is_bool = 1;
            val_bool = 1;
            pos += 7;
        } else if (eb_match_lit(buf, dict_end, pos, "<false/>")) {
            val_is_bool = 1;
            val_bool = 0;
            pos += 8;
        } else {
            /* Skip unknown tag */
            eb_usize gt = eb_find_lit(buf, dict_end, pos, ">");
            if (gt >= dict_end) break;
            pos = gt + 1;
            continue;
        }

        parsed_any = 1;

        if (eb_streq(key, "ActiveSlot")) {
            char c = eb_normalize_slot_char(val_str, 'A');
            eb_set_slot_str(st->active_slot, c);
        } else if (eb_streq(key, "PendingSlot")) {
            if (val_str[0] == '\0') {
                st->pending_slot[0] = '\0';
            } else {
                char c = eb_normalize_slot_char(val_str, 0);
                eb_set_slot_str(st->pending_slot, c);
            }
        } else if (eb_streq(key, "TriesRemaining")) {
            int t = val_is_int ? eb_parse_int(val_str) : eb_parse_int(val_str);
            if (t < 0) t = 0;
            if (t > 16) t = 16;
            st->tries_remaining = t;
        } else if (eb_streq(key, "SlotAUUID")) {
            eb_strlcpy(st->slot_a_uuid, val_str, sizeof(st->slot_a_uuid));
        } else if (eb_streq(key, "SlotBUUID")) {
            eb_strlcpy(st->slot_b_uuid, val_str, sizeof(st->slot_b_uuid));
        } else if (eb_streq(key, "DataUUID")) {
            eb_strlcpy(st->data_uuid, val_str, sizeof(st->data_uuid));
        } else if (eb_streq(key, "DefaultBootArgs")) {
            eb_strlcpy(st->default_boot_args, val_str, sizeof(st->default_boot_args));
        } else if (eb_streq(key, "BootMenuOnce")) {
            st->boot_menu_once = val_is_bool ? val_bool : (eb_parse_int(val_str) != 0);
        } else if (eb_streq(key, "LastFailedSlot")) {
            if (val_str[0] == '\0') {
                st->last_failed_slot[0] = '\0';
            } else {
                char c = eb_normalize_slot_char(val_str, 0);
                eb_set_slot_str(st->last_failed_slot, c);
            }
        }
    }

    if (!eb_is_valid_slot(st->active_slot)) {
        eb_set_slot_str(st->active_slot, 'A');
    }
    st->loaded_from_plist = parsed_any ? 1 : 0;
    return parsed_any;
}

/* ---------------------------------------------------------------------- */
/* XML plist serializer                                                   */
/* ---------------------------------------------------------------------- */

typedef struct {
    char *buf;
    eb_usize cap;
    eb_usize len;
    int overflow;
} eb_writer_t;

static void eb_w_puts(eb_writer_t *w, const char *s) {
    if (!s || w->overflow) return;
    while (*s) {
        if (w->len + 1 >= w->cap) {
            w->overflow = 1;
            return;
        }
        w->buf[w->len++] = *s++;
    }
    w->buf[w->len] = '\0';
}

static void eb_w_xml(eb_writer_t *w, const char *s) {
    if (!s || w->overflow) return;
    while (*s) {
        char c = *s++;
        if (c == '&') eb_w_puts(w, "&amp;");
        else if (c == '<') eb_w_puts(w, "&lt;");
        else if (c == '>') eb_w_puts(w, "&gt;");
        else {
            if (w->len + 1 >= w->cap) {
                w->overflow = 1;
                return;
            }
            w->buf[w->len++] = c;
            w->buf[w->len] = '\0';
        }
    }
}

static void eb_w_int(eb_writer_t *w, int v) {
    char tmp[16];
    int i = 0;
    if (v < 0) {
        eb_w_puts(w, "-");
        v = -v;
    }
    if (v == 0) {
        eb_w_puts(w, "0");
        return;
    }
    while (v > 0 && i < 15) {
        tmp[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i > 0) {
        char c[2];
        c[0] = tmp[--i];
        c[1] = '\0';
        eb_w_puts(w, c);
    }
}

eb_usize edenboot_plist_serialize(const edenboot_state_t *st, char *buf, eb_usize cap) {
    if (!st || !buf || cap < 64) return 0;
    eb_writer_t w;
    w.buf = buf;
    w.cap = cap;
    w.len = 0;
    w.overflow = 0;
    buf[0] = '\0';

    const char *active = eb_is_valid_slot(st->active_slot) ? st->active_slot : "A";
    const char *pending = eb_is_valid_slot(st->pending_slot) ? st->pending_slot : "";
    const char *last_fail = eb_is_valid_slot(st->last_failed_slot) ? st->last_failed_slot : "";

    eb_w_puts(&w, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    eb_w_puts(&w, "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                  "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n");
    eb_w_puts(&w, "<plist version=\"1.0\">\n<dict>\n");

    eb_w_puts(&w, "\t<key>ActiveSlot</key>\n\t<string>");
    eb_w_xml(&w, active);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>PendingSlot</key>\n\t<string>");
    eb_w_xml(&w, pending);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>TriesRemaining</key>\n\t<integer>");
    eb_w_int(&w, st->tries_remaining < 0 ? 0 : st->tries_remaining);
    eb_w_puts(&w, "</integer>\n");

    eb_w_puts(&w, "\t<key>SlotAUUID</key>\n\t<string>");
    eb_w_xml(&w, st->slot_a_uuid);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>SlotBUUID</key>\n\t<string>");
    eb_w_xml(&w, st->slot_b_uuid);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>DataUUID</key>\n\t<string>");
    eb_w_xml(&w, st->data_uuid);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>DefaultBootArgs</key>\n\t<string>");
    eb_w_xml(&w, st->default_boot_args);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "\t<key>BootMenuOnce</key>\n\t");
    eb_w_puts(&w, st->boot_menu_once ? "<true/>\n" : "<false/>\n");

    eb_w_puts(&w, "\t<key>LastFailedSlot</key>\n\t<string>");
    eb_w_xml(&w, last_fail);
    eb_w_puts(&w, "</string>\n");

    eb_w_puts(&w, "</dict>\n</plist>\n");

    if (w.overflow) return 0;
    return w.len;
}

/* ---------------------------------------------------------------------- */
/* Boot-args token helpers                                                */
/* ---------------------------------------------------------------------- */

void edenboot_append_args(char *dst, eb_usize cap, const char *extra) {
    if (!dst || cap == 0 || !extra || extra[0] == '\0') return;
    eb_usize cur = eb_strlen(dst);
    while (*extra && eb_is_space(*extra)) extra++;
    if (*extra == '\0') return;

    if (cur > 0 && cur + 1 < cap && !eb_is_space(dst[cur - 1])) {
        dst[cur++] = ' ';
        dst[cur] = '\0';
    }
    while (*extra && cur + 1 < cap) {
        dst[cur++] = *extra++;
    }
    dst[cur] = '\0';
}

int edenboot_args_has_token(const char *args, const char *tok) {
    if (!args || !tok || !tok[0]) return 0;
    eb_usize tlen = eb_strlen(tok);
    const char *p = args;
    while (*p) {
        while (*p && eb_is_space(*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && !eb_is_space(*p)) p++;
        eb_usize slen = (eb_usize)(p - start);
        if (slen == tlen) {
            int eq = 1;
            for (eb_usize i = 0; i < tlen; i++) {
                if (start[i] != tok[i]) { eq = 0; break; }
            }
            if (eq) return 1;
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Panic-safe A/B slot state machine                                      */
/* ---------------------------------------------------------------------- */

static void eb_build_decision_for_slot(const edenboot_state_t *st, char slot,
                                       int is_pending, char rollback_from,
                                       int single_user, int dirty,
                                       edenboot_decision_t *out) {
    eb_zero(out, sizeof(*out));
    out->use_slot_path = 1;
    out->selected_slot = (slot == 'B') ? 'B' : 'A';
    out->is_pending = is_pending ? 1 : 0;
    out->rollback_from = rollback_from;
    out->dirty = dirty ? 1 : 0;
    out->single_user = single_user ? 1 : 0;

    if (out->selected_slot == 'B') {
        eb_strlcpy(out->kernel_path_ascii, "\\EFI\\EDEN\\slot-B\\kernelcache",
                   sizeof(out->kernel_path_ascii));
    } else {
        eb_strlcpy(out->kernel_path_ascii, "\\EFI\\EDEN\\slot-A\\kernelcache",
                   sizeof(out->kernel_path_ascii));
    }

    if (st->default_boot_args[0]) {
        edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args),
                             st->default_boot_args);
    }

    const char *slot_uuid = (out->selected_slot == 'B') ? st->slot_b_uuid : st->slot_a_uuid;
    if (slot_uuid[0]) {
        char tok[96];
        eb_strlcpy(tok, "root-uuid=", sizeof(tok));
        eb_usize base = eb_strlen(tok);
        eb_strlcpy(tok + base, slot_uuid, sizeof(tok) - base);
        edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args), tok);
    }

    char slot_tok[16];
    eb_strlcpy(slot_tok, "eden_slot=", sizeof(slot_tok));
    slot_tok[10] = out->selected_slot;
    slot_tok[11] = '\0';
    edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args), slot_tok);

    if (out->is_pending) {
        edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args),
                             "eden_pending=1");
    }
    if (out->rollback_from == 'A' || out->rollback_from == 'B') {
        char rb_tok[24];
        eb_strlcpy(rb_tok, "eden_rollback_from=", sizeof(rb_tok));
        rb_tok[19] = out->rollback_from;
        rb_tok[20] = '\0';
        edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args), rb_tok);
    }
    if (out->single_user) {
        edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args), "-s");
    }
}

void edenboot_resolve_boot(edenboot_state_t *st, edenboot_decision_t *out) {
    if (!st || !out) return;
    eb_zero(out, sizeof(*out));

    if (!st->loaded_from_plist) {
        /* Legacy single-slot compatibility mode (no EdenBoot.plist present). */
        out->use_slot_path = 0;
        return;
    }

    int dirty = 0;
    if (st->boot_menu_once) {
        st->boot_menu_once = 0;
        dirty = 1;
    }

    char active = eb_normalize_slot_char(st->active_slot, 'A');
    eb_set_slot_str(st->active_slot, active);

    if (eb_is_valid_slot(st->pending_slot)) {
        char pending = st->pending_slot[0];
        if (st->tries_remaining > 0) {
            st->tries_remaining--;
            dirty = 1;
            eb_build_decision_for_slot(st, pending, 1, 0, 0, dirty, out);
            return;
        }
        /* TriesRemaining == 0 with PendingSlot still set: previous pending boot
         * crashed or panicked before mark-healthy! Roll back to ActiveSlot. */
        eb_set_slot_str(st->last_failed_slot, pending);
        st->pending_slot[0] = '\0';
        st->tries_remaining = 0;
        dirty = 1;
        eb_build_decision_for_slot(st, active, 0, pending, 0, dirty, out);
        return;
    }

    eb_build_decision_for_slot(st, active, 0, 0, 0, dirty, out);
}

int edenboot_rollback_on_load_failure(edenboot_state_t *st, edenboot_decision_t *out) {
    if (!st || !out || !st->loaded_from_plist) return 0;

    char failed = 0;
    if (out->is_pending && (out->selected_slot == 'A' || out->selected_slot == 'B')) {
        failed = out->selected_slot;
    } else if (eb_is_valid_slot(st->pending_slot)) {
        failed = st->pending_slot[0];
    } else {
        return 0;
    }

    char active = eb_normalize_slot_char(st->active_slot, 'A');
    if (active == failed) {
        active = (failed == 'A') ? 'B' : 'A';
        eb_set_slot_str(st->active_slot, active);
    }

    eb_set_slot_str(st->last_failed_slot, failed);
    st->pending_slot[0] = '\0';
    st->tries_remaining = 0;
    eb_build_decision_for_slot(st, active, 0, failed, 0, 1, out);
    return 1;
}

void edenboot_apply_picker_choice(const edenboot_state_t *st, char slot, int single_user,
                                  edenboot_decision_t *out) {
    if (!st || !out) return;
    if (!st->loaded_from_plist) {
        out->use_slot_path = 0;
        out->single_user = single_user ? 1 : 0;
        if (single_user) {
            edenboot_append_args(out->extra_boot_args, sizeof(out->extra_boot_args), "-s");
        }
        return;
    }
    char chosen = (slot == 'B') ? 'B' : 'A';
    eb_build_decision_for_slot(st, chosen, 0, 0, single_user, out->dirty, out);
}

/* ---------------------------------------------------------------------- */
/* EDID 1.x preferred timing & GOP mode scoring                           */
/* ---------------------------------------------------------------------- */

int edenboot_parse_edid_preferred(const eb_u8 *edid, eb_usize len,
                                  eb_u32 *pref_w, eb_u32 *pref_h) {
    if (pref_w) *pref_w = 0;
    if (pref_h) *pref_h = 0;
    if (!edid || len < 128) return 0;

    /* Standard 8-byte EDID header: 00 FF FF FF FF FF FF 00 */
    if (edid[0] != 0x00 || edid[1] != 0xFF || edid[2] != 0xFF || edid[3] != 0xFF ||
        edid[4] != 0xFF || edid[5] != 0xFF || edid[6] != 0xFF || edid[7] != 0x00) {
        return 0;
    }

    /* Checksum over bytes 0..127 must be 0 mod 256 */
    eb_u8 sum = 0;
    for (eb_usize i = 0; i < 128; i++) sum = (eb_u8)(sum + edid[i]);
    if (sum != 0) return 0;

    /* Detailed Timing Descriptor #1 starts at offset 54 */
    const eb_u8 *dtd = edid + 54;
    eb_u16 pixel_clock = (eb_u16)((eb_u16)dtd[0] | ((eb_u16)dtd[1] << 8));
    if (pixel_clock == 0) return 0;

    eb_u32 h_active = (eb_u32)dtd[2] | (((eb_u32)dtd[4] & 0xF0u) << 4);
    eb_u32 v_active = (eb_u32)dtd[5] | (((eb_u32)dtd[7] & 0xF0u) << 4);
    if (h_active < 640 || v_active < 480 || h_active > 16384 || v_active > 16384) {
        return 0;
    }
    if (pref_w) *pref_w = h_active;
    if (pref_h) *pref_h = v_active;
    return 1;
}

static int eb_bitmask_is_32bpp(eb_u32 r, eb_u32 g, eb_u32 b) {
    if (r == 0 || g == 0 || b == 0) return 0;
    if ((r & g) || (r & b) || (g & b)) return 0;
    /* Standard 8-bit-per-channel masks (BGRX / RGBX / XRGB / XBGR) */
    eb_u32 u = r | g | b;
    return (u == 0x00FFFFFFu || u == 0xFFFFFF00u);
}

eb_u64 edenboot_score_gop_mode(eb_u32 w, eb_u32 h, eb_u32 pixel_format,
                               eb_u32 red_mask, eb_u32 green_mask, eb_u32 blue_mask,
                               eb_u32 pref_w, eb_u32 pref_h, int is_current) {
    if (w < 640 || h < 480 || w > 8192 || h > 8192) return 0;
    if (pixel_format == EDENBOOT_PIXEL_BLTONLY) return 0;
    if (pixel_format == EDENBOOT_PIXEL_BITMASK &&
        !eb_bitmask_is_32bpp(red_mask, green_mask, blue_mask)) {
        return 0;
    }

    eb_u64 pixels = (eb_u64)w * (eb_u64)h;
    eb_u64 score = pixels;

    /* Prefer exact EDID native resolution above all else */
    if (pref_w > 0 && pref_h > 0 && w == pref_w && h == pref_h) {
        score += 1000000000ULL;
    }
    /* Prefer standard 32-bpp BGRX/RGBX over custom BitMask */
    if (pixel_format == EDENBOOT_PIXEL_BGRX) {
        score += 100000ULL;
    } else if (pixel_format == EDENBOOT_PIXEL_RGBX) {
        score += 90000ULL;
    }
    /* Slight tie-breaker to avoid unnecessary SetMode flicker */
    if (is_current) {
        score += 1000ULL;
    }
    return score;
}

void edenboot_fill_pixel_format(edenboot_display_info_t *di, eb_u32 pixel_format,
                                eb_u32 red_mask, eb_u32 green_mask,
                                eb_u32 blue_mask, eb_u32 reserved_mask) {
    if (!di) return;
    di->pixel_format = pixel_format;
    di->bpp = 32u;
    if (pixel_format == EDENBOOT_PIXEL_BGRX) {
        eb_strlcpy(di->pixel_format_name, "BGRX", sizeof(di->pixel_format_name));
        di->red_mask = 0x00FF0000u;
        di->green_mask = 0x0000FF00u;
        di->blue_mask = 0x000000FFu;
        di->reserved_mask = 0xFF000000u;
    } else if (pixel_format == EDENBOOT_PIXEL_RGBX) {
        eb_strlcpy(di->pixel_format_name, "RGBX", sizeof(di->pixel_format_name));
        di->red_mask = 0x000000FFu;
        di->green_mask = 0x0000FF00u;
        di->blue_mask = 0x00FF0000u;
        di->reserved_mask = 0xFF000000u;
    } else if (pixel_format == EDENBOOT_PIXEL_BITMASK) {
        eb_strlcpy(di->pixel_format_name, "BitMask", sizeof(di->pixel_format_name));
        di->red_mask = red_mask;
        di->green_mask = green_mask;
        di->blue_mask = blue_mask;
        di->reserved_mask = reserved_mask;
    } else {
        eb_strlcpy(di->pixel_format_name, "BltOnly", sizeof(di->pixel_format_name));
        di->red_mask = 0;
        di->green_mask = 0;
        di->blue_mask = 0;
        di->reserved_mask = 0;
    }
}
