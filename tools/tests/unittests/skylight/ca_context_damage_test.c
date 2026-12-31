/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for per-node CAContext dirty-rect diffing (CAContextDamage.h).
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "CAContextDamage.h"

static ca_layer_node_t make_node(uint32_t id, int32_t parent, float x, float y, float w, float h,
                                 uint32_t flags) {
    ca_layer_node_t n;
    memset(&n, 0, sizeof(n));
    n.node_id = id;
    n.parent_index = parent;
    n.x = x;
    n.y = y;
    n.w = w;
    n.h = h;
    n.opacity = 1.0f;
    n.flags = flags;
    n.surface_port_index = UINT32_MAX;
    return n;
}

static ca_ctx_surface_meta_t make_surf(uint32_t sid, uint32_t seed) {
    ca_ctx_surface_meta_t m;
    memset(&m, 0, sizeof(m));
    m.has_surface = 1;
    m.surface_id = sid;
    m.surface_ptr = (uintptr_t)sid;
    m.surface_seed = seed;
    return m;
}

int main(void) {
    /* 1. Unchanged tree + reordered surface_port_index -> zero dirty rects. */
    ca_layer_node_t old_n[2] = {
        make_node(1, -1, 0, 0, 2560, 1600, 0),
        make_node(2, 0, 100, 1400, 80, 80, CA_NODE_HAS_IOSURFACE),
    };
    old_n[1].surface_port_index = 0;
    ca_ctx_surface_meta_t old_m[2] = {{0}, make_surf(42, 7)};

    ca_layer_node_t new_n[2] = {old_n[0], old_n[1]};
    new_n[1].surface_port_index = 5; /* different port index, same surface & seed */
    ca_ctx_surface_meta_t new_m[2] = {{0}, make_surf(42, 7)};

    ca_dirty_rect_t rects[8];
    int nrects = 0;
    ca_ctx_diff_damage(old_n, old_m, 2, new_n, new_m, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 0);

    /* 2. IOSurfaceGetSeed bump on same surface -> damages only that node's rect. */
    new_m[1].surface_seed = 8;
    nrects = 0;
    ca_ctx_diff_damage(old_n, old_m, 2, new_n, new_m, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 1);
    assert(rects[0].x0 == 100 && rects[0].y0 == 1400 && rects[0].x1 == 180 && rects[0].y1 == 1480);

    /* 3. Moving a node far away -> damages both old and new screen rects. */
    new_m[1].surface_seed = 7;
    new_n[1].x = 500;
    nrects = 0;
    ca_ctx_diff_damage(old_n, old_m, 2, new_n, new_m, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 2);
    assert(rects[0].x0 == 100 && rects[0].x1 == 180);
    assert(rects[1].x0 == 500 && rects[1].x1 == 580);

    /* 4. Parent move affects child screen rect -> damages old and new child rects. */
    ca_layer_node_t p_old[2] = {
        make_node(10, -1, 200, 1400, 400, 120, 0),
        make_node(11, 0, 20, 10, 64, 64, CA_NODE_HAS_IOSURFACE),
    };
    ca_ctx_surface_meta_t pm_old[2] = {{0}, make_surf(99, 1)};
    ca_layer_node_t p_new[2] = {p_old[0], p_old[1]};
    p_new[0].x = 600; /* parent moved right by 400px */
    nrects = 0;
    ca_ctx_diff_damage(p_old, pm_old, 2, p_new, pm_old, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 2);
    assert(rects[0].x0 == 220 && rects[0].y0 == 1410 && rects[0].x1 == 284 && rects[0].y1 == 1474);
    assert(rects[1].x0 == 620 && rects[1].y0 == 1410 && rects[1].x1 == 684 && rects[1].y1 == 1474);

    /* 5. Parent opacity/hidden change damages affected child rect. */
    p_new[0] = p_old[0];
    p_new[0].flags |= CA_NODE_HIDDEN;
    nrects = 0;
    ca_ctx_diff_damage(p_old, pm_old, 2, p_new, pm_old, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 1);
    assert(rects[0].x0 == 220 && rects[0].y0 == 1410 && rects[0].x1 == 284 && rects[0].y1 == 1474);

    /* 6. Context destroy -> damages only old visible node rects, not full screen. */
    nrects = 0;
    ca_ctx_destroy_damage(p_old, pm_old, 2, 2560, 1600, rects, &nrects, 8, 16);
    assert(nrects == 1);
    assert(rects[0].x0 == 220 && rects[0].y0 == 1410 && rects[0].x1 == 284 && rects[0].y1 == 1474);

    printf("ca_context_damage_test: ALL PASS\n");
    return 0;
}
