/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libLinearAlgebra/LinearAlgebra.c -- Apple libLinearAlgebra.dylib
 * backed by libBLAS.dylib and libLAPACK.dylib (OpenBLAS).
 */

#include <vecLib/LinearAlgebra/LinearAlgebra.h>
#include <vecLib/cblas.h>

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* LP64 LAPACK entry points in libLAPACK.dylib */
extern void sgesv_(const int *n, const int *nrhs, float *a, const int *lda,
                   int *ipiv, float *b, const int *ldb, int *info);
extern void dgesv_(const int *n, const int *nrhs, double *a, const int *lda,
                   int *ipiv, double *b, const int *ldb, int *info);

struct la_s {
    atomic_int        refcount;
    la_status_t       status;
    la_attribute_t    attributes;
    la_scalar_type_t  scalar_type;
    la_hint_t         hint;
    int               is_splat;
    la_count_t        rows;
    la_count_t        cols;
    la_count_t        row_stride;
    void             *data;
    int               owns_data;
    la_deallocator_t  deallocator;
    double            splat_val;
};

static la_object_t la_alloc_error(la_status_t status, la_attribute_t attrs) {
    struct la_s *obj = (struct la_s *)calloc(1, sizeof(*obj));
    if (!obj) return NULL;
    atomic_init(&obj->refcount, 1);
    obj->status = status;
    obj->attributes = attrs;
    return obj;
}

static la_object_t la_alloc_dense(la_count_t rows, la_count_t cols,
                                  la_scalar_type_t stype, la_hint_t hint,
                                  la_attribute_t attrs) {
    struct la_s *obj = (struct la_s *)calloc(1, sizeof(*obj));
    if (!obj) return NULL;
    atomic_init(&obj->refcount, 1);
    obj->status = LA_SUCCESS;
    obj->attributes = attrs;
    obj->scalar_type = stype;
    obj->hint = hint;
    obj->rows = rows;
    obj->cols = cols;
    obj->row_stride = cols;
    size_t elem_sz = (stype == LA_SCALAR_TYPE_DOUBLE) ? sizeof(double) : sizeof(float);
    size_t count = (size_t)rows * (size_t)cols;
    if (count > 0) {
        obj->data = calloc(count, elem_sz);
        if (!obj->data) {
            obj->status = LA_INTERNAL_ERROR;
            return obj;
        }
        obj->owns_data = 1;
    }
    return obj;
}

static inline double la_get_d(const struct la_s *o, la_count_t r, la_count_t c) {
    if (o->is_splat) return o->splat_val;
    if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
        return ((const double *)o->data)[r * o->row_stride + c];
    return (double)((const float *)o->data)[r * o->row_stride + c];
}

static inline float la_get_f(const struct la_s *o, la_count_t r, la_count_t c) {
    if (o->is_splat) return (float)o->splat_val;
    if (o->scalar_type == LA_SCALAR_TYPE_FLOAT)
        return ((const float *)o->data)[r * o->row_stride + c];
    return (float)((const double *)o->data)[r * o->row_stride + c];
}

la_object_t la_retain(la_object_t object) {
    if (object) atomic_fetch_add_explicit(&object->refcount, 1, memory_order_relaxed);
    return object;
}

void la_release(la_object_t object) {
    if (!object) return;
    if (atomic_fetch_sub_explicit(&object->refcount, 1, memory_order_acq_rel) == 1) {
        if (object->data) {
            if (object->owns_data) free(object->data);
            else if (object->deallocator) object->deallocator(object->data);
        }
        free(object);
    }
}

void la_add_attributes(la_object_t object, la_attribute_t attributes) {
    if (object) object->attributes |= attributes;
}

void la_remove_attributes(la_object_t object, la_attribute_t attributes) {
    if (object) object->attributes &= ~attributes;
}

la_status_t la_status(la_object_t object) {
    if (!object) return LA_INVALID_PARAMETER_ERROR;
    return object->status;
}

