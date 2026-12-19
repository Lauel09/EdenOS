/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cassowary.c -- Clean-room C11 lexicographic Cassowary simplex solver.
 *
 * Clean-room implementation of Badros & Borning's incremental simplex
 * algorithm with priority-ordered lexicographic objective rows, Bland's rule
 * anti-cycling, Phase-I artificial variable feasibility with atomic snapshot
 * rollback, and dual-simplex incremental constant/edit updates.
 */

#include "cassowary.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAS_MAX_PIVOTS 10000

typedef enum {
    CAS_VK_EXTERNAL = 0,
    CAS_VK_SLACK    = 1,
    CAS_VK_DUMMY    = 2
} cas_var_kind_t;

typedef struct {
    cas_var_kind_t kind;
    bool           alive;
    bool           is_basic;
    int32_t        row_idx;
} cas_var_info_t;

typedef struct {
    cas_var_t   basic_var;
    double      constant;
    cas_term_t *terms;
    size_t      len;
    size_t      cap;
} cas_row_t;

typedef struct {
    float     priority;
    cas_row_t row;
} cas_obj_level_t;

typedef struct {
    cas_constraint_t id;
    bool             active;
    cas_rel_t        rel;
    float            priority;
    cas_var_t        marker;
    cas_var_t        err1;
    cas_var_t        err2;
    /* Original normalized specification for required constant-update rollback */
    cas_term_t      *orig_terms;
    size_t           orig_len;
    double           orig_constant;
} cas_cinfo_t;

typedef struct {
    cas_var_t        var;
    cas_constraint_t cid;
    double           prev_value;
    float            priority;
} cas_edit_t;

struct cas_solver {
    cas_var_info_t  *vars;
    size_t           vars_len;   /* 1-based; index 0 unused */
    size_t           vars_cap;

    cas_row_t       *rows;
    size_t           rows_len;
    size_t           rows_cap;

    cas_obj_level_t *objs;       /* sorted descending by priority */
    size_t           objs_len;
    size_t           objs_cap;

    cas_cinfo_t     *cons;
    size_t           cons_len;
    size_t           cons_cap;
    cas_constraint_t next_cid;

    cas_edit_t      *edits;
    size_t           edits_len;
    size_t           edits_cap;

    uint64_t         pivot_count;
    char             last_error[256];
};

/* ---- Row helpers (terms kept sorted by var ascending) ---- */

static void row_init(cas_row_t *r, cas_var_t basic_var, double constant) {
    r->basic_var = basic_var;
    r->constant  = constant;
    r->terms     = NULL;
    r->len       = 0;
    r->cap       = 0;
}

static void row_free(cas_row_t *r) {
    free(r->terms);
    r->terms = NULL;
    r->len = 0;
    r->cap = 0;
}

static bool row_copy(cas_row_t *dst, const cas_row_t *src) {
    row_init(dst, src->basic_var, src->constant);
    if (src->len > 0) {
        dst->terms = (cas_term_t *)malloc(src->len * sizeof(cas_term_t));
        if (!dst->terms) return false;
        memcpy(dst->terms, src->terms, src->len * sizeof(cas_term_t));
        dst->len = src->len;
        dst->cap = src->len;
    }
    return true;
}

static size_t row_find_pos(const cas_row_t *r, cas_var_t v, bool *found) {
    size_t lo = 0, hi = r->len;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (r->terms[mid].var < v) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    *found = (lo < r->len && r->terms[lo].var == v);
    return lo;
}

static double row_get_coeff(const cas_row_t *r, cas_var_t v) {
    bool found = false;
    size_t pos = row_find_pos(r, v, &found);
    return found ? r->terms[pos].coeff : 0.0;
}

static bool row_add_term(cas_row_t *r, cas_var_t v, double delta) {
    if (fabs(delta) <= CAS_ZERO_TOL) return true;
    bool found = false;
    size_t pos = row_find_pos(r, v, &found);
    if (found) {
        double nc = r->terms[pos].coeff + delta;
        if (fabs(nc) <= CAS_ZERO_TOL) {
            memmove(&r->terms[pos], &r->terms[pos + 1],
                    (r->len - pos - 1) * sizeof(cas_term_t));
            r->len--;
        } else {
            r->terms[pos].coeff = nc;
        }
        return true;
    }
    if (r->len == r->cap) {
        size_t ncap = r->cap ? r->cap * 2 : 8;
        cas_term_t *nt = (cas_term_t *)realloc(r->terms, ncap * sizeof(cas_term_t));
        if (!nt) return false;
        r->terms = nt;
        r->cap = ncap;
    }
    memmove(&r->terms[pos + 1], &r->terms[pos], (r->len - pos) * sizeof(cas_term_t));
    r->terms[pos].var = v;
    r->terms[pos].coeff = delta;
    r->len++;
    return true;
}

static void row_remove_var(cas_row_t *r, cas_var_t v) {
    bool found = false;
    size_t pos = row_find_pos(r, v, &found);
    if (found) {
        memmove(&r->terms[pos], &r->terms[pos + 1],
                (r->len - pos - 1) * sizeof(cas_term_t));
        r->len--;
    }
}

static bool row_add_row(cas_row_t *dst, const cas_row_t *src, double scale) {
    if (fabs(scale) <= CAS_ZERO_TOL) return true;
    dst->constant += src->constant * scale;
    if (fabs(dst->constant) <= CAS_ZERO_TOL) dst->constant = 0.0;
    for (size_t i = 0; i < src->len; i++) {
        if (!row_add_term(dst, src->terms[i].var, src->terms[i].coeff * scale)) {
            return false;
        }
    }
    return true;
}

static void row_negate(cas_row_t *r) {
    r->constant = (fabs(r->constant) <= CAS_ZERO_TOL) ? 0.0 : -r->constant;
    for (size_t i = 0; i < r->len; i++) {
        r->terms[i].coeff = -r->terms[i].coeff;
    }
}

