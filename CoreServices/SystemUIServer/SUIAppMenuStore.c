/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIAppMenuStore.c -- Per-PID published application menu tree store and
 * macOS 26.0 shortcut/row formatter for SystemUIServer.
 */
#include "SUIAppMenuStore.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sui_menu_entry_clear(sui_app_menu_entry_t *e) {
    if (!e)
        return;
    if (e->callback_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        (void)mach_port_request_notification(mach_task_self(), e->callback_port,
                                             MACH_NOTIFY_DEAD_NAME, 0, MACH_PORT_NULL,
                                             MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (prev != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), prev);
        mach_port_deallocate(mach_task_self(), e->callback_port);
        e->callback_port = MACH_PORT_NULL;
    }
    if (e->nodes) {
        free(e->nodes);
        e->nodes = NULL;
    }
    e->node_count = 0;
    e->used = 0;
    e->pid = 0;
    e->generation = 0;
    e->app_name[0] = '\0';
}

void sui_menu_store_init(sui_app_menu_store_t *store) {
    if (!store)
        return;
    memset(store, 0, sizeof(*store));
}

void sui_menu_store_destroy(sui_app_menu_store_t *store) {
    if (!store)
        return;
    for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
        if (store->entries[i].used)
            sui_menu_entry_clear(&store->entries[i]);
    }
}

int sui_menu_store_publish(sui_app_menu_store_t *store, int32_t pid, uint32_t generation,
                           mach_port_t callback_port, mach_port_t dead_port, const char *app_name,
                           const sui_app_menu_node_t *nodes, uint32_t node_count) {
    if (!store || pid <= 0 || node_count > SUI_MENU_MAX_NODES) {
        if (callback_port != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), callback_port);
        return -1;
    }

    int slot = -1;
    int free_slot = -1;
    for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
        if (store->entries[i].used && store->entries[i].pid == pid) {
            slot = i;
            break;
        }
        if (!store->entries[i].used && free_slot < 0)
            free_slot = i;
    }
    if (slot < 0)
        slot = free_slot;
    if (slot < 0) {
        if (callback_port != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), callback_port);
        return -1;
    }

    sui_app_menu_node_t *copy = NULL;
    if (node_count > 0 && nodes != NULL) {
        copy = (sui_app_menu_node_t *)malloc((size_t)node_count * sizeof(sui_app_menu_node_t));
        if (!copy) {
            if (callback_port != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), callback_port);
            return -1;
        }
        memcpy(copy, nodes, (size_t)node_count * sizeof(sui_app_menu_node_t));
        for (uint32_t i = 0; i < node_count; i++) {
            copy[i].title[SUI_MENU_NODE_TITLE_MAX - 1] = '\0';
            copy[i].key_equiv[SUI_MENU_NODE_KEY_MAX - 1] = '\0';
        }
    }

    sui_app_menu_entry_t *e = &store->entries[slot];
    sui_menu_entry_clear(e);

    if (callback_port != MACH_PORT_NULL && dead_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        kern_return_t nkr =
            mach_port_request_notification(mach_task_self(), callback_port, MACH_NOTIFY_DEAD_NAME,
                                           0, dead_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (prev != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), prev);
        if (nkr == KERN_INVALID_ARGUMENT) {
            free(copy);
            mach_port_deallocate(mach_task_self(), callback_port);
            return -1;
        }
    }

    e->used = 1;
    e->pid = pid;
    e->generation = generation;
    e->callback_port = callback_port;
    e->nodes = copy;
    e->node_count = (copy != NULL) ? node_count : 0;
    if (app_name) {
        strncpy(e->app_name, app_name, SUI_MENU_APP_NAME_MAX - 1);
        e->app_name[SUI_MENU_APP_NAME_MAX - 1] = '\0';
    }
    return 0;
}

int sui_menu_store_unregister(sui_app_menu_store_t *store, int32_t pid) {
    if (!store || pid <= 0)
        return -1;
    for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
        if (store->entries[i].used && store->entries[i].pid == pid) {
            sui_menu_entry_clear(&store->entries[i]);
            return 0;
        }
    }
    return -1;
}