la_object_t la_matrix_from_float_buffer(const float *buffer,
                                        la_count_t rows, la_count_t cols,
                                        la_count_t row_stride, la_hint_t hint,
                                        la_attribute_t attributes) {
    if (!buffer || rows == 0 || cols == 0 || row_stride < cols)
        return la_alloc_error(LA_INVALID_PARAMETER_ERROR, attributes);
    la_object_t o = la_alloc_dense(rows, cols, LA_SCALAR_TYPE_FLOAT, hint, attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    float *dst = (float *)o->data;
    for (la_count_t r = 0; r < rows; r++)
        memcpy(dst + r * cols, buffer + r * row_stride, cols * sizeof(float));
    return o;
}

la_object_t la_matrix_from_double_buffer(const double *buffer,
                                         la_count_t rows, la_count_t cols,
                                         la_count_t row_stride, la_hint_t hint,
                                         la_attribute_t attributes) {
    if (!buffer || rows == 0 || cols == 0 || row_stride < cols)
        return la_alloc_error(LA_INVALID_PARAMETER_ERROR, attributes);
    la_object_t o = la_alloc_dense(rows, cols, LA_SCALAR_TYPE_DOUBLE, hint, attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    double *dst = (double *)o->data;
    for (la_count_t r = 0; r < rows; r++)
        memcpy(dst + r * cols, buffer + r * row_stride, cols * sizeof(double));
    return o;
}

la_object_t la_matrix_from_float_buffer_nocopy(float *buffer,
                                               la_count_t rows, la_count_t cols,
                                               la_count_t row_stride, la_hint_t hint,
                                               la_deallocator_t deallocator,
                                               la_attribute_t attributes) {
    if (!buffer || rows == 0 || cols == 0 || row_stride < cols)
        return la_alloc_error(LA_INVALID_PARAMETER_ERROR, attributes);
    struct la_s *o = (struct la_s *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    atomic_init(&o->refcount, 1);
    o->status = LA_SUCCESS;
    o->attributes = attributes;
    o->scalar_type = LA_SCALAR_TYPE_FLOAT;
    o->hint = hint;
    o->rows = rows;
    o->cols = cols;
    o->row_stride = row_stride;
    o->data = buffer;
    o->owns_data = 0;
    o->deallocator = deallocator;
    return o;
}

la_object_t la_matrix_from_double_buffer_nocopy(double *buffer,
                                                la_count_t rows, la_count_t cols,
                                                la_count_t row_stride, la_hint_t hint,
                                                la_deallocator_t deallocator,
                                                la_attribute_t attributes) {
    if (!buffer || rows == 0 || cols == 0 || row_stride < cols)
        return la_alloc_error(LA_INVALID_PARAMETER_ERROR, attributes);
    struct la_s *o = (struct la_s *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    atomic_init(&o->refcount, 1);
    o->status = LA_SUCCESS;
    o->attributes = attributes;
    o->scalar_type = LA_SCALAR_TYPE_DOUBLE;
    o->hint = hint;
    o->rows = rows;
    o->cols = cols;
    o->row_stride = row_stride;
    o->data = buffer;
    o->owns_data = 0;
    o->deallocator = deallocator;
    return o;
}

la_status_t la_matrix_to_float_buffer(float *buffer, la_count_t row_stride, la_object_t m) {
    if (!m) return LA_INVALID_PARAMETER_ERROR;
    if (m->status < 0) return m->status;
    if (!buffer || row_stride < m->cols) return LA_INVALID_PARAMETER_ERROR;
    for (la_count_t r = 0; r < m->rows; r++)
        for (la_count_t c = 0; c < m->cols; c++)
            buffer[r * row_stride + c] = la_get_f(m, r, c);
    return m->status;
}

la_status_t la_matrix_to_double_buffer(double *buffer, la_count_t row_stride, la_object_t m) {
    if (!m) return LA_INVALID_PARAMETER_ERROR;
    if (m->status < 0) return m->status;
    if (!buffer || row_stride < m->cols) return LA_INVALID_PARAMETER_ERROR;
    for (la_count_t r = 0; r < m->rows; r++)
        for (la_count_t c = 0; c < m->cols; c++)
            buffer[r * row_stride + c] = la_get_d(m, r, c);
    return m->status;
}

la_count_t la_matrix_rows(la_object_t m) {
    return (m && m->status >= 0) ? m->rows : 0;
}

la_count_t la_matrix_cols(la_object_t m) {
    return (m && m->status >= 0) ? m->cols : 0;
}

la_count_t la_vector_length(la_object_t v) {
    if (!v || v->status < 0) return 0;
    if (v->rows == 1) return v->cols;
    if (v->cols == 1) return v->rows;
    return 0;
}

la_status_t la_vector_to_float_buffer(float *buffer, la_index_t stride, la_object_t v) {
    if (!v) return LA_INVALID_PARAMETER_ERROR;
    if (v->status < 0) return v->status;
    la_count_t len = la_vector_length(v);
    if (!buffer || len == 0) return LA_INVALID_PARAMETER_ERROR;
    for (la_count_t i = 0; i < len; i++) {
        la_count_t r = (v->cols == 1) ? i : 0;
        la_count_t c = (v->cols == 1) ? 0 : i;
        buffer[(la_index_t)i * stride] = la_get_f(v, r, c);
    }
    return v->status;
}

la_status_t la_vector_to_double_buffer(double *buffer, la_index_t stride, la_object_t v) {
    if (!v) return LA_INVALID_PARAMETER_ERROR;
    if (v->status < 0) return v->status;
    la_count_t len = la_vector_length(v);
    if (!buffer || len == 0) return LA_INVALID_PARAMETER_ERROR;
    for (la_count_t i = 0; i < len; i++) {
        la_count_t r = (v->cols == 1) ? i : 0;
        la_count_t c = (v->cols == 1) ? 0 : i;
        buffer[(la_index_t)i * stride] = la_get_d(v, r, c);
    }
    return v->status;
}

la_object_t la_identity_matrix(la_count_t n, la_scalar_type_t stype, la_attribute_t attrs) {
    if (n == 0) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, attrs);
    la_object_t o = la_alloc_dense(n, n, stype, LA_SHAPE_DIAGONAL | LA_FEATURE_SYMMETRIC | LA_FEATURE_POSITIVE_DEFINITE, attrs);
    if (!o || o->status != LA_SUCCESS) return o;
    if (stype == LA_SCALAR_TYPE_DOUBLE) {
        double *d = (double *)o->data;
        for (la_count_t i = 0; i < n; i++) d[i * n + i] = 1.0;
    } else {
        float *f = (float *)o->data;
        for (la_count_t i = 0; i < n; i++) f[i * n + i] = 1.0f;
    }
    return o;
}

la_object_t la_diagonal_matrix_from_vector(la_object_t v, la_index_t diag) {
    if (!v || v->status < 0) return la_alloc_error(v ? v->status : LA_INVALID_PARAMETER_ERROR, 0);
    la_count_t len = la_vector_length(v);
    if (len == 0) return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, v->attributes);
    la_count_t abs_d = (la_count_t)(diag < 0 ? -diag : diag);
    la_count_t n = len + abs_d;
    la_object_t o = la_alloc_dense(n, n, v->scalar_type, LA_NO_HINT, v->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t i = 0; i < len; i++) {
        la_count_t r = (diag < 0) ? (i + abs_d) : i;
        la_count_t c = (diag > 0) ? (i + abs_d) : i;
        la_count_t vr = (v->cols == 1) ? i : 0;
        la_count_t vc = (v->cols == 1) ? 0 : i;
        if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
            ((double *)o->data)[r * n + c] = la_get_d(v, vr, vc);
        else
            ((float *)o->data)[r * n + c] = la_get_f(v, vr, vc);
    }
    return o;
}

la_object_t la_vector_from_matrix_row(la_object_t m, la_count_t row) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    if (row >= m->rows) return la_alloc_error(LA_SLICE_OUT_OF_BOUNDS_ERROR, m->attributes);
    la_object_t o = la_alloc_dense(1, m->cols, m->scalar_type, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t c = 0; c < m->cols; c++) {
        if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
            ((double *)o->data)[c] = la_get_d(m, row, c);
        else
            ((float *)o->data)[c] = la_get_f(m, row, c);
    }
    return o;
}

la_object_t la_vector_from_matrix_col(la_object_t m, la_count_t col) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    if (col >= m->cols) return la_alloc_error(LA_SLICE_OUT_OF_BOUNDS_ERROR, m->attributes);
    la_object_t o = la_alloc_dense(m->rows, 1, m->scalar_type, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t r = 0; r < m->rows; r++) {
        if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
            ((double *)o->data)[r] = la_get_d(m, r, col);
        else
            ((float *)o->data)[r] = la_get_f(m, r, col);
    }
    return o;
}