/* Solve (row == 0) for `subject` (which must be present in row), producing subject = ... */
static bool row_solve_for_var(cas_row_t *r, cas_var_t subject) {
    bool found = false;
    size_t pos = row_find_pos(r, subject, &found);
    if (!found) return false;
    double c = r->terms[pos].coeff;
    if (fabs(c) <= CAS_ZERO_TOL) return false;
    double inv = -1.0 / c;
    memmove(&r->terms[pos], &r->terms[pos + 1],
            (r->len - pos - 1) * sizeof(cas_term_t));
    r->len--;
    r->constant *= inv;
    if (fabs(r->constant) <= CAS_ZERO_TOL) r->constant = 0.0;
    for (size_t i = 0; i < r->len; i++) {
        r->terms[i].coeff *= inv;
    }
    r->basic_var = subject;
    return true;
}

/* Re-solve existing basic row (lhs = rhs) for new_subject (currently in rhs) */
static bool row_solve_for_swap(cas_row_t *r, cas_var_t old_basic, cas_var_t new_basic) {
    bool found = false;
    size_t pos = row_find_pos(r, new_basic, &found);
    if (!found) return false;
    double c = r->terms[pos].coeff;
    if (fabs(c) <= CAS_ZERO_TOL) return false;
    double inv = -1.0 / c;
    memmove(&r->terms[pos], &r->terms[pos + 1],
            (r->len - pos - 1) * sizeof(cas_term_t));
    r->len--;
    r->constant *= inv;
    if (fabs(r->constant) <= CAS_ZERO_TOL) r->constant = 0.0;
    for (size_t i = 0; i < r->len; i++) {
        r->terms[i].coeff *= inv;
    }
    r->basic_var = new_basic;
    return row_add_term(r, old_basic, 1.0 / c);
}

static bool row_substitute(cas_row_t *r, cas_var_t v, const cas_row_t *expr) {
    bool found = false;
    size_t pos = row_find_pos(r, v, &found);
    if (!found) return true;
    double c = r->terms[pos].coeff;
    memmove(&r->terms[pos], &r->terms[pos + 1],
            (r->len - pos - 1) * sizeof(cas_term_t));
    r->len--;
    return row_add_row(r, expr, c);
}

/* ---- Variable & tableau management ---- */

static cas_var_t alloc_var(cas_solver_t *s, cas_var_kind_t kind) {
    if (s->vars_len == 0) {
        s->vars_cap = 32;
        s->vars = (cas_var_info_t *)calloc(s->vars_cap, sizeof(cas_var_info_t));
        if (!s->vars) return CAS_VAR_NONE;
        s->vars_len = 1;
    }
    if (s->vars_len == s->vars_cap) {
        size_t ncap = s->vars_cap * 2;
        cas_var_info_t *nv = (cas_var_info_t *)realloc(s->vars, ncap * sizeof(cas_var_info_t));
        if (!nv) return CAS_VAR_NONE;
        s->vars = nv;
        s->vars_cap = ncap;
    }
    cas_var_t id = (cas_var_t)s->vars_len++;
    s->vars[id].kind     = kind;
    s->vars[id].alive    = true;
    s->vars[id].is_basic = false;
    s->vars[id].row_idx  = -1;
    return id;
}

static bool var_is_restricted(const cas_solver_t *s, cas_var_t v) {
    return v > 0 && v < s->vars_len && s->vars[v].kind != CAS_VK_EXTERNAL;
}

static bool var_is_pivotable(const cas_solver_t *s, cas_var_t v) {
    return v > 0 && v < s->vars_len && s->vars[v].kind == CAS_VK_SLACK;
}

static bool var_is_external(const cas_solver_t *s, cas_var_t v) {
    return v > 0 && v < s->vars_len && s->vars[v].kind == CAS_VK_EXTERNAL;
}

static int32_t tableau_add_row(cas_solver_t *s, const cas_row_t *row) {
    if (s->rows_len == s->rows_cap) {
        size_t ncap = s->rows_cap ? s->rows_cap * 2 : 16;
        cas_row_t *nr = (cas_row_t *)realloc(s->rows, ncap * sizeof(cas_row_t));
        if (!nr) return -1;
        s->rows = nr;
        s->rows_cap = ncap;
    }
    int32_t idx = (int32_t)s->rows_len;
    if (!row_copy(&s->rows[idx], row)) return -1;
    s->rows_len++;
    s->vars[row->basic_var].is_basic = true;
    s->vars[row->basic_var].row_idx  = idx;
    return idx;
}

static void tableau_delete_row(cas_solver_t *s, int32_t idx) {
    cas_var_t bv = s->rows[idx].basic_var;
    s->vars[bv].is_basic = false;
    s->vars[bv].row_idx  = -1;
    row_free(&s->rows[idx]);
    int32_t last = (int32_t)(s->rows_len - 1);
    if (idx != last) {
        s->rows[idx] = s->rows[last];
        s->vars[s->rows[idx].basic_var].row_idx = idx;
    }
    s->rows_len--;
}

/* Objective level lookup/insert (descending by priority) */
static int32_t obj_find_or_insert(cas_solver_t *s, float priority) {
    size_t pos = 0;
    while (pos < s->objs_len && s->objs[pos].priority > priority + 1e-5f) {
        pos++;
    }
    if (pos < s->objs_len && fabsf(s->objs[pos].priority - priority) <= 1e-5f) {
        return (int32_t)pos;
    }
    if (s->objs_len == s->objs_cap) {
        size_t ncap = s->objs_cap ? s->objs_cap * 2 : 8;
        cas_obj_level_t *no = (cas_obj_level_t *)realloc(s->objs, ncap * sizeof(cas_obj_level_t));
        if (!no) return -1;
        s->objs = no;
        s->objs_cap = ncap;
    }
    memmove(&s->objs[pos + 1], &s->objs[pos],
            (s->objs_len - pos) * sizeof(cas_obj_level_t));
    s->objs[pos].priority = priority;
    row_init(&s->objs[pos].row, CAS_VAR_NONE, 0.0);
    s->objs_len++;
    return (int32_t)pos;
}

