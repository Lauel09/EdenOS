/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libQuadrature/Quadrature.c -- Apple libQuadrature.dylib
 * Adaptive Gauss-Kronrod G7-K15 / G10-K21 numerical integrator with
 * Wynn's epsilon algorithm (QNG, QAG, QAGS including endpoint singularities
 * and infinite integration bounds).
 */

#include <vecLib/Quadrature/Quadrature.h>

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- Gauss-Kronrod G7-K15 nodes & weights on [-1, 1] (symmetric, >= 0 half) ---- */
static const double gk15_x[8] = {
    0.000000000000000000000000000000000e+00,
    0.207784955007898467600689403773245e+00,
    0.405845151377397166906606412076961e+00,
    0.586087235467691130294144838258730e+00,
    0.741531185599394439863864773280788e+00,
    0.864864423359769072789712788640926e+00,
    0.949107912342758524526189684047851e+00,
    0.991455371120812639206854697526329e+00
};

static const double gk15_wk[8] = {
    0.209482141084727828012999174891714e+00,
    0.204432940075298892414161999234649e+00,
    0.190350578064785409913256402421014e+00,
    0.169004726639267902826583426598550e+00,
    0.140653259715525918745189590510238e+00,
    0.104790010322250183839876322541518e+00,
    0.063092092629978553290700663189204e+00,
    0.022935322010529224963732008058970e+00
};

static const double gk15_wg[4] = {
    0.417959183673469387755102040816327e+00, /* x[0] */
    0.381830050505118944950369775488975e+00, /* x[2] */
    0.279705391489276667901467771423780e+00, /* x[4] */
    0.129484966168869693270611432679082e+00  /* x[6] */
};

/* ---- Gauss-Kronrod G10-K21 nodes & weights on [-1, 1] (symmetric, >= 0 half) ---- */
static const double gk21_x[11] = {
    0.000000000000000000000000000000000e+00,
    0.148874338981631210884826001129720e+00,
    0.294392862701460198131126603103866e+00,
    0.433395394129247190799265943165784e+00,
    0.562757134668604683339000099272694e+00,
    0.679409568299024406234327365114874e+00,
    0.780817726586416897063717578345042e+00,
    0.865063366688984510732096688423493e+00,
    0.930157491355708226001207180059508e+00,
    0.973906528517171720077964012084452e+00,
    0.995657163025808080735527280689003e+00
};

static const double gk21_wk[11] = {
    0.149445554002916905664936468389821e+00,
    0.147739104901338491374841515972068e+00,
    0.142775938577060080797094273138717e+00,
    0.134709217311473325928054001771707e+00,
    0.123491976262065851077958109831074e+00,
    0.109387158802297641899210590325805e+00,
    0.093125454583697605535065465083366e+00,
    0.075039674810919952767043140916190e+00,
    0.054755896574351996031381300244580e+00,
    0.032558162307964727478818972459390e+00,
    0.011694638867371874278064396062192e+00
};

static const double gk21_wg[5] = {
    0.295524224714752870173892994651338e+00, /* x[1] */
    0.269266719309996355091226921569469e+00, /* x[3] */
    0.219086362515982043995534934228163e+00, /* x[5] */
    0.149451349150580593145776339657697e+00, /* x[7] */
    0.066671344308688137593568809893332e+00  /* x[9] */
};

typedef enum {
    BOUND_FINITE,
    BOUND_POS_INF, /* [a, +inf): x = a + (1-t)/t, t in (0, 1] */
    BOUND_NEG_INF, /* (-inf, b]: x = b - (1-t)/t, t in (0, 1] */
    BOUND_BOTH_INF /* (-inf, +inf): x = (1-t)/t + -(1-t)/t folded on (0, 1] */
} bound_mode_t;

typedef struct {
    quadrature_function_array fun;
    void                     *arg;
    bound_mode_t              mode;
    double                    bound;
} eval_ctx_t;

