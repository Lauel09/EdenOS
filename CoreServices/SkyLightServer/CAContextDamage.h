/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * CAContextDamage.h -- Per-node dirty-rect diffing for CARenderServer CAContext
 * commits and teardown.
 */
#ifndef CA_CONTEXT_DAMAGE_H
#define CA_CONTEXT_DAMAGE_H

#include "CARenderProto.h"
#include "CARenderServerCore.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct ca_ctx_surface_meta {
    uint32_t surface_id;
    uintptr_t surface_ptr;
    uint32_t surface_seed;
    uint8_t has_surface;
} ca_ctx_surface_meta_t;

typedef struct ca_ctx_resolved_node {
    uint32_t node_id;
    uint32_t node_index;
    int32_t x0, y0, x1, y1;
    float eff_opacity;
    uint32_t flags;
    float bg_r, bg_g, bg_b, bg_a;
    float corner_radius;
    uint32_t content_w;
    uint32_t content_h;
    ca_ctx_surface_meta_t surf;
    uint32_t paint_order;
    uint8_t draws_self;
} ca_ctx_resolved_node_t;

static inline ca_dirty_rect_t ca_ctx_rect_intersect(ca_dirty_rect_t a, ca_dirty_rect_t b) {
    ca_dirty_rect_t r;
    r.x0 = (a.x0 > b.x0) ? a.x0 : b.x0;
    r.y0 = (a.y0 > b.y0) ? a.y0 : b.y0;
    r.x1 = (a.x1 < b.x1) ? a.x1 : b.x1;
    r.y1 = (a.y1 < b.y1) ? a.y1 : b.y1;
    return r;
}

static void ca_ctx_resolve_rec(const ca_layer_node_t *nodes, const ca_ctx_surface_meta_t *metas,
                               uint32_t count, uint32_t idx, float origin_x, float origin_y,
                               float parent_opacity, ca_dirty_rect_t clip, uint8_t *visited,
                               uint32_t depth, ca_ctx_resolved_node_t *out, uint32_t *out_count,
                               uint32_t *paint_order) {
    if (idx >= count || depth >= CA_MAX_TREE_NODES || visited[idx])
        return;
    visited[idx] = 1;

    const ca_layer_node_t *n = &nodes[idx];
    if (n->flags & CA_NODE_HIDDEN)
        return;
    float eff_op = parent_opacity * n->opacity;
    if (eff_op <= 0.0f)
        return;

    float abs_x = origin_x + n->x;
    float abs_y = origin_y + n->y;
    int32_t rx0 = (int32_t)floorf(abs_x + 0.5f);
    int32_t ry0 = (int32_t)floorf(abs_y + 0.5f);
    int32_t rx1 = (int32_t)floorf(abs_x + n->w + 0.5f);
    int32_t ry1 = (int32_t)floorf(abs_y + n->h + 0.5f);

    ca_dirty_rect_t layer_rect = {rx0, ry0, rx1, ry1};
    ca_dirty_rect_t draw_clip = ca_ctx_rect_intersect(clip, layer_rect);

    ca_ctx_surface_meta_t sm;
    memset(&sm, 0, sizeof(sm));
    if (metas != NULL)
        sm = metas[idx];

    uint8_t draws_self = 0;
    if (draw_clip.x0 < draw_clip.x1 && draw_clip.y0 < draw_clip.y1) {
        if ((n->flags & CA_NODE_HAS_BGCOLOR) ||
            ((n->flags & CA_NODE_HAS_IOSURFACE) && sm.has_surface)) {
            draws_self = 1;
        }
    }

    if (*out_count < CA_MAX_TREE_NODES) {
        ca_ctx_resolved_node_t *rn = &out[(*out_count)++];
        rn->node_id = n->node_id;
        rn->node_index = idx;
        rn->x0 = draw_clip.x0;
        rn->y0 = draw_clip.y0;
        rn->x1 = draw_clip.x1;
        rn->y1 = draw_clip.y1;
        rn->eff_opacity = eff_op;
        rn->flags = n->flags;
        rn->bg_r = n->bg_r;
        rn->bg_g = n->bg_g;
        rn->bg_b = n->bg_b;
        rn->bg_a = n->bg_a;
        rn->corner_radius = n->corner_radius;
        rn->content_w = n->content_w;
        rn->content_h = n->content_h;
        rn->surf = sm;
        rn->paint_order = (*paint_order)++;
        rn->draws_self = draws_self;
    }

    ca_dirty_rect_t child_clip = (n->flags & CA_NODE_MASKS_TO_BOUNDS) ? draw_clip : clip;

    uint32_t children[CA_MAX_TREE_NODES];
    uint32_t nchild = 0;
    for (uint32_t i = 0; i < count && nchild < CA_MAX_TREE_NODES; i++) {
        if (nodes[i].parent_index == (int32_t)idx)
            children[nchild++] = i;
    }
    for (uint32_t i = 1; i < nchild; i++) {
        uint32_t key = children[i];
        float kz = nodes[key].z_position;
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && nodes[children[j]].z_position > kz) {
            children[j + 1] = children[j];
            j--;
        }
        children[j + 1] = key;
    }
    for (uint32_t i = 0; i < nchild; i++) {
        ca_ctx_resolve_rec(nodes, metas, count, children[i], abs_x, abs_y, eff_op, child_clip,
                           visited, depth + 1, out, out_count, paint_order);
    }
}