static bool obj_add_var_term(cas_solver_t *s, float priority, cas_var_t v, double scale) {
    int32_t oi = obj_find_or_insert(s, priority);
    if (oi < 0) return false;
    if (s->vars[v].is_basic) {
        int32_t ri = s->vars[v].row_idx;
        return row_add_row(&s->objs[oi].row, &s->rows[ri], scale);
    }
    return row_add_term(&s->objs[oi].row, v, scale);
}

/* Substitute `v = expr` into all other tableau rows and all objective rows */
static bool substitute_out_all(cas_solver_t *s, cas_var_t v, const cas_row_t *expr, int32_t skip_row) {
    for (size_t i = 0; i < s->rows_len; i++) {
        if ((int32_t)i == skip_row) continue;
        if (!row_substitute(&s->rows[i], v, expr)) return false;
    }
    for (size_t k = 0; k < s->objs_len; k++) {
        if (!row_substitute(&s->objs[k].row, v, expr)) return false;
    }
    return true;
}

/* Pivot `entering` (non-basic) into row `leave_idx` (replacing `leaving`) */
static bool pivot(cas_solver_t *s, int32_t leave_idx, cas_var_t entering, cas_row_t *aux_obj) {
    cas_row_t *r = &s->rows[leave_idx];
    cas_var_t leaving = r->basic_var;
    if (!row_solve_for_swap(r, leaving, entering)) return false;

    s->vars[leaving].is_basic  = false;
    s->vars[leaving].row_idx   = -1;
    s->vars[entering].is_basic = true;
    s->vars[entering].row_idx  = leave_idx;

    if (!substitute_out_all(s, entering, r, leave_idx)) return false;
    if (aux_obj) {
        if (!row_substitute(aux_obj, entering, r)) return false;
    }
    s->pivot_count++;
    return true;
}

/* ---- Single-objective primal optimization (used by Phase-I) ---- */

static cas_status_t optimize_single(cas_solver_t *s, cas_row_t *obj) {
    for (int iter = 0; iter < CAS_MAX_PIVOTS; iter++) {
        /* Bland's rule: lowest var ID with coeff < -CAS_EPS (slack only) */
        cas_var_t entering = CAS_VAR_NONE;
        for (size_t i = 0; i < obj->len; i++) {
            cas_var_t v = obj->terms[i].var;
            if (var_is_pivotable(s, v) && obj->terms[i].coeff < -CAS_EPS) {
                entering = v;
                break;
            }
        }
        if (entering == CAS_VAR_NONE) return CAS_OK;

        int32_t leave_idx = -1;
        double min_ratio = HUGE_VAL;
        cas_var_t best_leave_var = UINT32_MAX;

        for (size_t i = 0; i < s->rows_len; i++) {
            cas_var_t bv = s->rows[i].basic_var;
            if (!var_is_restricted(s, bv)) continue;
            double c = row_get_coeff(&s->rows[i], entering);
            if (c < -CAS_EPS) {
                double ratio = -s->rows[i].constant / c;
                if (ratio < min_ratio - CAS_EPS ||
                    (fabs(ratio - min_ratio) <= CAS_EPS && bv < best_leave_var)) {
                    min_ratio = ratio;
                    leave_idx = (int32_t)i;
                    best_leave_var = bv;
                }
            }
        }
        if (leave_idx < 0) return CAS_OK;
        if (!pivot(s, leave_idx, entering, obj)) return CAS_ERR_NOMEM;
    }
    snprintf(s->last_error, sizeof(s->last_error),
             "simplex pivot limit (%d) exceeded in Phase-I", CAS_MAX_PIVOTS);
    return CAS_ERR_CYCLE;
}

/* ---- Lexicographic primal optimization across priority levels ---- */

cas_status_t cas_optimize(cas_solver_t *s) {
    if (!s) return CAS_ERR_INVALID;
    for (int iter = 0; iter < CAS_MAX_PIVOTS; iter++) {
        cas_var_t entering = CAS_VAR_NONE;

        /* Find highest-priority level with an improving non-basic slack variable
         * that has zero reduced cost in all strictly higher priority levels. */
        for (size_t k = 0; k < s->objs_len && entering == CAS_VAR_NONE; k++) {
            const cas_row_t *ok = &s->objs[k].row;
            for (size_t i = 0; i < ok->len; i++) {
                cas_var_t v = ok->terms[i].var;
                if (!var_is_pivotable(s, v)) continue;
                if (ok->terms[i].coeff >= -CAS_EPS) continue;

                bool blocked = false;
                for (size_t h = 0; h < k; h++) {
                    double hc = row_get_coeff(&s->objs[h].row, v);
                    if (fabs(hc) > CAS_EPS) {
                        blocked = true;
                        break;
                    }
                }
                if (!blocked) {
                    entering = v; /* Bland's rule: terms are sorted by var ID */
                    break;
                }
            }
        }
        if (entering == CAS_VAR_NONE) return CAS_OK;

        int32_t leave_idx = -1;
        double min_ratio = HUGE_VAL;
        cas_var_t best_leave_var = UINT32_MAX;

        for (size_t i = 0; i < s->rows_len; i++) {
            cas_var_t bv = s->rows[i].basic_var;
            if (!var_is_restricted(s, bv)) continue;
            double c = row_get_coeff(&s->rows[i], entering);
            if (c < -CAS_EPS) {
                double ratio = -s->rows[i].constant / c;
                if (ratio < min_ratio - CAS_EPS ||
                    (fabs(ratio - min_ratio) <= CAS_EPS && bv < best_leave_var)) {
                    min_ratio = ratio;
                    leave_idx = (int32_t)i;
                    best_leave_var = bv;
                }
            }
        }
        if (leave_idx < 0) return CAS_OK;
        if (!pivot(s, leave_idx, entering, NULL)) return CAS_ERR_NOMEM;
    }
    snprintf(s->last_error, sizeof(s->last_error),
             "simplex pivot limit (%d) exceeded in lexicographic optimize", CAS_MAX_PIVOTS);
    return CAS_ERR_CYCLE;
}