la_object_t la_vector_from_matrix_diagonal(la_object_t m, la_index_t diag) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    la_count_t r0 = (diag < 0) ? (la_count_t)(-diag) : 0;
    la_count_t c0 = (diag > 0) ? (la_count_t)(diag) : 0;
    if (r0 >= m->rows || c0 >= m->cols)
        return la_alloc_error(LA_SLICE_OUT_OF_BOUNDS_ERROR, m->attributes);
    la_count_t len = (m->rows - r0 < m->cols - c0) ? (m->rows - r0) : (m->cols - c0);
    la_object_t o = la_alloc_dense(len, 1, m->scalar_type, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t i = 0; i < len; i++) {
        if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
            ((double *)o->data)[i] = la_get_d(m, r0 + i, c0 + i);
        else
            ((float *)o->data)[i] = la_get_f(m, r0 + i, c0 + i);
    }
    return o;
}

la_object_t la_splat_from_float(float v, la_attribute_t attrs) {
    struct la_s *o = (struct la_s *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    atomic_init(&o->refcount, 1);
    o->status = LA_SUCCESS;
    o->attributes = attrs;
    o->scalar_type = LA_SCALAR_TYPE_FLOAT;
    o->is_splat = 1;
    o->splat_val = (double)v;
    return o;
}

la_object_t la_splat_from_double(double v, la_attribute_t attrs) {
    struct la_s *o = (struct la_s *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    atomic_init(&o->refcount, 1);
    o->status = LA_SUCCESS;
    o->attributes = attrs;
    o->scalar_type = LA_SCALAR_TYPE_DOUBLE;
    o->is_splat = 1;
    o->splat_val = v;
    return o;
}

la_object_t la_splat_from_vector_element(la_object_t v, la_index_t idx) {
    if (!v || v->status < 0) return la_alloc_error(v ? v->status : LA_INVALID_PARAMETER_ERROR, 0);
    la_count_t len = la_vector_length(v);
    if (idx < 0 || (la_count_t)idx >= len)
        return la_alloc_error(LA_SLICE_OUT_OF_BOUNDS_ERROR, v->attributes);
    la_count_t r = (v->cols == 1) ? (la_count_t)idx : 0;
    la_count_t c = (v->cols == 1) ? 0 : (la_count_t)idx;
    return (v->scalar_type == LA_SCALAR_TYPE_DOUBLE)
        ? la_splat_from_double(la_get_d(v, r, c), v->attributes)
        : la_splat_from_float(la_get_f(v, r, c), v->attributes);
}

la_object_t la_splat_from_matrix_element(la_object_t m, la_index_t r, la_index_t c) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    if (r < 0 || c < 0 || (la_count_t)r >= m->rows || (la_count_t)c >= m->cols)
        return la_alloc_error(LA_SLICE_OUT_OF_BOUNDS_ERROR, m->attributes);
    return (m->scalar_type == LA_SCALAR_TYPE_DOUBLE)
        ? la_splat_from_double(la_get_d(m, (la_count_t)r, (la_count_t)c), m->attributes)
        : la_splat_from_float(la_get_f(m, (la_count_t)r, (la_count_t)c), m->attributes);
}

la_object_t la_matrix_from_splat(la_object_t splat, la_count_t rows, la_count_t cols) {
    if (!splat || splat->status < 0 || !splat->is_splat || rows == 0 || cols == 0)
        return la_alloc_error(LA_INVALID_PARAMETER_ERROR, splat ? splat->attributes : 0);
    la_object_t o = la_alloc_dense(rows, cols, splat->scalar_type, LA_NO_HINT, splat->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    size_t n = (size_t)rows * (size_t)cols;
    if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE) {
        double *d = (double *)o->data;
        for (size_t i = 0; i < n; i++) d[i] = splat->splat_val;
    } else {
        float *f = (float *)o->data;
        float v = (float)splat->splat_val;
        for (size_t i = 0; i < n; i++) f[i] = v;
    }
    return o;
}

la_object_t la_vector_from_splat(la_object_t splat, la_count_t len) {
    return la_matrix_from_splat(splat, len, 1);
}

la_object_t la_transpose(la_object_t m) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    la_object_t o = la_alloc_dense(m->cols, m->rows, m->scalar_type, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t r = 0; r < m->rows; r++) {
        for (la_count_t c = 0; c < m->cols; c++) {
            if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
                ((double *)o->data)[c * m->rows + r] = la_get_d(m, r, c);
            else
                ((float *)o->data)[c * m->rows + r] = la_get_f(m, r, c);
        }
    }
    return o;
}