static uint32_t ca_ctx_resolve_tree(const ca_layer_node_t *nodes,
                                    const ca_ctx_surface_meta_t *metas, uint32_t count,
                                    int32_t disp_w, int32_t disp_h,
                                    ca_ctx_resolved_node_t *out) {
    if (nodes == NULL || count == 0 || out == NULL)
        return 0;
    if (count > CA_MAX_TREE_NODES)
        count = CA_MAX_TREE_NODES;
    uint8_t visited[CA_MAX_TREE_NODES];
    memset(visited, 0, count);
    ca_dirty_rect_t root_clip = {0, 0, (disp_w > 0) ? disp_w : 16384,
                                 (disp_h > 0) ? disp_h : 16384};
    uint32_t out_count = 0;
    uint32_t paint_order = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (nodes[i].parent_index < 0) {
            ca_ctx_resolve_rec(nodes, metas, count, i, 0.0f, 0.0f, 1.0f, root_clip, visited, 0, out,
                               &out_count, &paint_order);
        }
    }
    return out_count;
}

static inline int ca_ctx_float_eq(float a, float b) {
    return fabsf(a - b) <= 1e-4f;
}

static int ca_ctx_resolved_equal(const ca_ctx_resolved_node_t *a,
                                 const ca_ctx_resolved_node_t *b) {
    if (a->draws_self != b->draws_self)
        return 0;
    if (!a->draws_self)
        return 1;
    if (a->x0 != b->x0 || a->y0 != b->y0 || a->x1 != b->x1 || a->y1 != b->y1)
        return 0;
    if (!ca_ctx_float_eq(a->eff_opacity, b->eff_opacity))
        return 0;
    if (a->flags != b->flags)
        return 0;
    if (!ca_ctx_float_eq(a->corner_radius, b->corner_radius))
        return 0;
    if (a->paint_order != b->paint_order)
        return 0;
    if (a->flags & CA_NODE_HAS_BGCOLOR) {
        if (!ca_ctx_float_eq(a->bg_r, b->bg_r) || !ca_ctx_float_eq(a->bg_g, b->bg_g) ||
            !ca_ctx_float_eq(a->bg_b, b->bg_b) || !ca_ctx_float_eq(a->bg_a, b->bg_a))
            return 0;
    }
    if (a->flags & CA_NODE_HAS_IOSURFACE) {
        if (a->surf.has_surface != b->surf.has_surface)
            return 0;
        if (a->surf.has_surface) {
            if (a->surf.surface_id != 0 || b->surf.surface_id != 0) {
                if (a->surf.surface_id != b->surf.surface_id)
                    return 0;
            } else if (a->surf.surface_ptr != b->surf.surface_ptr) {
                return 0;
            }
            if (a->surf.surface_seed != b->surf.surface_seed)
                return 0;
            if (a->content_w != b->content_w || a->content_h != b->content_h)
                return 0;
        }
    }
    return 1;
}

static int ca_ctx_ids_unique(const ca_ctx_resolved_node_t *list, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        if (list[i].node_id == 0)
            return 0;
        for (uint32_t j = i + 1; j < count; j++) {
            if (list[i].node_id == list[j].node_id)
                return 0;
        }
    }
    return 1;
}