/* ---- Lexicographic dual optimization (restores primal feasibility) ---- */

static int compare_lex_ratio(const cas_solver_t *s,
                             cas_var_t va, double ca,
                             cas_var_t vb, double cb) {
    for (size_t k = 0; k < s->objs_len; k++) {
        double ra = row_get_coeff(&s->objs[k].row, va) / ca;
        double rb = row_get_coeff(&s->objs[k].row, vb) / cb;
        if (ra < rb - CAS_EPS) return -1;
        if (ra > rb + CAS_EPS) return  1;
    }
    return (va < vb) ? -1 : (va > vb ? 1 : 0);
}

static cas_status_t dual_optimize(cas_solver_t *s) {
    for (int iter = 0; iter < CAS_MAX_PIVOTS; iter++) {
        int32_t leave_idx = -1;
        cas_var_t best_bv = UINT32_MAX;
        for (size_t i = 0; i < s->rows_len; i++) {
            cas_var_t bv = s->rows[i].basic_var;
            if (var_is_restricted(s, bv) && s->rows[i].constant < -CAS_EPS) {
                if (bv < best_bv) {
                    best_bv = bv;
                    leave_idx = (int32_t)i;
                }
            }
        }
        if (leave_idx < 0) return CAS_OK;

        const cas_row_t *r = &s->rows[leave_idx];
        cas_var_t entering = CAS_VAR_NONE;
        double enter_coeff = 0.0;
        for (size_t i = 0; i < r->len; i++) {
            cas_var_t v = r->terms[i].var;
            double c = r->terms[i].coeff;
            if (!var_is_pivotable(s, v) || c <= CAS_EPS) continue;
            if (entering == CAS_VAR_NONE ||
                compare_lex_ratio(s, v, c, entering, enter_coeff) < 0) {
                entering = v;
                enter_coeff = c;
            }
        }
        if (entering == CAS_VAR_NONE) {
            snprintf(s->last_error, sizeof(s->last_error),
                     "dual optimization infeasible at basic var %u (const=%.6f)",
                     r->basic_var, r->constant);
            return CAS_ERR_INFEASIBLE;
        }
        if (!pivot(s, leave_idx, entering, NULL)) return CAS_ERR_NOMEM;
    }
    snprintf(s->last_error, sizeof(s->last_error),
             "dual simplex pivot limit (%d) exceeded", CAS_MAX_PIVOTS);
    return CAS_ERR_CYCLE;
}

/* ---- Snapshot / restore for atomic rollback on Phase-I infeasibility ---- */

typedef struct {
    cas_var_info_t  *vars;
    size_t           vars_len;
    cas_row_t       *rows;
    size_t           rows_len;
    cas_obj_level_t *objs;
    size_t           objs_len;
} cas_snapshot_t;

static bool snapshot_take(const cas_solver_t *s, cas_snapshot_t *snap) {
    memset(snap, 0, sizeof(*snap));
    snap->vars_len = s->vars_len;
    if (s->vars_len > 0) {
        snap->vars = (cas_var_info_t *)malloc(s->vars_len * sizeof(cas_var_info_t));
        if (!snap->vars) return false;
        memcpy(snap->vars, s->vars, s->vars_len * sizeof(cas_var_info_t));
    }
    snap->rows_len = s->rows_len;
    if (s->rows_len > 0) {
        snap->rows = (cas_row_t *)calloc(s->rows_len, sizeof(cas_row_t));
        if (!snap->rows) goto fail;
        for (size_t i = 0; i < s->rows_len; i++) {
            if (!row_copy(&snap->rows[i], &s->rows[i])) goto fail;
        }
    }
    snap->objs_len = s->objs_len;
    if (s->objs_len > 0) {
        snap->objs = (cas_obj_level_t *)calloc(s->objs_len, sizeof(cas_obj_level_t));
        if (!snap->objs) goto fail;
        for (size_t k = 0; k < s->objs_len; k++) {
            snap->objs[k].priority = s->objs[k].priority;
            if (!row_copy(&snap->objs[k].row, &s->objs[k].row)) goto fail;
        }
    }
    return true;
fail:
    free(snap->vars);
    if (snap->rows) {
        for (size_t i = 0; i < snap->rows_len; i++) row_free(&snap->rows[i]);
        free(snap->rows);
    }
    if (snap->objs) {
        for (size_t k = 0; k < snap->objs_len; k++) row_free(&snap->objs[k].row);
        free(snap->objs);
    }
    memset(snap, 0, sizeof(*snap));
    return false;
}

static void snapshot_free(cas_snapshot_t *snap) {
    free(snap->vars);
    if (snap->rows) {
        for (size_t i = 0; i < snap->rows_len; i++) row_free(&snap->rows[i]);
        free(snap->rows);
    }
    if (snap->objs) {
        for (size_t k = 0; k < snap->objs_len; k++) row_free(&snap->objs[k].row);
        free(snap->objs);
    }
    memset(snap, 0, sizeof(*snap));
}

