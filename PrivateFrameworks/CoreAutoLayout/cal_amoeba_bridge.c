/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cal_amoeba_bridge.c -- Thin C bridge wrapping upstream starwing/amoeba
 * (MIT, AM_USE_DOUBLE) for EdenOS PrivateFrameworks/CoreAutoLayout.
 *
 * Replaces the hand-rolled cassowary.c solver with amoeba's incremental
 * dual-simplex solver + per-edit suggest row cache, zero C++/libc++ dependency.
 */

#define AM_USE_DOUBLE
#define AM_IMPLEMENTATION
#define AM_STATIC_API
#include "../../Libraries/amoeba/amoeba.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAL_ZERO_TOL          1e-9
#define CAL_PRIORITY_REQUIRED 1000.0f
#define CAL_VAR_NONE          0u
#define CAL_CONSTRAINT_NONE   0u

#define CAL_VAR_SLAB_SHIFT    8u
#define CAL_VAR_SLAB_SIZE     (1u << CAL_VAR_SLAB_SHIFT)
#define CAL_VAR_SLAB_MASK     (CAL_VAR_SLAB_SIZE - 1u)

typedef uint32_t cal_var_t;
typedef uint32_t cal_constraint_t;

typedef enum {
    CAL_OK = 0,
    CAL_ERR_UNSATISFIABLE = 1,
    CAL_ERR_UNBOUNDED = 2,
    CAL_ERR_INVALID = 3,
    CAL_ERR_NOMEM = 4
} cal_status_t;

typedef enum {
    CAL_LEQ = -1,
    CAL_EQ  =  0,
    CAL_GEQ =  1
} cal_rel_t;

typedef struct {
    cal_var_t var;
    double    coeff;
} cal_term_t;

typedef struct cal_var_slab {
    am_Num values[CAL_VAR_SLAB_SIZE];
    am_Id  am_ids[CAL_VAR_SLAB_SIZE];
    uint8_t alive[CAL_VAR_SLAB_SIZE];
} cal_var_slab_t;

typedef struct cal_cons_slot {
    am_Constraint *am_cons;
    double         constant; /* original LHS constant C in (sum a_i x_i + C {<=,==,>=} 0) */
    cal_rel_t      rel;
    float          priority;
    uint8_t        alive;
} cal_cons_slot_t;

typedef struct cal_solver {
    am_Solver       *am;
    cal_var_slab_t **slabs;
    uint32_t         slab_count;
    uint32_t         slab_cap;
    uint32_t         var_count; /* 1-based handles: handle i -> index i-1 */

    cal_cons_slot_t *cons;
    uint32_t         cons_cap;
    uint32_t         cons_live;

    uint64_t         op_count;
    uint8_t          vars_dirty;
    char             last_error[256];
} cal_solver_t;

static am_Num cal_priority_to_strength(float priority) {
    if (priority >= CAL_PRIORITY_REQUIRED) {
        return AM_REQUIRED;
    }
    if (priority <= 0.0f) {
        return (am_Num)1.0;
    }
    /* Map (0, 1000) -> (1.0, AM_STRONG=1e6) exponentially:
     *   50  (FittingSizeCompression) -> ~2.0
     *   250 (DefaultLow)             -> ~31.6
     *   500 (WindowSizeStayPut)      -> 1,000.0 (AM_MEDIUM)
     *   750 (DefaultHigh)            -> ~31,623
     *   999                          -> ~986,280 (< AM_STRONG)
     */
    double s = pow(10.0, 0.006 * (double)priority);
    if (s < 1.0) s = 1.0;
    if (s >= (double)AM_STRONG) s = (double)AM_STRONG - 1.0;
    return (am_Num)s;
}

static am_Num cal_edit_priority_to_strength(float priority) {
    if (priority >= 999.0f) {
        return AM_STRONG;
    }
    return cal_priority_to_strength(priority);
}