int sui_menu_store_reap_dead_port(sui_app_menu_store_t *store, mach_port_t dead_port) {
    if (!store || dead_port == MACH_PORT_NULL)
        return 0;
    int reaped = 0;
    for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
        if (store->entries[i].used && store->entries[i].callback_port == dead_port) {
            fprintf(stderr, "SYSTEMUISERVER: reaped dead app menu pid=%d app='%s'\n",
                    store->entries[i].pid, store->entries[i].app_name);
            /* Don't cancel notification on already-dead port; just release ref + nodes. */
            mach_port_deallocate(mach_task_self(), store->entries[i].callback_port);
            store->entries[i].callback_port = MACH_PORT_NULL;
            free(store->entries[i].nodes);
            store->entries[i].nodes = NULL;
            store->entries[i].node_count = 0;
            store->entries[i].used = 0;
            store->entries[i].pid = 0;
            store->entries[i].app_name[0] = '\0';
            reaped++;
        }
    }
    return reaped;
}

const sui_app_menu_entry_t *sui_menu_store_find(const sui_app_menu_store_t *store, int32_t pid,
                                                const char *app_name) {
    if (!store)
        return NULL;
    if (pid > 0) {
        for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
            if (store->entries[i].used && store->entries[i].pid == pid)
                return &store->entries[i];
        }
    }
    if (app_name && app_name[0] != '\0') {
        for (int i = 0; i < SUI_APP_MENU_STORE_MAX_APPS; i++) {
            if (store->entries[i].used && strcasecmp(store->entries[i].app_name, app_name) == 0)
                return &store->entries[i];
        }
    }
    return NULL;
}

int sui_menu_validate_publish_msg(const void *raw_msg, size_t buf_size, int32_t audit_pid,
                                  const sui_msg_app_menu_publish_req_t **out_req) {
    if (out_req)
        *out_req = NULL;
    if (!raw_msg || buf_size < sizeof(sui_msg_app_menu_publish_req_t) || audit_pid <= 0)
        return -1;

    const mach_msg_header_t *hdr = (const mach_msg_header_t *)raw_msg;
    if ((hdr->msgh_bits & MACH_MSGH_BITS_COMPLEX) == 0)
        return -1;
    if (hdr->msgh_size < sizeof(sui_msg_app_menu_publish_req_t) || hdr->msgh_size > buf_size)
        return -1;

    const sui_msg_app_menu_publish_req_t *req = (const sui_msg_app_menu_publish_req_t *)raw_msg;
    if (req->body.msgh_descriptor_count != 2)
        return -1;
    if (req->callback_port.type != MACH_MSG_PORT_DESCRIPTOR)
        return -1;
    if (req->nodes_ool.type != MACH_MSG_OOL_DESCRIPTOR)
        return -1;
    if (req->node_count > SUI_MENU_MAX_NODES)
        return -1;

    uint64_t expected_sz = (uint64_t)req->node_count * (uint64_t)sizeof(sui_app_menu_node_t);
    if (req->node_count > 0) {
        if (req->nodes_ool.address == NULL || (uint64_t)req->nodes_ool.size < expected_sz)
            return -1;
    }

    if (out_req)
        *out_req = req;
    return 0;
}

int sui_menu_store_send_activate(const sui_app_menu_entry_t *entry, uint32_t item_uid) {
    if (!entry || !entry->used || entry->callback_port == MACH_PORT_NULL || item_uid == 0)
        return -1;
    sui_msg_app_menu_activate_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    msg.header.msgh_size = sizeof(msg);
    msg.header.msgh_remote_port = entry->callback_port;
    msg.header.msgh_id = SUI_MSG_APP_MENU_ACTIVATE;
    msg.item_uid = item_uid;
    msg.generation = entry->generation;
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                                MACH_PORT_NULL, 100, MACH_PORT_NULL);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

