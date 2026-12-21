/* SPDX-License-Identifier: MPL-2.0 */
#ifndef QUADRATURE_INTEGRATION_H
#define QUADRATURE_INTEGRATION_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*quadrature_function_array)(void *__arg, size_t __n,
                                          const double *__x, double *__y);

typedef enum {
    QUADRATURE_INTEGRATE_QNG  = 0,
    QUADRATURE_INTEGRATE_QAG  = 1,
    QUADRATURE_INTEGRATE_QAGS = 2
} quadrature_integrator;

#define QUADRATURE_INTEGRATE_QAG_WORKSPACE_PER_INTERVAL  32
#define QUADRATURE_INTEGRATE_QAGS_WORKSPACE_PER_INTERVAL 152

typedef struct {
    quadrature_function_array fun;
    void *fun_arg;
} quadrature_integrate_function;

typedef struct {
    quadrature_integrator integrator;
    double abs_tolerance;
    double rel_tolerance;
    size_t qag_points_per_interval;
    size_t max_intervals;
} quadrature_integrate_options;

extern double quadrature_integrate(const quadrature_integrate_function *__f,
                                   double __a,
                                   double __b,
                                   const quadrature_integrate_options *options,
                                   quadrature_status *status,
                                   double *abs_error,
                                   size_t workspace_size,
                                   void * __restrict workspace);

#ifdef __cplusplus
}
#endif

#endif /* QUADRATURE_INTEGRATION_H */