static int cal_rel_to_am(cal_rel_t rel) {
    switch (rel) {
        case CAL_LEQ: return AM_LESSEQUAL;
        case CAL_GEQ: return AM_GREATEREQUAL;
        case CAL_EQ:
        default:      return AM_EQUAL;
    }
}

static inline int cal_var_lookup(const cal_solver_t *s, cal_var_t v,
                                 cal_var_slab_t **out_slab, uint32_t *out_off) {
    if (!s || v == CAL_VAR_NONE || v > s->var_count) return 0;
    uint32_t idx = v - 1u;
    uint32_t si = idx >> CAL_VAR_SLAB_SHIFT;
    uint32_t off = idx & CAL_VAR_SLAB_MASK;
    if (si >= s->slab_count || !s->slabs[si]->alive[off]) return 0;
    if (out_slab) *out_slab = s->slabs[si];
    if (out_off)  *out_off = off;
    return 1;
}

static void cal_set_error(cal_solver_t *s, const char *msg) {
    if (!s) return;
    if (!msg) {
        s->last_error[0] = '\0';
        return;
    }
    snprintf(s->last_error, sizeof(s->last_error), "%s", msg);
}

cal_solver_t *cal_solver_create(void) {
    cal_solver_t *s = (cal_solver_t *)calloc(1, sizeof(cal_solver_t));
    if (!s) return NULL;
    s->am = am_newsolver(NULL, NULL);
    if (!s->am) {
        free(s);
        return NULL;
    }
    am_autoupdate(s->am, 0);
    return s;
}

void cal_solver_destroy(cal_solver_t *s) {
    if (!s) return;
    if (s->am) {
        am_delsolver(s->am);
        s->am = NULL;
    }
    if (s->slabs) {
        for (uint32_t i = 0; i < s->slab_count; i++) {
            free(s->slabs[i]);
        }
        free(s->slabs);
    }
    free(s->cons);
    free(s);
}

void cal_solver_reset(cal_solver_t *s) {
    if (!s) return;
    if (s->am) {
        am_delsolver(s->am);
    }
    s->am = am_newsolver(NULL, NULL);
    if (s->am) am_autoupdate(s->am, 0);

    if (s->slabs) {
        for (uint32_t i = 0; i < s->slab_count; i++) {
            free(s->slabs[i]);
        }
        s->slab_count = 0;
    }
    s->var_count = 0;
    if (s->cons) {
        memset(s->cons, 0, s->cons_cap * sizeof(cal_cons_slot_t));
    }
    s->cons_live = 0;
    s->op_count = 0;
    s->vars_dirty = 0;
    s->last_error[0] = '\0';
}

cal_var_t cal_var_create(cal_solver_t *s) {
    if (!s || !s->am) return CAL_VAR_NONE;
    uint32_t idx = s->var_count;
    uint32_t si = idx >> CAL_VAR_SLAB_SHIFT;
    uint32_t off = idx & CAL_VAR_SLAB_MASK;

    if (si >= s->slab_count) {
        if (s->slab_count >= s->slab_cap) {
            uint32_t ncap = s->slab_cap ? s->slab_cap * 2u : 8u;
            cal_var_slab_t **ns = (cal_var_slab_t **)realloc(
                s->slabs, ncap * sizeof(cal_var_slab_t *));
            if (!ns) return CAL_VAR_NONE;
            s->slabs = ns;
            s->slab_cap = ncap;
        }
        cal_var_slab_t *slab = (cal_var_slab_t *)calloc(1, sizeof(cal_var_slab_t));
        if (!slab) return CAL_VAR_NONE;
        s->slabs[s->slab_count++] = slab;
    }

    cal_var_slab_t *slab = s->slabs[si];
    slab->values[off] = 0.0;
    am_Id id = am_newvariable(s->am, &slab->values[off]);
    if (id == 0) return CAL_VAR_NONE;
    slab->am_ids[off] = id;
    slab->alive[off] = 1;
    s->var_count++;
    return idx + 1u;
}

int cal_var_exists(const cal_solver_t *s, cal_var_t v) {
    return cal_var_lookup(s, v, NULL, NULL);
}