int sui_menu_store_send_will_open(const sui_app_menu_entry_t *entry, uint32_t menu_uid) {
    if (!entry || !entry->used || entry->callback_port == MACH_PORT_NULL || menu_uid == 0)
        return -1;
    sui_msg_app_menu_will_open_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    msg.header.msgh_size = sizeof(msg);
    msg.header.msgh_remote_port = entry->callback_port;
    msg.header.msgh_id = SUI_MSG_APP_MENU_WILL_OPEN;
    msg.menu_uid = menu_uid;
    msg.generation = entry->generation;
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                                MACH_PORT_NULL, 50, MACH_PORT_NULL);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

int sui_menu_store_send_did_close(const sui_app_menu_entry_t *entry, uint32_t menu_uid) {
    if (!entry || !entry->used || entry->callback_port == MACH_PORT_NULL || menu_uid == 0)
        return -1;
    sui_msg_app_menu_did_close_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    msg.header.msgh_size = sizeof(msg);
    msg.header.msgh_remote_port = entry->callback_port;
    msg.header.msgh_id = SUI_MSG_APP_MENU_DID_CLOSE;
    msg.menu_uid = menu_uid;
    msg.generation = entry->generation;
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                                MACH_PORT_NULL, 50, MACH_PORT_NULL);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