la_object_t la_scale_with_float(la_object_t m, float s) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    if (m->scalar_type != LA_SCALAR_TYPE_FLOAT)
        return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, m->attributes);
    la_object_t o = la_alloc_dense(m->rows, m->cols, LA_SCALAR_TYPE_FLOAT, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    float *dst = (float *)o->data;
    for (la_count_t r = 0; r < m->rows; r++)
        for (la_count_t c = 0; c < m->cols; c++)
            dst[r * m->cols + c] = la_get_f(m, r, c) * s;
    return o;
}

la_object_t la_scale_with_double(la_object_t m, double s) {
    if (!m || m->status < 0) return la_alloc_error(m ? m->status : LA_INVALID_PARAMETER_ERROR, 0);
    if (m->scalar_type != LA_SCALAR_TYPE_DOUBLE)
        return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, m->attributes);
    la_object_t o = la_alloc_dense(m->rows, m->cols, LA_SCALAR_TYPE_DOUBLE, LA_NO_HINT, m->attributes);
    if (!o || o->status != LA_SUCCESS) return o;
    double *dst = (double *)o->data;
    for (la_count_t r = 0; r < m->rows; r++)
        for (la_count_t c = 0; c < m->cols; c++)
            dst[r * m->cols + c] = la_get_d(m, r, c) * s;
    return o;
}