static void eval_transformed(const eval_ctx_t *ctx, size_t n, const double *t, double *y) {
    if (ctx->mode == BOUND_FINITE) {
        ctx->fun(ctx->arg, n, t, y);
        return;
    }
    double x1[21], x2[21], y1[21], y2[21];
    if (ctx->mode == BOUND_POS_INF) {
        for (size_t i = 0; i < n; i++) x1[i] = ctx->bound + (1.0 - t[i]) / t[i];
        ctx->fun(ctx->arg, n, x1, y1);
        for (size_t i = 0; i < n; i++) y[i] = y1[i] / (t[i] * t[i]);
    } else if (ctx->mode == BOUND_NEG_INF) {
        for (size_t i = 0; i < n; i++) x1[i] = ctx->bound - (1.0 - t[i]) / t[i];
        ctx->fun(ctx->arg, n, x1, y1);
        for (size_t i = 0; i < n; i++) y[i] = y1[i] / (t[i] * t[i]);
    } else {
        for (size_t i = 0; i < n; i++) {
            double u = (1.0 - t[i]) / t[i];
            x1[i] = u;
            x2[i] = -u;
        }
        ctx->fun(ctx->arg, n, x1, y1);
        ctx->fun(ctx->arg, n, x2, y2);
        for (size_t i = 0; i < n; i++) y[i] = (y1[i] + y2[i]) / (t[i] * t[i]);
    }
}

static void gk15_eval(const eval_ctx_t *ctx, double a, double b,
                      double *res, double *err) {
    double c = 0.5 * (a + b);
    double h = 0.5 * (b - a);
    double pts[15], vals[15];
    pts[0] = c;
    for (int i = 1; i < 8; i++) {
        double dx = h * gk15_x[i];
        pts[2 * i - 1] = c - dx;
        pts[2 * i]     = c + dx;
    }
    eval_transformed(ctx, 15, pts, vals);

    double rg = gk15_wg[0] * vals[0];
    double rk = gk15_wk[0] * vals[0];
    for (int i = 1; i < 8; i++) {
        double fsum = vals[2 * i - 1] + vals[2 * i];
        rk += gk15_wk[i] * fsum;
        if ((i & 1) == 0) rg += gk15_wg[i / 2] * fsum;
    }
    double r = rk * h;
    double e = fabs((rk - rg) * h);
    *res = r;
    *err = e;
}

static void gk21_eval(const eval_ctx_t *ctx, double a, double b,
                      double *res, double *err) {
    double c = 0.5 * (a + b);
    double h = 0.5 * (b - a);
    double pts[21], vals[21];
    pts[0] = c;
    for (int i = 1; i < 11; i++) {
        double dx = h * gk21_x[i];
        pts[2 * i - 1] = c - dx;
        pts[2 * i]     = c + dx;
    }
    eval_transformed(ctx, 21, pts, vals);

    double rg = 0.0;
    double rk = gk21_wk[0] * vals[0];
    for (int i = 1; i < 11; i++) {
        double fsum = vals[2 * i - 1] + vals[2 * i];
        rk += gk21_wk[i] * fsum;
        if ((i & 1) == 1) rg += gk21_wg[i / 2] * fsum;
    }
    double r = rk * h;
    double e = fabs((rk - rg) * h);
    *res = r;
    *err = e;
}

typedef struct {
    double a, b;
    double res, err;
} q_interval_t;

/* Wynn's epsilon algorithm (QUADPACK dqelg) for accelerating singular series */
typedef struct {
    double rlist2[52];
    double res3la[3];
    int    n;
    int    nres;
} wynn_table_t;