double cal_var_value(cal_solver_t *s, cal_var_t v) {
    cal_var_slab_t *slab = NULL;
    uint32_t off = 0;
    if (!cal_var_lookup(s, v, &slab, &off)) return 0.0;
    if (s->vars_dirty) {
        am_updatevars(s->am);
        s->vars_dirty = 0;
    }
    double val = (double)slab->values[off];
    if (fabs(val) < 1e-12) val = 0.0;
    return val;
}

static cal_constraint_t cal_alloc_cons_slot(cal_solver_t *s) {
    for (uint32_t i = 1; i < s->cons_cap; i++) {
        if (!s->cons[i].alive) return i;
    }
    uint32_t old_cap = s->cons_cap;
    uint32_t new_cap = old_cap ? old_cap * 2u : 64u;
    cal_cons_slot_t *nc = (cal_cons_slot_t *)realloc(
        s->cons, new_cap * sizeof(cal_cons_slot_t));
    if (!nc) return CAL_CONSTRAINT_NONE;
    memset(nc + old_cap, 0, (new_cap - old_cap) * sizeof(cal_cons_slot_t));
    s->cons = nc;
    s->cons_cap = new_cap;
    return old_cap ? old_cap : 1u;
}

cal_status_t cal_add_constraint(cal_solver_t *s,
                                const cal_term_t *terms,
                                size_t term_count,
                                double constant,
                                cal_rel_t rel,
                                float priority,
                                cal_constraint_t *out_cid) {
    if (!s || !s->am) return CAL_ERR_INVALID;
    if (priority <= 0.0f) return CAL_ERR_INVALID;

    /* Handle degenerate zero-variable constraints directly */
    size_t non_zero = 0;
    for (size_t i = 0; i < term_count; i++) {
        if (terms[i].var != CAL_VAR_NONE && fabs(terms[i].coeff) > CAL_ZERO_TOL) {
            non_zero++;
        }
    }
    if (non_zero == 0) {
        int sat = 0;
        if (rel == CAL_EQ)       sat = (fabs(constant) <= 1e-6);
        else if (rel == CAL_LEQ) sat = (constant <= 1e-6);
        else                     sat = (constant >= -1e-6);
        if (!sat && priority >= CAL_PRIORITY_REQUIRED) {
            cal_set_error(s, "unsatisfiable constant constraint");
            return CAL_ERR_UNSATISFIABLE;
        }
        cal_constraint_t cid = cal_alloc_cons_slot(s);
        if (cid == CAL_CONSTRAINT_NONE) return CAL_ERR_NOMEM;
        s->cons[cid].am_cons = NULL;
        s->cons[cid].constant = constant;
        s->cons[cid].rel = rel;
        s->cons[cid].priority = priority;
        s->cons[cid].alive = 1;
        s->cons_live++;
        if (out_cid) *out_cid = cid;
        return CAL_OK;
    }

    am_Num strength = cal_priority_to_strength(priority);
    am_Constraint *c = am_newconstraint(s->am, strength);
    if (!c) {
        cal_set_error(s, "amoeba: failed to allocate constraint");
        return CAL_ERR_NOMEM;
    }

    /* Add LHS terms and constant BEFORE am_setrelation:
     *   sum(a_i * x_i) + constant {<=, ==, >=} 0
     */
    for (size_t i = 0; i < term_count; i++) {
        if (terms[i].var == CAL_VAR_NONE || fabs(terms[i].coeff) <= CAL_ZERO_TOL) continue;
        cal_var_slab_t *slab = NULL;
        uint32_t off = 0;
        if (!cal_var_lookup(s, terms[i].var, &slab, &off)) {
            am_delconstraint(c);
            cal_set_error(s, "invalid variable handle");
            return CAL_ERR_INVALID;
        }
        int r = am_addterm(c, slab->am_ids[off], (am_Num)terms[i].coeff);
        if (r != AM_OK) {
            am_delconstraint(c);
            cal_set_error(s, "amoeba: am_addterm failed");
            return CAL_ERR_INVALID;
        }
    }
    if (fabs(constant) > CAL_ZERO_TOL) {
        am_addconstant(c, (am_Num)constant);
    }
    am_setrelation(c, cal_rel_to_am(rel));

    int r = am_add(c);
    if (r != AM_OK) {
        /* Atomic rollback: amoeba did not install c into the tableau; delete c
         * and refresh variable values so prior solved state is completely intact. */
        am_delconstraint(c);
        am_updatevars(s->am);
        s->vars_dirty = 0;
        if (r == AM_UNSATISFIED) {
            cal_set_error(s, "amoeba: AM_UNSATISFIED (required constraint infeasible)");
            return CAL_ERR_UNSATISFIABLE;
        } else if (r == AM_UNBOUND) {
            cal_set_error(s, "amoeba: AM_UNBOUND (required constraints conflict)");
            return CAL_ERR_UNSATISFIABLE;
        }
        cal_set_error(s, "amoeba: am_add failed");
        return CAL_ERR_INVALID;
    }

    cal_constraint_t cid = cal_alloc_cons_slot(s);
    if (cid == CAL_CONSTRAINT_NONE) {
        am_remove(c);
        am_delconstraint(c);
        return CAL_ERR_NOMEM;
    }
    s->cons[cid].am_cons = c;
    s->cons[cid].constant = constant;
    s->cons[cid].rel = rel;
    s->cons[cid].priority = priority;
    s->cons[cid].alive = 1;
    s->cons_live++;
    s->op_count++;
    s->vars_dirty = 1;
    if (out_cid) *out_cid = cid;
    return CAL_OK;
}