static la_object_t la_binary_ew(la_object_t a, la_object_t b, int op) {
    if (!a || !b) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, 0);
    la_attribute_t attrs = a->attributes | b->attributes;
    if (a->status < 0) return la_alloc_error(a->status, attrs);
    if (b->status < 0) return la_alloc_error(b->status, attrs);
    if (a->scalar_type != b->scalar_type) return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, attrs);
    la_count_t rows = a->is_splat ? b->rows : a->rows;
    la_count_t cols = a->is_splat ? b->cols : a->cols;
    if (!a->is_splat && !b->is_splat && (a->rows != b->rows || a->cols != b->cols))
        return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, attrs);
    la_object_t o = la_alloc_dense(rows, cols, a->scalar_type, LA_NO_HINT, attrs);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t r = 0; r < rows; r++) {
        for (la_count_t c = 0; c < cols; c++) {
            if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE) {
                double av = la_get_d(a, r, c), bv = la_get_d(b, r, c);
                ((double *)o->data)[r * cols + c] = (op == 0) ? (av + bv) : (op == 1 ? (av - bv) : (av * bv));
            } else {
                float av = la_get_f(a, r, c), bv = la_get_f(b, r, c);
                ((float *)o->data)[r * cols + c] = (op == 0) ? (av + bv) : (op == 1 ? (av - bv) : (av * bv));
            }
        }
    }
    return o;
}

la_object_t la_sum(la_object_t a, la_object_t b) { return la_binary_ew(a, b, 0); }
la_object_t la_difference(la_object_t a, la_object_t b) { return la_binary_ew(a, b, 1); }
la_object_t la_elementwise_product(la_object_t a, la_object_t b) { return la_binary_ew(a, b, 2); }

la_object_t la_inner_product(la_object_t a, la_object_t b) {
    if (!a || !b) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, 0);
    la_attribute_t attrs = a->attributes | b->attributes;
    if (a->status < 0) return la_alloc_error(a->status, attrs);
    if (b->status < 0) return la_alloc_error(b->status, attrs);
    if (a->scalar_type != b->scalar_type) return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, attrs);
    la_count_t la = la_vector_length(a), lb = la_vector_length(b);
    if (la == 0 || la != lb) return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, attrs);
    la_object_t o = la_alloc_dense(1, 1, a->scalar_type, LA_NO_HINT, attrs);
    if (!o || o->status != LA_SUCCESS) return o;
    double sum = 0.0;
    for (la_count_t i = 0; i < la; i++) {
        la_count_t ar = (a->cols == 1) ? i : 0, ac = (a->cols == 1) ? 0 : i;
        la_count_t br = (b->cols == 1) ? i : 0, bc = (b->cols == 1) ? 0 : i;
        sum += la_get_d(a, ar, ac) * la_get_d(b, br, bc);
    }
    if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE) ((double *)o->data)[0] = sum;
    else ((float *)o->data)[0] = (float)sum;
    return o;
}

