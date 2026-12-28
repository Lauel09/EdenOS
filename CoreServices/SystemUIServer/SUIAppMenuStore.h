/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIAppMenuStore.h -- Per-PID published application menu tree store and
 * macOS 26.0 shortcut/row formatter for SystemUIServer.
 */
#ifndef _SUI_APP_MENU_STORE_H_
#define _SUI_APP_MENU_STORE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <mach/mach.h>
#include "AppMenuIPC.h"

#define SUI_APP_MENU_STORE_MAX_APPS 64

typedef struct sui_app_menu_entry {
    int used;
    int32_t pid;
    uint32_t generation;
    mach_port_t callback_port;
    char app_name[SUI_MENU_APP_NAME_MAX];
    sui_app_menu_node_t *nodes;
    uint32_t node_count;
} sui_app_menu_entry_t;

typedef struct sui_app_menu_store {
    sui_app_menu_entry_t entries[SUI_APP_MENU_STORE_MAX_APPS];
} sui_app_menu_store_t;

void sui_menu_store_init(sui_app_menu_store_t *store);
void sui_menu_store_destroy(sui_app_menu_store_t *store);

/* Publish/replace menu tree for pid. Takes ownership of callback_port (even on error)
 * and copies nodes[0..node_count-1]. Registers MACH_NOTIFY_DEAD_NAME if dead_port != NULL. */
int sui_menu_store_publish(sui_app_menu_store_t *store, int32_t pid, uint32_t generation,
                           mach_port_t callback_port, mach_port_t dead_port, const char *app_name,
                           const sui_app_menu_node_t *nodes, uint32_t node_count);

int sui_menu_store_unregister(sui_app_menu_store_t *store, int32_t pid);
int sui_menu_store_reap_dead_port(sui_app_menu_store_t *store, mach_port_t dead_port);

/* Lookup active app's published menu entry by pid, with optional fallback by app_name. */
const sui_app_menu_entry_t *sui_menu_store_find(const sui_app_menu_store_t *store, int32_t pid,
                                                const char *app_name);

/* Validate a received SUI_MSG_APP_MENU_PUBLISH Mach message before accessing
 * its descriptors or OOL payload. Checks complex bit, msgh_size, descriptor
 * count/types, OOL size bounds, and audit_pid > 0. Returns 0 on success. */
int sui_menu_validate_publish_msg(const void *raw_msg, size_t buf_size, int32_t audit_pid,
                                  const sui_msg_app_menu_publish_req_t **out_req);

/* Async one-way callbacks to AppKit process (0ms/short timeout, never blocks UI). */
int sui_menu_store_send_activate(const sui_app_menu_entry_t *entry, uint32_t item_uid);
int sui_menu_store_send_will_open(const sui_app_menu_entry_t *entry, uint32_t menu_uid);
int sui_menu_store_send_did_close(const sui_app_menu_entry_t *entry, uint32_t menu_uid);

/* Format (key_equiv, key_mod_mask) into macOS 26.0 shortcut string (⌃⌥⇧⌘ + Key). */
void sui_menu_format_shortcut(const char *key_equiv, uint32_t mod_mask, char *out, size_t out_sz);

/* Collect visible child node indices of parent_idx (or top-level bar items when parent_idx == -1),
 * filtering hidden/alternate items and collapsing redundant leading/trailing/consecutive separators.
 * Returns count written to out_indices (up to max_out). */
int sui_menu_collect_visible_children(const sui_app_menu_entry_t *entry, int32_t parent_idx,
                                      bool include_alternates, int32_t *out_indices, int max_out);

#endif /* _SUI_APP_MENU_STORE_H_ */