/* Compute per-node dirty rects between old and new CAContext layer trees.
 * Appends merged dirty rects into `out_rects` (up to `max_rects`) and updates
 * `*io_rect_count`.  Ignores `surface_port_index`; compares surface identity
 * and IOSurfaceGetSeed, plus resolved screen rects/clip/opacity/paint order
 * (so parent changes automatically damage affected descendants). */
static void ca_ctx_diff_damage(const ca_layer_node_t *old_nodes,
                               const ca_ctx_surface_meta_t *old_metas, uint32_t old_count,
                               const ca_layer_node_t *new_nodes,
                               const ca_ctx_surface_meta_t *new_metas, uint32_t new_count,
                               int32_t disp_w, int32_t disp_h, ca_dirty_rect_t *out_rects,
                               int *io_rect_count, int max_rects, int32_t merge_pad) {
    ca_ctx_resolved_node_t old_res[CA_MAX_TREE_NODES];
    ca_ctx_resolved_node_t new_res[CA_MAX_TREE_NODES];
    uint32_t n_old = ca_ctx_resolve_tree(old_nodes, old_metas, old_count, disp_w, disp_h, old_res);
    uint32_t n_new = ca_ctx_resolve_tree(new_nodes, new_metas, new_count, disp_w, disp_h, new_res);

    int by_id = ca_ctx_ids_unique(old_res, n_old) && ca_ctx_ids_unique(new_res, n_new);
    uint8_t new_matched[CA_MAX_TREE_NODES];
    if (n_new > 0)
        memset(new_matched, 0, n_new);

    for (uint32_t i = 0; i < n_old; i++) {
        int32_t match = -1;
        for (uint32_t j = 0; j < n_new; j++) {
            if (new_matched[j])
                continue;
            if (by_id ? (old_res[i].node_id == new_res[j].node_id)
                      : (old_res[i].node_index == new_res[j].node_index)) {
                match = (int32_t)j;
                break;
            }
        }
        if (match < 0) {
            if (old_res[i].draws_self) {
                ca_dirty_rect_t r = {old_res[i].x0, old_res[i].y0, old_res[i].x1, old_res[i].y1};
                ca_dirty_rects_add(out_rects, io_rect_count, max_rects, r, merge_pad);
            }
        } else {
            new_matched[match] = 1;
            if (!ca_ctx_resolved_equal(&old_res[i], &new_res[match])) {
                if (old_res[i].draws_self) {
                    ca_dirty_rect_t r = {old_res[i].x0, old_res[i].y0, old_res[i].x1,
                                         old_res[i].y1};
                    ca_dirty_rects_add(out_rects, io_rect_count, max_rects, r, merge_pad);
                }
                if (new_res[match].draws_self) {
                    ca_dirty_rect_t r = {new_res[match].x0, new_res[match].y0, new_res[match].x1,
                                         new_res[match].y1};
                    ca_dirty_rects_add(out_rects, io_rect_count, max_rects, r, merge_pad);
                }
            }
        }
    }

    for (uint32_t j = 0; j < n_new; j++) {
        if (!new_matched[j] && new_res[j].draws_self) {
            ca_dirty_rect_t r = {new_res[j].x0, new_res[j].y0, new_res[j].x1, new_res[j].y1};
            ca_dirty_rects_add(out_rects, io_rect_count, max_rects, r, merge_pad);
        }
    }
}

/* Collect only the old visible screen rects when a CAContext is destroyed. */
static void ca_ctx_destroy_damage(const ca_layer_node_t *old_nodes,
                                  const ca_ctx_surface_meta_t *old_metas, uint32_t old_count,
                                  int32_t disp_w, int32_t disp_h, ca_dirty_rect_t *out_rects,
                                  int *io_rect_count, int max_rects, int32_t merge_pad) {
    ca_ctx_resolved_node_t old_res[CA_MAX_TREE_NODES];
    uint32_t n_old = ca_ctx_resolve_tree(old_nodes, old_metas, old_count, disp_w, disp_h, old_res);
    for (uint32_t i = 0; i < n_old; i++) {
        if (old_res[i].draws_self) {
            ca_dirty_rect_t r = {old_res[i].x0, old_res[i].y0, old_res[i].x1, old_res[i].y1};
            ca_dirty_rects_add(out_rects, io_rect_count, max_rects, r, merge_pad);
        }
    }
}

#endif /* CA_CONTEXT_DAMAGE_H */