la_object_t la_outer_product(la_object_t a, la_object_t b) {
    if (!a || !b) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, 0);
    la_attribute_t attrs = a->attributes | b->attributes;
    if (a->status < 0) return la_alloc_error(a->status, attrs);
    if (b->status < 0) return la_alloc_error(b->status, attrs);
    if (a->scalar_type != b->scalar_type) return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, attrs);
    la_count_t m = la_vector_length(a), n = la_vector_length(b);
    if (m == 0 || n == 0) return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, attrs);
    la_object_t o = la_alloc_dense(m, n, a->scalar_type, LA_NO_HINT, attrs);
    if (!o || o->status != LA_SUCCESS) return o;
    for (la_count_t i = 0; i < m; i++) {
        la_count_t ar = (a->cols == 1) ? i : 0, ac = (a->cols == 1) ? 0 : i;
        double av = la_get_d(a, ar, ac);
        for (la_count_t j = 0; j < n; j++) {
            la_count_t br = (b->cols == 1) ? j : 0, bc = (b->cols == 1) ? 0 : j;
            double bv = la_get_d(b, br, bc);
            if (o->scalar_type == LA_SCALAR_TYPE_DOUBLE)
                ((double *)o->data)[i * n + j] = av * bv;
            else
                ((float *)o->data)[i * n + j] = (float)(av * bv);
        }
    }
    return o;
}

la_object_t la_matrix_product(la_object_t a, la_object_t b) {
    if (!a || !b) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, 0);
    la_attribute_t attrs = a->attributes | b->attributes;
    if (a->status < 0) return la_alloc_error(a->status, attrs);
    if (b->status < 0) return la_alloc_error(b->status, attrs);
    if (a->scalar_type != b->scalar_type) return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, attrs);
    if (a->cols != b->rows) return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, attrs);
    la_object_t o = la_alloc_dense(a->rows, b->cols, a->scalar_type, LA_NO_HINT, attrs);
    if (!o || o->status != LA_SUCCESS) return o;
    if (a->scalar_type == LA_SCALAR_TYPE_DOUBLE) {
        cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    (int)a->rows, (int)b->cols, (int)a->cols,
                    1.0, (const double *)a->data, (int)a->row_stride,
                    (const double *)b->data, (int)b->row_stride,
                    0.0, (double *)o->data, (int)o->row_stride);
    } else {
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    (int)a->rows, (int)b->cols, (int)a->cols,
                    1.0f, (const float *)a->data, (int)a->row_stride,
                    (const float *)b->data, (int)b->row_stride,
                    0.0f, (float *)o->data, (int)o->row_stride);
    }
    return o;
}

double la_norm_as_double(la_object_t v, la_norm_t norm) {
    if (!v || v->status < 0) return NAN;
    la_count_t len = la_vector_length(v);
    if (len == 0) return NAN;
    if (norm == LA_L1_NORM) {
        double sum = 0.0;
        for (la_count_t i = 0; i < len; i++) {
            la_count_t r = (v->cols == 1) ? i : 0, c = (v->cols == 1) ? 0 : i;
            sum += fabs(la_get_d(v, r, c));
        }
        return sum;
    } else if (norm == LA_L2_NORM) {
        double sum = 0.0;
        for (la_count_t i = 0; i < len; i++) {
            la_count_t r = (v->cols == 1) ? i : 0, c = (v->cols == 1) ? 0 : i;
            double x = la_get_d(v, r, c);
            sum += x * x;
        }
        return sqrt(sum);
    } else if (norm == LA_LINF_NORM) {
        double m = 0.0;
        for (la_count_t i = 0; i < len; i++) {
            la_count_t r = (v->cols == 1) ? i : 0, c = (v->cols == 1) ? 0 : i;
            double x = fabs(la_get_d(v, r, c));
            if (x > m) m = x;
        }
        return m;
    }
    return NAN;
}

float la_norm_as_float(la_object_t v, la_norm_t norm) {
    return (float)la_norm_as_double(v, norm);
}