static void snapshot_restore(cas_solver_t *s, cas_snapshot_t *snap) {
    for (size_t i = 0; i < s->rows_len; i++) row_free(&s->rows[i]);
    free(s->rows);
    for (size_t k = 0; k < s->objs_len; k++) row_free(&s->objs[k].row);
    free(s->objs);
    free(s->vars);

    s->vars     = snap->vars;
    s->vars_len = snap->vars_len;
    s->vars_cap = snap->vars_len;
    s->rows     = snap->rows;
    s->rows_len = snap->rows_len;
    s->rows_cap = snap->rows_len;
    s->objs     = snap->objs;
    s->objs_len = snap->objs_len;
    s->objs_cap = snap->objs_len;
    memset(snap, 0, sizeof(*snap));
}

/* ---- Phase-I: add required row with artificial variable ---- */

static cas_status_t add_with_artificial(cas_solver_t *s, const cas_row_t *expr) {
    cas_snapshot_t snap;
    if (!snapshot_take(s, &snap)) return CAS_ERR_NOMEM;

    cas_var_t art = alloc_var(s, CAS_VK_SLACK);
    if (art == CAS_VAR_NONE) {
        snapshot_restore(s, &snap);
        return CAS_ERR_NOMEM;
    }

    cas_row_t arow;
    if (!row_copy(&arow, expr)) {
        snapshot_restore(s, &snap);
        return CAS_ERR_NOMEM;
    }
    if (arow.constant < 0.0) row_negate(&arow);
    arow.basic_var = art;

    cas_row_t aux_obj;
    if (!row_copy(&aux_obj, &arow)) {
        row_free(&arow);
        snapshot_restore(s, &snap);
        return CAS_ERR_NOMEM;
    }
    aux_obj.basic_var = CAS_VAR_NONE;

    int32_t aidx = tableau_add_row(s, &arow);
    row_free(&arow);
    if (aidx < 0) {
        row_free(&aux_obj);
        snapshot_restore(s, &snap);
        return CAS_ERR_NOMEM;
    }

    cas_status_t st = optimize_single(s, &aux_obj);
    row_free(&aux_obj);
    if (st != CAS_OK) {
        snapshot_restore(s, &snap);
        return st;
    }

    double art_val = s->vars[art].is_basic ? s->rows[s->vars[art].row_idx].constant : 0.0;
    if (art_val > CAS_EPS) {
        snprintf(s->last_error, sizeof(s->last_error),
                 "required constraint infeasible (Phase-I residual=%.6f)", art_val);
        snapshot_restore(s, &snap);
        return CAS_ERR_INFEASIBLE;
    }

    /* Drive artificial variable out of the basis if still basic at 0 */
    if (s->vars[art].is_basic) {
        int32_t ri = s->vars[art].row_idx;
        cas_var_t enter = CAS_VAR_NONE;
        for (size_t i = 0; i < s->rows[ri].len; i++) {
            if (var_is_pivotable(s, s->rows[ri].terms[i].var)) {
                enter = s->rows[ri].terms[i].var;
                break;
            }
        }
        if (enter != CAS_VAR_NONE) {
            if (!pivot(s, ri, enter, NULL)) {
                snapshot_restore(s, &snap);
                return CAS_ERR_NOMEM;
            }
        } else {
            /* Redundant 0 == 0 row */
            tableau_delete_row(s, ri);
        }
    }

    /* Erase artificial variable from every row and objective */
    for (size_t i = 0; i < s->rows_len; i++) {
        row_remove_var(&s->rows[i], art);
    }
    for (size_t k = 0; k < s->objs_len; k++) {
        row_remove_var(&s->objs[k].row, art);
    }
    s->vars[art].alive = false;

    snapshot_free(&snap);
    return CAS_OK;
}

/* ---- Constraint record management ---- */

static cas_cinfo_t *find_cinfo(cas_solver_t *s, cas_constraint_t cid) {
    for (size_t i = 0; i < s->cons_len; i++) {
        if (s->cons[i].active && s->cons[i].id == cid) return &s->cons[i];
    }
    return NULL;
}

static cas_cinfo_t *alloc_cinfo(cas_solver_t *s) {
    for (size_t i = 0; i < s->cons_len; i++) {
        if (!s->cons[i].active) return &s->cons[i];
    }
    if (s->cons_len == s->cons_cap) {
        size_t ncap = s->cons_cap ? s->cons_cap * 2 : 16;
        cas_cinfo_t *nc = (cas_cinfo_t *)realloc(s->cons, ncap * sizeof(cas_cinfo_t));
        if (!nc) return NULL;
        s->cons = nc;
        s->cons_cap = ncap;
    }
    cas_cinfo_t *slot = &s->cons[s->cons_len++];
    memset(slot, 0, sizeof(*slot));
    return slot;
}

/* ---- Public API ---- */

cas_solver_t *cas_solver_create(void) {
    cas_solver_t *s = (cas_solver_t *)calloc(1, sizeof(cas_solver_t));
    if (!s) return NULL;
    s->next_cid = 1;
    return s;
}

void cas_solver_reset(cas_solver_t *s) {
    if (!s) return;
    for (size_t i = 0; i < s->rows_len; i++) row_free(&s->rows[i]);
    free(s->rows);
    for (size_t k = 0; k < s->objs_len; k++) row_free(&s->objs[k].row);
    free(s->objs);
    for (size_t i = 0; i < s->cons_len; i++) free(s->cons[i].orig_terms);
    free(s->cons);
    free(s->vars);
    free(s->edits);
    memset(s, 0, sizeof(*s));
    s->next_cid = 1;
}

void cas_solver_destroy(cas_solver_t *s) {
    if (!s) return;
    cas_solver_reset(s);
    free(s);
}

cas_var_t cas_var_create(cas_solver_t *s) {
    if (!s) return CAS_VAR_NONE;
    return alloc_var(s, CAS_VK_EXTERNAL);
}

bool cas_var_exists(const cas_solver_t *s, cas_var_t v) {
    return s && v > 0 && v < s->vars_len && s->vars[v].alive;
}