static void wynn_push(wynn_table_t *t, double val, double *result, double *abserr) {
    int n = t->n;
    if (n >= 50) {
        for (int i = 0; i < 48; i++) t->rlist2[i] = t->rlist2[i + 2];
        n = 48;
    }
    t->rlist2[n] = val;
    double epmach = DBL_EPSILON;
    double oflow  = DBL_MAX;
    *abserr = oflow;
    *result = t->rlist2[n];
    if (n < 2) {
        t->n = n + 1;
        *abserr = fmax(*abserr, 5.0 * epmach * fabs(*result));
        return;
    }
    t->rlist2[n + 2] = t->rlist2[n];
    int newelm = n / 2;
    t->rlist2[n] = oflow;
    int num = n;
    int k1 = n;
    for (int i = 1; i <= newelm; i++) {
        int k2 = k1 - 1;
        int k3 = k1 - 2;
        double res = t->rlist2[k1 + 2];
        double e0 = t->rlist2[k3];
        double e1 = t->rlist2[k2];
        double e2 = res;
        double e1abs = fabs(e1);
        double delta2 = e2 - e1;
        double err2 = fabs(delta2);
        double tol2 = fmax(fabs(e2), e1abs) * epmach;
        double delta3 = e1 - e0;
        double err3 = fabs(delta3);
        double tol3 = fmax(e1abs, fabs(e0)) * epmach;
        if (err2 <= tol2 && err3 <= tol3) {
            *result = res;
            *abserr = err2 + err3;
            t->n = n + 1;
            return;
        }
        double e3 = t->rlist2[k1];
        t->rlist2[k1] = e1;
        double delta1 = e1 - e3;
        double err1 = fabs(delta1);
        double tol1 = fmax(e1abs, fabs(e3)) * epmach;
        if (err1 <= tol1 || err2 <= tol2 || err3 <= tol3) {
            n = i + i - 1;
            break;
        }
        double ss = 1.0 / delta1 + 1.0 / delta2 - 1.0 / delta3;
        double epsinf = fabs(ss * e1);
        if (epsinf <= 1e-4) {
            n = i + i - 1;
            break;
        }
        res = e1 + 1.0 / ss;
        t->rlist2[k1] = res;
        k1 -= 2;
        double error = err2 + fabs(res - e2) + err3;
        if (error <= *abserr) {
            *abserr = error;
            *result = res;
        }
    }
    if (n == 50) n = 49;
    int ib = (num % 2 == 1) ? 1 : 0;
    int ie = newelm + 1;
    for (int i = 0; i < ie; i++) {
        int ib2 = ib + 2;
        t->rlist2[ib] = t->rlist2[ib2];
        ib = ib2;
    }
    if (num != n) {
        int indx = num - n;
        for (int i = 0; i <= n; i++) t->rlist2[i] = t->rlist2[indx + i];
    }
    t->n = n + 1;
    if (t->nres < 3) {
        t->res3la[t->nres++] = *result;
        *abserr = oflow;
    } else {
        *abserr = fabs(*result - t->res3la[2]) + fabs(*result - t->res3la[1]) + fabs(*result - t->res3la[0]);
        t->res3la[0] = t->res3la[1];
        t->res3la[1] = t->res3la[2];
        t->res3la[2] = *result;
    }
    *abserr = fmax(*abserr, 5.0 * epmach * fabs(*result));
}