cal_status_t cal_remove_constraint(cal_solver_t *s, cal_constraint_t cid) {
    if (!s || !s->am || cid == CAL_CONSTRAINT_NONE || cid >= s->cons_cap) {
        return CAL_ERR_INVALID;
    }
    if (!s->cons[cid].alive) return CAL_ERR_INVALID;
    if (s->cons[cid].am_cons) {
        am_remove(s->cons[cid].am_cons);
        am_delconstraint(s->cons[cid].am_cons);
        s->cons[cid].am_cons = NULL;
    }
    s->cons[cid].alive = 0;
    if (s->cons_live > 0) s->cons_live--;
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_update_constant(cal_solver_t *s, cal_constraint_t cid, double new_constant) {
    if (!s || !s->am || cid == CAL_CONSTRAINT_NONE || cid >= s->cons_cap) {
        return CAL_ERR_INVALID;
    }
    cal_cons_slot_t *slot = &s->cons[cid];
    if (!slot->alive) return CAL_ERR_INVALID;
    double delta = new_constant - slot->constant;
    if (fabs(delta) <= CAL_ZERO_TOL) return CAL_OK;

    if (!slot->am_cons) {
        int sat = 0;
        if (slot->rel == CAL_EQ)       sat = (fabs(new_constant) <= 1e-6);
        else if (slot->rel == CAL_LEQ) sat = (new_constant <= 1e-6);
        else                           sat = (new_constant >= -1e-6);
        if (!sat && slot->priority >= CAL_PRIORITY_REQUIRED) {
            cal_set_error(s, "unsatisfiable constant constraint update");
            return CAL_ERR_UNSATISFIABLE;
        }
        slot->constant = new_constant;
        return CAL_OK;
    }

    am_remove(slot->am_cons);
    /* Post-setrelation am_addconstant adds to RHS; LHS + C = 0 => RHS = -C */
    am_addconstant(slot->am_cons, (am_Num)(-delta));
    int r = am_add(slot->am_cons);
    if (r != AM_OK) {
        /* Roll back to previous constant */
        am_addconstant(slot->am_cons, (am_Num)delta);
        (void)am_add(slot->am_cons);
        am_updatevars(s->am);
        s->vars_dirty = 0;
        cal_set_error(s, "amoeba: constant update caused unsatisfiability");
        return CAL_ERR_UNSATISFIABLE;
    }
    slot->constant = new_constant;
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_set_priority(cal_solver_t *s, cal_constraint_t cid, float new_priority) {
    if (!s || !s->am || cid == CAL_CONSTRAINT_NONE || cid >= s->cons_cap) {
        return CAL_ERR_INVALID;
    }
    if (new_priority <= 0.0f || new_priority > CAL_PRIORITY_REQUIRED) {
        return CAL_ERR_INVALID;
    }
    cal_cons_slot_t *slot = &s->cons[cid];
    if (!slot->alive) return CAL_ERR_INVALID;
    if (fabsf(slot->priority - new_priority) <= 1e-6f) return CAL_OK;

    if (!slot->am_cons) {
        if (new_priority >= CAL_PRIORITY_REQUIRED) {
            int sat = 0;
            if (slot->rel == CAL_EQ)       sat = (fabs(slot->constant) <= 1e-6);
            else if (slot->rel == CAL_LEQ) sat = (slot->constant <= 1e-6);
            else                           sat = (slot->constant >= -1e-6);
            if (!sat) {
                cal_set_error(s, "unsatisfiable constant constraint priority change");
                return CAL_ERR_UNSATISFIABLE;
            }
        }
        slot->priority = new_priority;
        return CAL_OK;
    }

    am_Num strength = cal_priority_to_strength(new_priority);
    int r = am_setstrength(slot->am_cons, strength);
    if (r != AM_OK) {
        am_updatevars(s->am);
        s->vars_dirty = 0;
        cal_set_error(s, "amoeba: priority update failed");
        return (r == AM_UNSATISFIED || r == AM_UNBOUND) ? CAL_ERR_UNSATISFIABLE : CAL_ERR_INVALID;
    }
    slot->priority = new_priority;
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_add_edit_var(cal_solver_t *s, cal_var_t v, float priority) {
    cal_var_slab_t *slab = NULL;
    uint32_t off = 0;
    if (!cal_var_lookup(s, v, &slab, &off)) return CAL_ERR_INVALID;
    am_Num strength = cal_edit_priority_to_strength(priority);
    int r = am_addedit(s->am, slab->am_ids[off], strength);
    if (r != AM_OK) {
        cal_set_error(s, "amoeba: am_addedit failed");
        return CAL_ERR_INVALID;
    }
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_suggest_value(cal_solver_t *s, cal_var_t v, double value) {
    cal_var_slab_t *slab = NULL;
    uint32_t off = 0;
    if (!cal_var_lookup(s, v, &slab, &off)) return CAL_ERR_INVALID;
    am_suggest(s->am, slab->am_ids[off], (am_Num)value);
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_remove_edit_var(cal_solver_t *s, cal_var_t v) {
    cal_var_slab_t *slab = NULL;
    uint32_t off = 0;
    if (!cal_var_lookup(s, v, &slab, &off)) return CAL_ERR_INVALID;
    am_deledit(s->am, slab->am_ids[off]);
    s->op_count++;
    s->vars_dirty = 1;
    return CAL_OK;
}

cal_status_t cal_add_stay(cal_solver_t *s, cal_var_t v, float priority, cal_constraint_t *out_cid) {
    double cur = cal_var_value(s, v);
    cal_term_t t = { v, 1.0 };
    return cal_add_constraint(s, &t, 1, -cur, CAL_EQ, priority, out_cid);
}

cal_status_t cal_optimize(cal_solver_t *s) {
    if (!s || !s->am) return CAL_ERR_INVALID;
    am_updatevars(s->am);
    s->vars_dirty = 0;
    return CAL_OK;
}

uint64_t cal_pivot_count(const cal_solver_t *s) {
    return s ? s->op_count : 0;
}

size_t cal_constraint_count(const cal_solver_t *s) {
    return s ? (size_t)s->cons_live : 0;
}

const char *cal_last_error(const cal_solver_t *s) {
    return (s && s->last_error[0]) ? s->last_error : "";
}