double cas_var_value(const cas_solver_t *s, cas_var_t v) {
    if (!cas_var_exists(s, v)) return 0.0;
    if (!s->vars[v].is_basic) return 0.0;
    double val = s->rows[s->vars[v].row_idx].constant;
    return (fabs(val) <= CAS_ZERO_TOL) ? 0.0 : val;
}

static cas_status_t add_constraint_internal(cas_solver_t *s,
                                            const cas_term_t *terms,
                                            size_t num_terms,
                                            double constant,
                                            cas_rel_t rel,
                                            float priority,
                                            cas_constraint_t reuse_cid,
                                            cas_constraint_t *out_id) {
    if (!s || priority <= 0.0f) return CAS_ERR_INVALID;
    if (priority > CAS_PRIORITY_REQUIRED) priority = CAS_PRIORITY_REQUIRED;
    bool required = (priority >= CAS_PRIORITY_REQUIRED);

    /* Build substituted expression: expr {==, >=} 0 */
    cas_row_t expr;
    row_init(&expr, CAS_VAR_NONE, constant);
    double sign = (rel == CAS_LEQ) ? -1.0 : 1.0;
    expr.constant *= sign;
    if (fabs(expr.constant) <= CAS_ZERO_TOL) expr.constant = 0.0;

    for (size_t i = 0; i < num_terms; i++) {
        cas_var_t v = terms[i].var;
        if (!cas_var_exists(s, v)) {
            row_free(&expr);
            return CAS_ERR_INVALID;
        }
        double c = terms[i].coeff * sign;
        if (s->vars[v].is_basic) {
            if (!row_add_row(&expr, &s->rows[s->vars[v].row_idx], c)) {
                row_free(&expr);
                return CAS_ERR_NOMEM;
            }
        } else {
            if (!row_add_term(&expr, v, c)) {
                row_free(&expr);
                return CAS_ERR_NOMEM;
            }
        }
    }

    cas_rel_t norm_rel = (rel == CAS_LEQ) ? CAS_GEQ : rel;
    cas_var_t marker = CAS_VAR_NONE;
    cas_var_t err1 = CAS_VAR_NONE;
    cas_var_t err2 = CAS_VAR_NONE;

    if (norm_rel == CAS_GEQ) {
        marker = alloc_var(s, CAS_VK_SLACK);
        if (marker == CAS_VAR_NONE) { row_free(&expr); return CAS_ERR_NOMEM; }
        row_add_term(&expr, marker, -1.0);
        if (!required) {
            err1 = alloc_var(s, CAS_VK_SLACK);
            if (err1 == CAS_VAR_NONE) { row_free(&expr); return CAS_ERR_NOMEM; }
            row_add_term(&expr, err1, 1.0);
        }
    } else {
        if (required) {
            marker = alloc_var(s, CAS_VK_DUMMY);
            if (marker == CAS_VAR_NONE) { row_free(&expr); return CAS_ERR_NOMEM; }
            row_add_term(&expr, marker, 1.0);
        } else {
            err1 = alloc_var(s, CAS_VK_SLACK);
            err2 = alloc_var(s, CAS_VK_SLACK);
            if (err1 == CAS_VAR_NONE || err2 == CAS_VAR_NONE) {
                row_free(&expr);
                return CAS_ERR_NOMEM;
            }
            marker = err1;
            row_add_term(&expr, err1, -1.0);
            row_add_term(&expr, err2,  1.0);
        }
    }

    /* Choose subject */
    cas_var_t subject = CAS_VAR_NONE;
    for (size_t i = 0; i < expr.len; i++) {
        if (var_is_external(s, expr.terms[i].var)) {
            subject = expr.terms[i].var;
            break;
        }
    }

    bool used_phase1 = false;
    if (subject == CAS_VAR_NONE) {
        if (norm_rel == CAS_GEQ) {
            if (expr.constant >= -CAS_EPS) {
                subject = marker;
            } else if (!required) {
                subject = err1;
            } else {
                used_phase1 = true;
            }
        } else {
            if (!required) {
                subject = (expr.constant >= 0.0) ? err1 : err2;
            } else {
                /* Required equality with no external var: check for any slack */
                bool has_slack = false;
                for (size_t i = 0; i < expr.len; i++) {
                    if (var_is_pivotable(s, expr.terms[i].var)) {
                        has_slack = true;
                        break;
                    }
                }
                if (!has_slack) {
                    if (fabs(expr.constant) > CAS_EPS) {
                        snprintf(s->last_error, sizeof(s->last_error),
                                 "required equality infeasible (constant=%.6f != 0)",
                                 expr.constant);
                        row_free(&expr);
                        return CAS_ERR_INFEASIBLE;
                    }
                    subject = marker;
                } else {
                    used_phase1 = true;
                }
            }
        }
    }

    cas_status_t st = CAS_OK;
    if (used_phase1) {
        st = add_with_artificial(s, &expr);
        row_free(&expr);
        if (st != CAS_OK) return st;
    } else {
        if (!row_solve_for_var(&expr, subject)) {
            row_free(&expr);
            return CAS_ERR_INVALID;
        }
        int32_t ridx = tableau_add_row(s, &expr);
        row_free(&expr);
        if (ridx < 0) return CAS_ERR_NOMEM;
        if (!substitute_out_all(s, subject, &s->rows[ridx], ridx)) {
            return CAS_ERR_NOMEM;
        }
    }

    /* Add soft error terms to lexicographic objective */
    if (!required) {
        if (err1 != CAS_VAR_NONE && !obj_add_var_term(s, priority, err1, 1.0)) {
            return CAS_ERR_NOMEM;
        }
        if (err2 != CAS_VAR_NONE && !obj_add_var_term(s, priority, err2, 1.0)) {
            return CAS_ERR_NOMEM;
        }
    }

    st = cas_optimize(s);
    if (st != CAS_OK) return st;

    cas_cinfo_t *ci = reuse_cid ? find_cinfo(s, reuse_cid) : alloc_cinfo(s);
    if (!ci) return CAS_ERR_NOMEM;
    free(ci->orig_terms);
    ci->id            = reuse_cid ? reuse_cid : s->next_cid++;
    ci->active        = true;
    ci->rel           = rel;
    ci->priority      = priority;
    ci->marker        = marker;
    ci->err1          = err1;
    ci->err2          = err2;
    ci->orig_constant = constant;
    ci->orig_len      = num_terms;
    ci->orig_terms    = NULL;
    if (num_terms > 0) {
        ci->orig_terms = (cas_term_t *)malloc(num_terms * sizeof(cas_term_t));
        if (!ci->orig_terms) return CAS_ERR_NOMEM;
        memcpy(ci->orig_terms, terms, num_terms * sizeof(cas_term_t));
    }
    if (out_id) *out_id = ci->id;
    return CAS_OK;
}

