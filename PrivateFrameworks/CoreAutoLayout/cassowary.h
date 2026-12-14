/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cassowary.h -- Clean-room C11 lexicographic Cassowary simplex solver.
 *
 * Implements Badros & Borning's incremental simplex algorithm with exact
 * priority-ordered lexicographic objective rows (1..999 soft, 1000 required),
 * Bland's anti-cycling rule, Phase-I infeasibility detection with atomic
 * rollback, edit variables, stay constraints, and dual-simplex updates.
 */

#ifndef EDEN_COREAUTOLAYOUT_CASSOWARY_H
#define EDEN_COREAUTOLAYOUT_CASSOWARY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAS_VAR_NONE        ((cas_var_t)0)
#define CAS_CONSTRAINT_NONE ((cas_constraint_t)0)
#define CAS_PRIORITY_REQUIRED 1000.0f
#define CAS_EPS             1e-8
#define CAS_ZERO_TOL        1e-10

typedef uint32_t cas_var_t;
typedef uint32_t cas_constraint_t;

typedef enum {
    CAS_LEQ = -1,
    CAS_EQ  =  0,
    CAS_GEQ =  1
} cas_rel_t;

typedef enum {
    CAS_OK              =  0,
    CAS_ERR_INFEASIBLE  = -1,
    CAS_ERR_INVALID     = -2,
    CAS_ERR_NOMEM       = -3,
    CAS_ERR_CYCLE       = -4,
    CAS_ERR_NOT_FOUND   = -5
} cas_status_t;

typedef struct {
    cas_var_t var;
    double    coeff;
} cas_term_t;

typedef struct cas_solver cas_solver_t;

/* Lifecycle */
cas_solver_t *cas_solver_create(void);
void          cas_solver_destroy(cas_solver_t *s);
void          cas_solver_reset(cas_solver_t *s);

/* External (unrestricted) variables */
cas_var_t     cas_var_create(cas_solver_t *s);
double        cas_var_value(const cas_solver_t *s, cas_var_t v);
bool          cas_var_exists(const cas_solver_t *s, cas_var_t v);

/*
 * Constraints: sum(terms[i].coeff * terms[i].var) + constant {<=, ==, >=} 0
 * Priority in (0, 1000]; >= 1000.0 is required.
 */
cas_status_t  cas_add_constraint(cas_solver_t *s,
                                 const cas_term_t *terms,
                                 size_t num_terms,
                                 double constant,
                                 cas_rel_t rel,
                                 float priority,
                                 cas_constraint_t *out_id);

cas_status_t  cas_remove_constraint(cas_solver_t *s, cas_constraint_t cid);

/*
 * Update constant of an existing constraint in place (dual-simplex delta for
 * soft constraints; atomic remove+re-add with rollback for required).
 */
cas_status_t  cas_update_constant(cas_solver_t *s,
                                  cas_constraint_t cid,
                                  double new_constant);

/* Edit variables (soft equality with fast dual-simplex suggest) */
cas_status_t  cas_add_edit_var(cas_solver_t *s, cas_var_t v, float priority);
cas_status_t  cas_suggest_value(cas_solver_t *s, cas_var_t v, double value);
cas_status_t  cas_remove_edit_var(cas_solver_t *s, cas_var_t v);

/* Stay constraints (soft equality holding current value at priority) */
cas_status_t  cas_add_stay(cas_solver_t *s,
                           cas_var_t v,
                           float priority,
                           cas_constraint_t *out_id);

/* Explicit re-optimization and diagnostics */
cas_status_t  cas_optimize(cas_solver_t *s);
uint64_t      cas_pivot_count(const cas_solver_t *s);
size_t        cas_constraint_count(const cas_solver_t *s);
const char   *cas_last_error(const cas_solver_t *s);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREAUTOLAYOUT_CASSOWARY_H */