la_object_t la_normalized_vector(la_object_t v, la_norm_t norm) {
    if (!v || v->status < 0) return la_alloc_error(v ? v->status : LA_INVALID_PARAMETER_ERROR, 0);
    double nrm = la_norm_as_double(v, norm);
    if (!isfinite(nrm) || nrm == 0.0) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, v->attributes);
    if (v->scalar_type == LA_SCALAR_TYPE_DOUBLE)
        return la_scale_with_double(v, 1.0 / nrm);
    return la_scale_with_float(v, (float)(1.0 / nrm));
}

la_object_t la_solve(la_object_t A, la_object_t B) {
    if (!A || !B) return la_alloc_error(LA_INVALID_PARAMETER_ERROR, 0);
    la_attribute_t attrs = A->attributes | B->attributes;
    if (A->status < 0) return la_alloc_error(A->status, attrs);
    if (B->status < 0) return la_alloc_error(B->status, attrs);
    if (A->scalar_type != B->scalar_type) return la_alloc_error(LA_PRECISION_MISMATCH_ERROR, attrs);
    if (A->rows != A->cols || A->rows == 0 || B->rows != A->rows)
        return la_alloc_error(LA_DIMENSION_MISMATCH_ERROR, attrs);

    int n = (int)A->rows;
    int nrhs = (int)B->cols;
    int info = 0;
    int *ipiv = (int *)malloc((size_t)n * sizeof(int));
    if (!ipiv) return la_alloc_error(LA_INTERNAL_ERROR, attrs);

    la_object_t X = la_alloc_dense(B->rows, B->cols, B->scalar_type, LA_NO_HINT, attrs);
    if (!X || X->status != LA_SUCCESS) { free(ipiv); return X; }

    /* Convert row-major A, B to column-major for Fortran LAPACK dgesv_/sgesv_ */
    if (A->scalar_type == LA_SCALAR_TYPE_DOUBLE) {
        double *ac = (double *)malloc((size_t)n * (size_t)n * sizeof(double));
        double *bc = (double *)malloc((size_t)n * (size_t)nrhs * sizeof(double));
        if (!ac || !bc) { free(ac); free(bc); free(ipiv); la_release(X); return la_alloc_error(LA_INTERNAL_ERROR, attrs); }
        for (int r = 0; r < n; r++)
            for (int c = 0; c < n; c++)
                ac[(size_t)c * n + r] = la_get_d(A, (la_count_t)r, (la_count_t)c);
        for (int r = 0; r < n; r++)
            for (int c = 0; c < nrhs; c++)
                bc[(size_t)c * n + r] = la_get_d(B, (la_count_t)r, (la_count_t)c);

        dgesv_(&n, &nrhs, ac, &n, ipiv, bc, &n, &info);
        if (info == 0) {
            double *xd = (double *)X->data;
            for (int r = 0; r < n; r++)
                for (int c = 0; c < nrhs; c++)
                    xd[(size_t)r * nrhs + c] = bc[(size_t)c * n + r];
        } else {
            X->status = (info > 0) ? LA_SINGULAR_ERROR : LA_INVALID_PARAMETER_ERROR;
        }
        free(ac);
        free(bc);
    } else {
        float *ac = (float *)malloc((size_t)n * (size_t)n * sizeof(float));
        float *bc = (float *)malloc((size_t)n * (size_t)nrhs * sizeof(float));
        if (!ac || !bc) { free(ac); free(bc); free(ipiv); la_release(X); return la_alloc_error(LA_INTERNAL_ERROR, attrs); }
        for (int r = 0; r < n; r++)
            for (int c = 0; c < n; c++)
                ac[(size_t)c * n + r] = la_get_f(A, (la_count_t)r, (la_count_t)c);
        for (int r = 0; r < n; r++)
            for (int c = 0; c < nrhs; c++)
                bc[(size_t)c * n + r] = la_get_f(B, (la_count_t)r, (la_count_t)c);

        sgesv_(&n, &nrhs, ac, &n, ipiv, bc, &n, &info);
        if (info == 0) {
            float *xf = (float *)X->data;
            for (int r = 0; r < n; r++)
                for (int c = 0; c < nrhs; c++)
                    xf[(size_t)r * nrhs + c] = bc[(size_t)c * n + r];
        } else {
            X->status = (info > 0) ? LA_SINGULAR_ERROR : LA_INVALID_PARAMETER_ERROR;
        }
        free(ac);
        free(bc);
    }

    free(ipiv);
    return X;
}