cas_status_t cas_add_constraint(cas_solver_t *s,
                                const cas_term_t *terms,
                                size_t num_terms,
                                double constant,
                                cas_rel_t rel,
                                float priority,
                                cas_constraint_t *out_id) {
    return add_constraint_internal(s, terms, num_terms, constant, rel, priority,
                                   CAS_CONSTRAINT_NONE, out_id);
}

static cas_status_t remove_marker_from_tableau(cas_solver_t *s, cas_cinfo_t *ci) {
    /* 1. Remove soft error terms from lexicographic objective */
    if (ci->priority < CAS_PRIORITY_REQUIRED) {
        if (ci->err1 != CAS_VAR_NONE) obj_add_var_term(s, ci->priority, ci->err1, -1.0);
        if (ci->err2 != CAS_VAR_NONE) obj_add_var_term(s, ci->priority, ci->err2, -1.0);
    }

    /* 2. If marker is not basic, pivot it into the basis */
    cas_var_t m = ci->marker;
    if (m != CAS_VAR_NONE && !s->vars[m].is_basic) {
        int32_t leave_idx = -1;
        double min_ratio = HUGE_VAL;
        cas_var_t best_bv = UINT32_MAX;

        /* Prefer restricted row with coeff(m) < 0 minimizing -const/coeff */
        for (size_t i = 0; i < s->rows_len; i++) {
            cas_var_t bv = s->rows[i].basic_var;
            if (!var_is_restricted(s, bv)) continue;
            double c = row_get_coeff(&s->rows[i], m);
            if (c < -CAS_EPS) {
                double ratio = -s->rows[i].constant / c;
                if (ratio < min_ratio - CAS_EPS ||
                    (fabs(ratio - min_ratio) <= CAS_EPS && bv < best_bv)) {
                    min_ratio = ratio;
                    leave_idx = (int32_t)i;
                    best_bv = bv;
                }
            }
        }
        /* Next: restricted row with coeff(m) > 0 minimizing const/coeff */
        if (leave_idx < 0) {
            for (size_t i = 0; i < s->rows_len; i++) {
                cas_var_t bv = s->rows[i].basic_var;
                if (!var_is_restricted(s, bv)) continue;
                double c = row_get_coeff(&s->rows[i], m);
                if (c > CAS_EPS) {
                    double ratio = s->rows[i].constant / c;
                    if (ratio < min_ratio - CAS_EPS ||
                        (fabs(ratio - min_ratio) <= CAS_EPS && bv < best_bv)) {
                        min_ratio = ratio;
                        leave_idx = (int32_t)i;
                        best_bv = bv;
                    }
                }
            }
        }
        /* Finally: any external row containing m */
        if (leave_idx < 0) {
            for (size_t i = 0; i < s->rows_len; i++) {
                if (fabs(row_get_coeff(&s->rows[i], m)) > CAS_EPS) {
                    leave_idx = (int32_t)i;
                    break;
                }
            }
        }
        if (leave_idx >= 0) {
            if (!pivot(s, leave_idx, m, NULL)) return CAS_ERR_NOMEM;
        }
    }

    /* 3. Delete marker's basic row */
    if (m != CAS_VAR_NONE && s->vars[m].is_basic) {
        tableau_delete_row(s, s->vars[m].row_idx);
    }

    /* Restore feasibility if a positive-coeff restricted pivot occurred */
    cas_status_t st = dual_optimize(s);
    if (st != CAS_OK) return st;
    return cas_optimize(s);
}

cas_status_t cas_remove_constraint(cas_solver_t *s, cas_constraint_t cid) {
    if (!s || cid == CAS_CONSTRAINT_NONE) return CAS_ERR_INVALID;
    cas_cinfo_t *ci = find_cinfo(s, cid);
    if (!ci) return CAS_ERR_NOT_FOUND;

    cas_status_t st = remove_marker_from_tableau(s, ci);
    free(ci->orig_terms);
    ci->orig_terms = NULL;
    ci->orig_len = 0;
    ci->active = false;
    return st;
}