/* Decode first UTF-8 codepoint from s */
static uint32_t decode_utf8_cp(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    if (!p || !p[0])
        return 0;
    if (p[0] < 0x80)
        return p[0];
    if ((p[0] & 0xE0) == 0xC0 && p[1])
        return ((uint32_t)(p[0] & 0x1F) << 6) | (uint32_t)(p[1] & 0x3F);
    if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2])
        return ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) |
               (uint32_t)(p[2] & 0x3F);
    if ((p[0] & 0xF8) == 0xF0 && p[1] && p[2] && p[3])
        return ((uint32_t)(p[0] & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
               ((uint32_t)(p[2] & 0x3F) << 6) | (uint32_t)(p[3] & 0x3F);
    return p[0];
}

void sui_menu_format_shortcut(const char *key_equiv, uint32_t mod_mask, char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return;
    out[0] = '\0';
    if (!key_equiv || key_equiv[0] == '\0')
        return;

    uint32_t cp = decode_utf8_cp(key_equiv);
    if (cp == 0)
        return;

    /* Uppercase ASCII letter in keyEquivalent implies Shift on macOS if not already set */
    uint32_t mods = mod_mask;
    if (cp >= 'A' && cp <= 'Z')
        mods |= SUI_MENU_MOD_SHIFT;

    char key_str[16] = "";
    switch (cp) {
    case 0x08:
    case 0x7F:
        strcpy(key_str, "\xE2\x8C\xAB"); /* ⌫ */
        break;
    case 0xF728:                         /* NSDeleteFunctionKey */
        strcpy(key_str, "\xE2\x8C\xA6"); /* ⌦ */
        break;
    case 0x0D:
    case 0x0A:
        strcpy(key_str, "\xE2\x86\xA9"); /* ↩ */
        break;
    case 0x03:                           /* Enter */
        strcpy(key_str, "\xE2\x8C\xA4"); /* ⌤ */
        break;
    case 0x1B:
        strcpy(key_str, "\xE2\x8E\x8B"); /* ⎋ */
        break;
    case 0x09:
        strcpy(key_str, "\xE2\x87\xA5"); /* ⇥ */
        break;
    case 0x19:                           /* Backtab */
        strcpy(key_str, "\xE2\x87\xA4"); /* ⇤ */
        break;
    case 0x20:
        strcpy(key_str, "Space");
        break;
    case 0xF700:                         /* NSUpArrowFunctionKey */
        strcpy(key_str, "\xE2\x86\x91"); /* ↑ */
        break;
    case 0xF701:                         /* NSDownArrowFunctionKey */
        strcpy(key_str, "\xE2\x86\x93"); /* ↓ */
        break;
    case 0xF702:                         /* NSLeftArrowFunctionKey */
        strcpy(key_str, "\xE2\x86\x90"); /* ← */
        break;
    case 0xF703:                         /* NSRightArrowFunctionKey */
        strcpy(key_str, "\xE2\x86\x92"); /* → */
        break;
    case 0xF729:                         /* NSHomeFunctionKey */
        strcpy(key_str, "\xE2\x86\x96"); /* ↖ */
        break;
    case 0xF72B:                         /* NSEndFunctionKey */
        strcpy(key_str, "\xE2\x86\x98"); /* ↘ */
        break;
    case 0xF72C:                         /* NSPageUpFunctionKey */
        strcpy(key_str, "\xE2\x87\x9E"); /* ⇞ */
        break;
    case 0xF72D:                         /* NSPageDownFunctionKey */
        strcpy(key_str, "\xE2\x87\x9F"); /* ⇟ */
        break;
    default:
        if (cp >= 0xF704 && cp <= 0xF716) {
            snprintf(key_str, sizeof(key_str), "F%u", (unsigned)(cp - 0xF704 + 1));
        } else if (cp >= 'a' && cp <= 'z') {
            key_str[0] = (char)toupper((int)cp);
            key_str[1] = '\0';
        } else if (cp >= 0x21 && cp < 0x7F) {
            key_str[0] = (char)cp;
            key_str[1] = '\0';
        } else {
            strncpy(key_str, key_equiv, sizeof(key_str) - 1);
            key_str[sizeof(key_str) - 1] = '\0';
        }
        break;
    }

    /* Exact macOS 26.0 modifier order: ⌃ ⌥ ⇧ ⌘ + Key */
    char buf[48];
    buf[0] = '\0';
    if (mods & SUI_MENU_MOD_CONTROL)
        strncat(buf, "\xE2\x8C\x83", sizeof(buf) - strlen(buf) - 1); /* ⌃ */
    if (mods & SUI_MENU_MOD_OPTION)
        strncat(buf, "\xE2\x8C\xA5", sizeof(buf) - strlen(buf) - 1); /* ⌥ */
    if (mods & SUI_MENU_MOD_SHIFT)
        strncat(buf, "\xE2\x87\xA7", sizeof(buf) - strlen(buf) - 1); /* ⇧ */
    if (mods & SUI_MENU_MOD_COMMAND)
        strncat(buf, "\xE2\x8C\x98", sizeof(buf) - strlen(buf) - 1); /* ⌘ */
    strncat(buf, key_str, sizeof(buf) - strlen(buf) - 1);

    strncpy(out, buf, out_sz - 1);
    out[out_sz - 1] = '\0';
}

int sui_menu_collect_visible_children(const sui_app_menu_entry_t *entry, int32_t parent_idx,
                                      bool include_alternates, int32_t *out_indices, int max_out) {
    if (!entry || !entry->used || !entry->nodes || entry->node_count == 0 || !out_indices ||
        max_out <= 0)
        return 0;

    int count = 0;
    int32_t idx = -1;
    if (parent_idx < 0) {
        /* Top-level bar items: scan for first node with parent_idx == -1 */
        for (uint32_t i = 0; i < entry->node_count; i++) {
            if (entry->nodes[i].parent_idx == -1) {
                idx = (int32_t)i;
                break;
            }
        }
    } else if ((uint32_t)parent_idx < entry->node_count) {
        idx = entry->nodes[parent_idx].first_child_idx;
    }

    int guard = 0;
    while (idx >= 0 && (uint32_t)idx < entry->node_count && guard++ < (int)entry->node_count) {
        const sui_app_menu_node_t *nd = &entry->nodes[idx];
        int skip = 0;
        if (nd->flags & SUI_MENU_NODE_HIDDEN)
            skip = 1;
        if (!include_alternates && (nd->flags & SUI_MENU_NODE_ALTERNATE))
            skip = 1;
        if (!skip && (nd->flags & SUI_MENU_NODE_SEPARATOR)) {
            /* Collapse leading or consecutive separators */
            if (count == 0 ||
                (entry->nodes[out_indices[count - 1]].flags & SUI_MENU_NODE_SEPARATOR))
                skip = 1;
        }
        if (!skip && count < max_out)
            out_indices[count++] = idx;
        idx = nd->next_sibling_idx;
    }

    /* Trim trailing separator */
    while (count > 0 && (entry->nodes[out_indices[count - 1]].flags & SUI_MENU_NODE_SEPARATOR))
        count--;

    return count;
}
