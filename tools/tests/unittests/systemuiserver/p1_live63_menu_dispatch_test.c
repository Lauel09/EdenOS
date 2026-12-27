/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SystemUIServer/SUIAppMenuStore.c"

static sui_app_menu_node_t make_node(int32_t parent_idx, uint32_t uid, uint32_t flags,
                                     int32_t state, const char *title, const char *key_equiv,
                                     uint32_t mod_mask) {
    sui_app_menu_node_t n;
    memset(&n, 0, sizeof(n));
    n.parent_idx = parent_idx;
    n.first_child_idx = -1;
    n.next_sibling_idx = -1;
    n.uid = uid;
    n.flags = flags;
    n.state = state;
    n.key_mod_mask = mod_mask;
    if (title)
        snprintf(n.title, sizeof(n.title), "%s", title);
    if (key_equiv)
        snprintf(n.key_equiv, sizeof(n.key_equiv), "%s", key_equiv);
    return n;
}

static void link_siblings(sui_app_menu_node_t *nodes, int count) {
    for (int i = 0; i < count; i++) {
        int32_t p = nodes[i].parent_idx;
        if (p >= 0 && p < count && nodes[p].first_child_idx < 0)
            nodes[p].first_child_idx = i;
        for (int j = i + 1; j < count; j++) {
            if (nodes[j].parent_idx == p) {
                nodes[i].next_sibling_idx = j;
                break;
            }
        }
    }
}

int main(void) {
    sui_app_menu_store_t store;
    sui_menu_store_init(&store);

    /* 1. Publish a realistic multi-level menu tree */
    sui_app_menu_node_t nodes[10];
    int k = 0;
    nodes[k++] = make_node(-1, 100, SUI_MENU_NODE_ENABLED | SUI_MENU_NODE_HAS_SUBMENU, 0,
                           "Hex Fiend", "", 0);
    nodes[k++] =
        make_node(-1, 200, SUI_MENU_NODE_ENABLED | SUI_MENU_NODE_HAS_SUBMENU, 0, "File", "", 0);
    /* Leading separator + visible item + duplicate separators + disabled + checked + hidden + trailing separator */
    nodes[k++] = make_node(1, 201, SUI_MENU_NODE_SEPARATOR, 0, "", "", 0);
    nodes[k++] = make_node(1, 202, SUI_MENU_NODE_ENABLED, 0, "Open...", "o", SUI_MENU_MOD_COMMAND);
    nodes[k++] = make_node(1, 203, SUI_MENU_NODE_SEPARATOR, 0, "", "", 0);
    nodes[k++] = make_node(1, 204, SUI_MENU_NODE_SEPARATOR, 0, "", "", 0);
    nodes[k++] = make_node(1, 205, 0, 0, "Save", "s", SUI_MENU_MOD_COMMAND); /* disabled */
    nodes[k++] = make_node(1, 206, SUI_MENU_NODE_ENABLED, 1, "Overwrite Mode", "", 0);
    nodes[k++] =
        make_node(1, 207, SUI_MENU_NODE_ENABLED | SUI_MENU_NODE_HIDDEN, 0, "Secret Item", "", 0);
    nodes[k++] = make_node(1, 208, SUI_MENU_NODE_SEPARATOR, 0, "", "", 0);
    link_siblings(nodes, k);

    assert(sui_menu_store_publish(&store, 4242, 1, MACH_PORT_NULL, MACH_PORT_NULL, "Hex Fiend",
                                  nodes, (uint32_t)k) == 0);

    const sui_app_menu_entry_t *e = sui_menu_store_find(&store, 4242, "Hex Fiend");
    assert(e != NULL);
    assert(e->pid == 4242 && e->generation == 1 && e->node_count == (uint32_t)k);

    /* 2. Top-level visible children */
    int32_t out[16];
    int n_top = sui_menu_collect_visible_children(e, -1, false, out, 16);
    assert(n_top == 2);
    assert(out[0] == 0 && out[1] == 1);

    /* 3. File menu children: leading/trailing/consecutive separators collapsed, hidden skipped */
    int n_file = sui_menu_collect_visible_children(e, 1, false, out, 16);
    assert(n_file == 4);
    assert(e->nodes[out[0]].uid == 202); /* Open... */
    assert((e->nodes[out[1]].flags & SUI_MENU_NODE_SEPARATOR) != 0);
    assert(e->nodes[out[2]].uid == 205 && (e->nodes[out[2]].flags & SUI_MENU_NODE_ENABLED) == 0);
    assert(e->nodes[out[3]].uid == 206 && e->nodes[out[3]].state == 1);

    /* 4. Shortcut formatting (macOS 26.0 order: ⌃⌥⇧⌘ + Key) */
    char buf[64];
    sui_menu_format_shortcut("o", SUI_MENU_MOD_COMMAND, buf, sizeof(buf));
    assert(strcmp(buf, "\xE2\x8C\x98O") == 0);
    sui_menu_format_shortcut("z", SUI_MENU_MOD_COMMAND | SUI_MENU_MOD_SHIFT, buf, sizeof(buf));
    assert(strcmp(buf, "\xE2\x87\xA7\xE2\x8C\x98Z") == 0);
    sui_menu_format_shortcut(
        "f", SUI_MENU_MOD_CONTROL | SUI_MENU_MOD_OPTION | SUI_MENU_MOD_SHIFT | SUI_MENU_MOD_COMMAND,
        buf, sizeof(buf));
    assert(strcmp(buf, "\xE2\x8C\x83\xE2\x8C\xA5\xE2\x87\xA7\xE2\x8C\x98"
                       "F") == 0);

    /* 5. Replacement with newer generation and unregister */
    assert(sui_menu_store_publish(&store, 4242, 2, MACH_PORT_NULL, MACH_PORT_NULL, "Hex Fiend",
                                  nodes, 2) == 0);
    e = sui_menu_store_find(&store, 4242, NULL);
    assert(e != NULL && e->generation == 2 && e->node_count == 2);

    assert(sui_menu_store_unregister(&store, 4242) == 0);
    assert(sui_menu_store_find(&store, 4242, "Hex Fiend") == NULL);

    sui_menu_store_destroy(&store);
    puts("PASS: SUIAppMenuStore unit tests");
    return 0;
}