cas_status_t cas_update_constant(cas_solver_t *s,
                                 cas_constraint_t cid,
                                 double new_constant) {
    if (!s || cid == CAS_CONSTRAINT_NONE) return CAS_ERR_INVALID;
    cas_cinfo_t *ci = find_cinfo(s, cid);
    if (!ci) return CAS_ERR_NOT_FOUND;

    double delta_orig = new_constant - ci->orig_constant;
    if (fabs(delta_orig) <= CAS_ZERO_TOL) return CAS_OK;

    /* Fast in-place dual-simplex delta for soft equality constraints */
    if (ci->rel == CAS_EQ && ci->priority < CAS_PRIORITY_REQUIRED &&
        ci->err1 != CAS_VAR_NONE && ci->err2 != CAS_VAR_NONE) {
        /*
         * Equation: expr + orig_constant - err1 + err2 = 0.
         * Increasing orig_constant by +d shifts: err1_new = err1 + d, err2_new = err2 - d.
         */
        double d = delta_orig;
        if (s->vars[ci->err1].is_basic) {
            s->rows[s->vars[ci->err1].row_idx].constant += d;
        } else if (s->vars[ci->err2].is_basic) {
            s->rows[s->vars[ci->err2].row_idx].constant -= d;
        } else {
            for (size_t i = 0; i < s->rows_len; i++) {
                double c = row_get_coeff(&s->rows[i], ci->err1);
                if (fabs(c) > CAS_ZERO_TOL) {
                    s->rows[i].constant -= c * d;
                }
            }
        }
        ci->orig_constant = new_constant;
        cas_status_t st = dual_optimize(s);
        if (st != CAS_OK) return st;
        return cas_optimize(s);
    }

    /* General path (required or inequality): atomic snapshot + remove + re-add */
    cas_snapshot_t snap;
    if (!snapshot_take(s, &snap)) return CAS_ERR_NOMEM;

    double saved_const = ci->orig_constant;
    cas_term_t *terms_copy = NULL;
    size_t nterms = ci->orig_len;
    if (nterms > 0) {
        terms_copy = (cas_term_t *)malloc(nterms * sizeof(cas_term_t));
        if (!terms_copy) { snapshot_free(&snap); return CAS_ERR_NOMEM; }
        memcpy(terms_copy, ci->orig_terms, nterms * sizeof(cas_term_t));
    }
    cas_rel_t rel = ci->rel;
    float prio = ci->priority;

    cas_status_t st = remove_marker_from_tableau(s, ci);
    if (st == CAS_OK) {
        st = add_constraint_internal(s, terms_copy, nterms, new_constant,
                                     rel, prio, cid, NULL);
    }
    free(terms_copy);
    if (st != CAS_OK) {
        snapshot_restore(s, &snap);
        ci = find_cinfo(s, cid);
        if (ci) ci->orig_constant = saved_const;
        return st;
    }
    snapshot_free(&snap);
    return CAS_OK;
}

cas_status_t cas_add_edit_var(cas_solver_t *s, cas_var_t v, float priority) {
    if (!s || !cas_var_exists(s, v) || priority <= 0.0f) return CAS_ERR_INVALID;
    if (priority >= CAS_PRIORITY_REQUIRED) priority = CAS_PRIORITY_REQUIRED - 1.0f;

    for (size_t i = 0; i < s->edits_len; i++) {
        if (s->edits[i].var == v) return CAS_OK;
    }

    double cur = cas_var_value(s, v);
    cas_term_t t = { v, 1.0 };
    cas_constraint_t cid = CAS_CONSTRAINT_NONE;
    cas_status_t st = cas_add_constraint(s, &t, 1, -cur, CAS_EQ, priority, &cid);
    if (st != CAS_OK) return st;

    if (s->edits_len == s->edits_cap) {
        size_t ncap = s->edits_cap ? s->edits_cap * 2 : 8;
        cas_edit_t *ne = (cas_edit_t *)realloc(s->edits, ncap * sizeof(cas_edit_t));
        if (!ne) {
            cas_remove_constraint(s, cid);
            return CAS_ERR_NOMEM;
        }
        s->edits = ne;
        s->edits_cap = ncap;
    }
    s->edits[s->edits_len].var        = v;
    s->edits[s->edits_len].cid        = cid;
    s->edits[s->edits_len].prev_value = cur;
    s->edits[s->edits_len].priority   = priority;
    s->edits_len++;
    return CAS_OK;
}

cas_status_t cas_suggest_value(cas_solver_t *s, cas_var_t v, double value) {
    if (!s || !cas_var_exists(s, v)) return CAS_ERR_INVALID;
    for (size_t i = 0; i < s->edits_len; i++) {
        if (s->edits[i].var == v) {
            /* Edit constraint is: 1*v + (-value) == 0 */
            cas_status_t st = cas_update_constant(s, s->edits[i].cid, -value);
            if (st == CAS_OK) s->edits[i].prev_value = value;
            return st;
        }
    }
    return CAS_ERR_NOT_FOUND;
}

cas_status_t cas_remove_edit_var(cas_solver_t *s, cas_var_t v) {
    if (!s) return CAS_ERR_INVALID;
    for (size_t i = 0; i < s->edits_len; i++) {
        if (s->edits[i].var == v) {
            cas_constraint_t cid = s->edits[i].cid;
            memmove(&s->edits[i], &s->edits[i + 1],
                    (s->edits_len - i - 1) * sizeof(cas_edit_t));
            s->edits_len--;
            return cas_remove_constraint(s, cid);
        }
    }
    return CAS_ERR_NOT_FOUND;
}

cas_status_t cas_add_stay(cas_solver_t *s,
                          cas_var_t v,
                          float priority,
                          cas_constraint_t *out_id) {
    if (!s || !cas_var_exists(s, v) || priority <= 0.0f) return CAS_ERR_INVALID;
    if (priority >= CAS_PRIORITY_REQUIRED) priority = CAS_PRIORITY_REQUIRED - 1.0f;
    double cur = cas_var_value(s, v);
    cas_term_t t = { v, 1.0 };
    return cas_add_constraint(s, &t, 1, -cur, CAS_EQ, priority, out_id);
}

uint64_t cas_pivot_count(const cas_solver_t *s) {
    return s ? s->pivot_count : 0;
}

size_t cas_constraint_count(const cas_solver_t *s) {
    if (!s) return 0;
    size_t n = 0;
    for (size_t i = 0; i < s->cons_len; i++) {
        if (s->cons[i].active) n++;
    }
    return n;
}

const char *cas_last_error(const cas_solver_t *s) {
    return (s && s->last_error[0]) ? s->last_error : "";
}