double quadrature_integrate(const quadrature_integrate_function *f,
                            double a, double b,
                            const quadrature_integrate_options *options,
                            quadrature_status *status,
                            double *abs_error,
                            size_t workspace_size,
                            void * __restrict workspace) {
    if (!f || !f->fun || !options) {
        if (status) *status = QUADRATURE_INVALID_ARG_ERROR;
        if (abs_error) *abs_error = NAN;
        return NAN;
    }
    if (isnan(a) || isnan(b)) {
        if (status) *status = QUADRATURE_INVALID_ARG_ERROR;
        if (abs_error) *abs_error = NAN;
        return NAN;
    }
    if (a == b && isfinite(a)) {
        if (status) *status = QUADRATURE_SUCCESS;
        if (abs_error) *abs_error = 0.0;
        return 0.0;
    }

    double sign = 1.0;
    if (a > b) {
        double tmp = a; a = b; b = tmp;
        sign = -1.0;
    }

    eval_ctx_t ctx;
    ctx.fun = f->fun;
    ctx.arg = f->fun_arg;
    ctx.bound = 0.0;
    double ta = a, tb = b;
    int use_gk15 = 0;

    if (isinf(a) || isinf(b)) {
        if (options->integrator != QUADRATURE_INTEGRATE_QAGS) {
            if (status) *status = QUADRATURE_INVALID_ARG_ERROR;
            if (abs_error) *abs_error = NAN;
            return NAN;
        }
        use_gk15 = 1;
        if (isinf(a) && isinf(b)) {
            ctx.mode = BOUND_BOTH_INF;
            ta = 0.0; tb = 1.0;
        } else if (isinf(b)) {
            ctx.mode = BOUND_POS_INF;
            ctx.bound = a;
            ta = 0.0; tb = 1.0;
        } else {
            ctx.mode = BOUND_NEG_INF;
            ctx.bound = b;
            ta = 0.0; tb = 1.0;
        }
    } else {
        ctx.mode = BOUND_FINITE;
        if (options->integrator == QUADRATURE_INTEGRATE_QAG && options->qag_points_per_interval == 15) {
            use_gk15 = 1;
        }
    }

    double epsabs = options->abs_tolerance > 0.0 ? options->abs_tolerance : 0.0;
    double epsrel = options->rel_tolerance > 0.0 ? options->rel_tolerance : 0.0;
    if (epsabs == 0.0 && epsrel == 0.0) epsrel = 1e-8;

    /* QNG: non-adaptive single-interval evaluation */
    if (options->integrator == QUADRATURE_INTEGRATE_QNG) {
        double r = 0.0, e = 0.0;
        gk21_eval(&ctx, ta, tb, &r, &e);
        double tol = fmax(epsabs, epsrel * fabs(r));
        if (abs_error) *abs_error = e;
        if (status) *status = (e <= tol) ? QUADRATURE_SUCCESS : QUADRATURE_INTEGRATE_MAX_EVAL_ERROR;
        return sign * r;
    }

    /* Adaptive QAG / QAGS */
    size_t max_int = options->max_intervals ? options->max_intervals : 1000;
    if (workspace != NULL) {
        size_t per = (options->integrator == QUADRATURE_INTEGRATE_QAGS)
            ? QUADRATURE_INTEGRATE_QAGS_WORKSPACE_PER_INTERVAL
            : QUADRATURE_INTEGRATE_QAG_WORKSPACE_PER_INTERVAL;
        size_t cap = workspace_size / per;
        if (cap == 0) {
            if (status) *status = QUADRATURE_INVALID_ARG_ERROR;
            if (abs_error) *abs_error = NAN;
            return NAN;
        }
        max_int = cap;
    }

    q_interval_t *ivs = (q_interval_t *)malloc(max_int * sizeof(q_interval_t));
    if (!ivs) {
        if (status) *status = QUADRATURE_ALLOC_ERROR;
        if (abs_error) *abs_error = NAN;
        return NAN;
    }

    double r0 = 0.0, e0 = 0.0;
    if (use_gk15) gk15_eval(&ctx, ta, tb, &r0, &e0);
    else          gk21_eval(&ctx, ta, tb, &r0, &e0);

    ivs[0].a = ta; ivs[0].b = tb; ivs[0].res = r0; ivs[0].err = e0;
    size_t count = 1;
    double area = r0;
    double errsum = e0;
    double best_res = r0;
    double best_err = e0;
    quadrature_status st = QUADRATURE_SUCCESS;

    wynn_table_t wynn;
    memset(&wynn, 0, sizeof(wynn));
    int do_qags = (options->integrator == QUADRATURE_INTEGRATE_QAGS);

    double tol = fmax(epsabs, epsrel * fabs(area));
    while (errsum > tol && count < max_int) {
        /* Find interval with largest error */
        size_t worst = 0;
        double max_e = ivs[0].err;
        for (size_t i = 1; i < count; i++) {
            if (ivs[i].err > max_e) { max_e = ivs[i].err; worst = i; }
        }
        double ia = ivs[worst].a;
        double ib = ivs[worst].b;
        double mid = 0.5 * (ia + ib);
        if (mid == ia || mid == ib) {
            st = QUADRATURE_INTEGRATE_BAD_BEHAVIOUR_ERROR;
            break;
        }

        double r1 = 0.0, e1 = 0.0, r2 = 0.0, e2 = 0.0;
        if (use_gk15) {
            gk15_eval(&ctx, ia, mid, &r1, &e1);
            gk15_eval(&ctx, mid, ib, &r2, &e2);
        } else {
            gk21_eval(&ctx, ia, mid, &r1, &e1);
            gk21_eval(&ctx, mid, ib, &r2, &e2);
        }

        area   += (r1 + r2) - ivs[worst].res;
        errsum += (e1 + e2) - ivs[worst].err;
        if (errsum < 0.0) errsum = 0.0;

        ivs[worst].a = ia;  ivs[worst].b = mid; ivs[worst].res = r1; ivs[worst].err = e1;
        ivs[count].a = mid; ivs[count].b = ib;  ivs[count].res = r2; ivs[count].err = e2;
        count++;

        best_res = area;
        best_err = errsum;

        if (do_qags && count >= 4) {
            double ext_res = 0.0, ext_err = DBL_MAX;
            wynn_push(&wynn, area, &ext_res, &ext_err);
            if (ext_err < best_err) {
                best_res = ext_res;
                best_err = ext_err;
            }
        }

        tol = fmax(epsabs, epsrel * fabs(best_res));
        if (best_err <= tol) {
            st = QUADRATURE_SUCCESS;
            break;
        }
    }

    if (st == QUADRATURE_SUCCESS && best_err > fmax(epsabs, epsrel * fabs(best_res))) {
        st = QUADRATURE_INTEGRATE_MAX_EVAL_ERROR;
    }

    free(ivs);
    if (status) *status = st;
    if (abs_error) *abs_error = best_err;
    return sign * best_res;
}
