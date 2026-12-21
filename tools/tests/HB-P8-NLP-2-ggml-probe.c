/*
 * HB-P8-NLP-2-ggml-probe.c
 *
 * Verification probe for EdenOS shared libggml.dylib and dynamic backends
 * (libggml-cpu.dylib, libggml-blas.dylib, libggml-vulkan.dylib).
 *
 * Checks:
 *  1. Dynamic backend discovery via ggml_backend_load_all() (or custom dir via GGML_PROBE_BACKEND_DIR).
 *  2. Asserts CPU and BLAS backends load cleanly with zero duplicate registrations
 *     (including after a second ggml_backend_load_all() call).
 *  3. Runs deterministic FP32, F16, and Q4_0 ggml_mul_mat + ggml_rms_norm + ggml_soft_max
 *     graphs on CPU, BLAS, and Vulkan (when a Vulkan device is enumerated).
 *  4. Compares all backend outputs element-by-element against a double-precision reference
 *     (max abs error < 1e-4 for FP32, < 1e-2 for F16/Q4_0).
 *  5. Prints per-check PASS/FAIL lines and a final FAILS=N summary.
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ggml.h"
#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"

#define MAT_M 64
#define MAT_N 64
#define MAT_K 64
#define RMS_EPS 1e-5f

static int g_fails = 0;
static int g_passes = 0;

static void record_check(const char * name, bool ok, const char * detail) {
    if (ok) {
        g_passes++;
        printf("PASS: %s (%s)\n", name, detail);
    } else {
        g_fails++;
        printf("FAIL: %s (%s)\n", name, detail);
    }
    fflush(stdout);
}

/* Deterministic FP32 inputs in [-0.5, 0.5] */
static void fill_fp32_inputs(float * A, float * B) {
    for (int m = 0; m < MAT_M; m++) {
        for (int k = 0; k < MAT_K; k++) {
            int idx = m * MAT_K + k;
            A[idx] = 0.25f * sinf((float)(idx + 1) * 0.137f) + 0.15f * cosf((float)(m * 7 + k * 3) * 0.211f);
        }
    }
    for (int n = 0; n < MAT_N; n++) {
        for (int k = 0; k < MAT_K; k++) {
            int idx = n * MAT_K + k;
            B[idx] = 0.25f * cosf((float)(idx + 3) * 0.173f) - 0.15f * sinf((float)(n * 5 + k * 11) * 0.193f);
        }
    }
}

/* Deterministic Q4_0-exact inputs: each 32-element block has min=-8*step so d=step exactly */
static void fill_q4_inputs(float * A, float * B) {
    for (int m = 0; m < MAT_M; m++) {
        for (int k = 0; k < MAT_K; k++) {
            int v = (k % 32 == 0) ? -8 : (((m * 5 + k * 3) % 15) - 7); /* [-8..7], exact in Q4_0 */
            A[m * MAT_K + k] = (float)v * 0.05f;
        }
    }
    for (int n = 0; n < MAT_N; n++) {
        for (int k = 0; k < MAT_K; k++) {
            int v = ((n * 7 + k * 5) % 11) - 5;
            B[n * MAT_K + k] = (float)v * 0.04f;
        }
    }
}

/* Double-precision reference: C[n * M + m] = sum_k A[m * K + k] * B[n * K + k] */
static void ref_matmul_f64(const float * A, const float * B, double * C) {
    for (int n = 0; n < MAT_N; n++) {
        for (int m = 0; m < MAT_M; m++) {
            double acc = 0.0;
            for (int k = 0; k < MAT_K; k++) {
                acc += (double)A[m * MAT_K + k] * (double)B[n * MAT_K + k];
            }
            C[n * MAT_M + m] = acc;
        }
    }
}

/* Double-precision reference RMSNorm along ne0=MAT_M for each row n in [0..MAT_N) */
static void ref_rms_norm_f64(const double * X, double * Y) {
    for (int n = 0; n < MAT_N; n++) {
        double sum_sq = 0.0;
        for (int m = 0; m < MAT_M; m++) {
            double v = X[n * MAT_M + m];
            sum_sq += v * v;
        }
        double scale = 1.0 / sqrt(sum_sq / (double)MAT_M + (double)RMS_EPS);
        for (int m = 0; m < MAT_M; m++) {
            Y[n * MAT_M + m] = X[n * MAT_M + m] * scale;
        }
    }
}

/* Double-precision reference SoftMax along ne0=MAT_M for each row n in [0..MAT_N) */
static void ref_soft_max_f64(const double * X, double * Y) {
    for (int n = 0; n < MAT_N; n++) {
        double max_v = X[n * MAT_M];
        for (int m = 1; m < MAT_M; m++) {
            double v = X[n * MAT_M + m];
            if (v > max_v) {
                max_v = v;
            }
        }
        double sum = 0.0;
        for (int m = 0; m < MAT_M; m++) {
            double e = exp(X[n * MAT_M + m] - max_v);
            Y[n * MAT_M + m] = e;
            sum += e;
        }
        for (int m = 0; m < MAT_M; m++) {
            Y[n * MAT_M + m] /= sum;
        }
    }
}

static double max_abs_err_f64(const float * got, const double * ref, size_t n) {
    double max_err = 0.0;
    for (size_t i = 0; i < n; i++) {
        if (isnan(got[i]) || isinf(got[i])) {
            return 1e9;
        }
        double err = fabs((double)got[i] - ref[i]);
        if (err > max_err) {
            max_err = err;
        }
    }
    return max_err;
}

static double max_abs_err_f32(const float * a, const float * b, size_t n) {
    double max_err = 0.0;
    for (size_t i = 0; i < n; i++) {
        if (isnan(a[i]) || isinf(a[i]) || isnan(b[i]) || isinf(b[i])) {
            return 1e9;
        }
        double err = fabs((double)a[i] - (double)b[i]);
        if (err > max_err) {
            max_err = err;
        }
    }
    return max_err;
}

/*
 * Run FP32 matmul + rms_norm + soft_max on a single backend (or scheduler with fallback CPU).
 * Returns true if graph ran cleanly.
 */
static bool run_fp32_pipeline(
    ggml_backend_t primary,
    ggml_backend_t cpu_fallback,
    const float * A_host,
    const float * B_host,
    float * out_mm,
    float * out_rms,
    float * out_sm,
    bool * primary_supported_mm
) {
    struct ggml_init_params ctx_params = {
        .mem_size   = ggml_tensor_overhead() * 16 + ggml_graph_overhead(),
        .mem_buffer = NULL,
        .no_alloc   = true,
    };
    struct ggml_context * ctx = ggml_init(ctx_params);
    if (!ctx) {
        return false;
    }

    struct ggml_tensor * a  = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, MAT_K, MAT_M);
    struct ggml_tensor * b  = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, MAT_K, MAT_N);
    struct ggml_tensor * mm = ggml_mul_mat(ctx, a, b);
    struct ggml_tensor * rn = ggml_rms_norm(ctx, mm, RMS_EPS);
    struct ggml_tensor * sm = ggml_soft_max(ctx, rn);

    ggml_set_output(mm);
    ggml_set_output(rn);
    ggml_set_output(sm);

    if (primary_supported_mm) {
        *primary_supported_mm = ggml_backend_supports_op(primary, mm);
    }

    struct ggml_cgraph * gf = ggml_new_graph(ctx);
    ggml_build_forward_expand(gf, sm);

    bool ok = false;
    if (cpu_fallback == NULL) {
        ggml_backend_buffer_t buf = ggml_backend_alloc_ctx_tensors(ctx, primary);
        if (buf) {
            ggml_backend_tensor_set(a, A_host, 0, ggml_nbytes(a));
            ggml_backend_tensor_set(b, B_host, 0, ggml_nbytes(b));

            ggml_gallocr_t allocr = ggml_gallocr_new(ggml_backend_get_default_buffer_type(primary));
            if (allocr && ggml_gallocr_alloc_graph(allocr, gf)) {
                enum ggml_status st = ggml_backend_graph_compute(primary, gf);
                if (st == GGML_STATUS_SUCCESS) {
                    ggml_backend_synchronize(primary);
                    ggml_backend_tensor_get(mm, out_mm, 0, ggml_nbytes(mm));
                    ggml_backend_tensor_get(rn, out_rms, 0, ggml_nbytes(rn));
                    ggml_backend_tensor_get(sm, out_sm, 0, ggml_nbytes(sm));
                    ok = true;
                }
            }
            if (allocr) {
                ggml_gallocr_free(allocr);
            }
            ggml_backend_buffer_free(buf);
        }
    } else {
        /* Multi-backend scheduler: primary handles supported ops (e.g. BLAS GEMM), CPU handles the rest */
        ggml_backend_t backends[2] = { primary, cpu_fallback };
        ggml_backend_buffer_type_t bufts[2] = {
            ggml_backend_get_default_buffer_type(primary),
            ggml_backend_get_default_buffer_type(cpu_fallback),
        };
        ggml_backend_buffer_t buf = ggml_backend_alloc_ctx_tensors(ctx, cpu_fallback);
        ggml_backend_sched_t sched = ggml_backend_sched_new(backends, bufts, 2, GGML_DEFAULT_GRAPH_SIZE, false, true);
        if (buf && sched) {
            ggml_backend_tensor_set(a, A_host, 0, ggml_nbytes(a));
            ggml_backend_tensor_set(b, B_host, 0, ggml_nbytes(b));

            if (ggml_backend_sched_alloc_graph(sched, gf)) {
                enum ggml_status st = ggml_backend_sched_graph_compute(sched, gf);
                if (st == GGML_STATUS_SUCCESS) {
                    ggml_backend_tensor_get(mm, out_mm, 0, ggml_nbytes(mm));
                    ggml_backend_tensor_get(rn, out_rms, 0, ggml_nbytes(rn));
                    ggml_backend_tensor_get(sm, out_sm, 0, ggml_nbytes(sm));
                    ok = true;
                }
            }
        }
        if (sched) {
            ggml_backend_sched_free(sched);
        }
        if (buf) {
            ggml_backend_buffer_free(buf);
        }
    }

    ggml_free(ctx);
    return ok;
}

/* Run typed matmul (F16 or Q4_0 A with F32 B) on a single backend */
static bool run_typed_matmul(
    ggml_backend_t backend,
    enum ggml_type type_a,
    const float * A_host,
    const float * B_host,
    float * out_mm
) {
    struct ggml_init_params ctx_params = {
        .mem_size   = ggml_tensor_overhead() * 8 + ggml_graph_overhead(),
        .mem_buffer = NULL,
        .no_alloc   = true,
    };
    struct ggml_context * ctx = ggml_init(ctx_params);
    if (!ctx) {
        return false;
    }

    struct ggml_tensor * a  = ggml_new_tensor_2d(ctx, type_a, MAT_K, MAT_M);
    struct ggml_tensor * b  = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, MAT_K, MAT_N);
    struct ggml_tensor * mm = ggml_mul_mat(ctx, a, b);
    ggml_set_output(mm);

    struct ggml_cgraph * gf = ggml_new_graph(ctx);
    ggml_build_forward_expand(gf, mm);

    ggml_backend_buffer_t buf = ggml_backend_alloc_ctx_tensors(ctx, backend);
    if (!buf) {
        ggml_free(ctx);
        return false;
    }

    size_t a_bytes = ggml_nbytes(a);
    void * a_encoded = malloc(a_bytes);
    if (!a_encoded) {
        ggml_backend_buffer_free(buf);
        ggml_free(ctx);
        return false;
    }

    if (type_a == GGML_TYPE_F16) {
        ggml_fp32_to_fp16_row(A_host, (ggml_fp16_t *)a_encoded, MAT_M * MAT_K);
    } else if (type_a == GGML_TYPE_Q4_0) {
        ggml_quantize_chunk(GGML_TYPE_Q4_0, A_host, a_encoded, 0, MAT_M, MAT_K, NULL);
    } else {
        memcpy(a_encoded, A_host, a_bytes);
    }

    ggml_backend_tensor_set(a, a_encoded, 0, a_bytes);
    ggml_backend_tensor_set(b, B_host, 0, ggml_nbytes(b));
    free(a_encoded);

    bool ok = false;
    ggml_gallocr_t allocr = ggml_gallocr_new(ggml_backend_get_default_buffer_type(backend));
    if (allocr && ggml_gallocr_alloc_graph(allocr, gf)) {
        enum ggml_status st = ggml_backend_graph_compute(backend, gf);
        if (st == GGML_STATUS_SUCCESS) {
            ggml_backend_synchronize(backend);
            ggml_backend_tensor_get(mm, out_mm, 0, ggml_nbytes(mm));
            ok = true;
        }
    }
    if (allocr) {
        ggml_gallocr_free(allocr);
    }
    ggml_backend_buffer_free(buf);
    ggml_free(ctx);
    return ok;
}

int main(void) {
    printf("=== HB-P8-NLP-2 ggml shared library & dynamic backends probe ===\n");
    printf("ggml version: %s (commit %s)\n", ggml_version(), ggml_commit());

    /* 1. Dynamic backend loading */
    const char * custom_dir = getenv("GGML_PROBE_BACKEND_DIR");
    if (custom_dir && custom_dir[0] != '\0') {
        printf("Loading backends from GGML_PROBE_BACKEND_DIR=%s\n", custom_dir);
        ggml_backend_load_all_from_path(custom_dir);
    } else {
        ggml_backend_load_all();
    }

    size_t reg_count_1 = ggml_backend_reg_count();
    size_t dev_count_1 = ggml_backend_dev_count();
    printf("Registered backends: %zu, devices: %zu\n", reg_count_1, dev_count_1);

    bool has_dup_reg = false;
    for (size_t i = 0; i < reg_count_1; i++) {
        ggml_backend_reg_t reg = ggml_backend_reg_get(i);
        const char * name = ggml_backend_reg_name(reg);
        printf("  backend[%zu]: %s (%zu devices)\n", i, name, ggml_backend_reg_dev_count(reg));
        for (size_t j = 0; j < i; j++) {
            if (strcmp(name, ggml_backend_reg_name(ggml_backend_reg_get(j))) == 0) {
                has_dup_reg = true;
            }
        }
    }
    for (size_t i = 0; i < dev_count_1; i++) {
        ggml_backend_dev_t dev = ggml_backend_dev_get(i);
        printf("  device[%zu]: name=%s desc=\"%s\" type=%d\n",
               i, ggml_backend_dev_name(dev), ggml_backend_dev_description(dev),
               (int)ggml_backend_dev_type(dev));
    }

    ggml_backend_reg_t cpu_reg  = ggml_backend_reg_by_name("CPU");
    ggml_backend_reg_t blas_reg = ggml_backend_reg_by_name("BLAS");
    ggml_backend_reg_t vk_reg   = ggml_backend_reg_by_name("Vulkan");

    record_check("backend_load_cpu", cpu_reg != NULL, cpu_reg ? "CPU registered" : "CPU missing");
    record_check("backend_load_blas", blas_reg != NULL, blas_reg ? "BLAS registered" : "BLAS missing");
    record_check("backend_no_duplicates_initial", !has_dup_reg, has_dup_reg ? "duplicate backend name found" : "all backend names unique");

    /* Repeated load_all() must not double-load or duplicate backends */
    if (custom_dir && custom_dir[0] != '\0') {
        ggml_backend_load_all_from_path(custom_dir);
    } else {
        ggml_backend_load_all();
    }
    size_t reg_count_2 = ggml_backend_reg_count();
    size_t dev_count_2 = ggml_backend_dev_count();
    char detail[256];
    snprintf(detail, sizeof(detail), "regs %zu->%zu, devs %zu->%zu", reg_count_1, reg_count_2, dev_count_1, dev_count_2);
    record_check("backend_load_all_idempotent", reg_count_1 == reg_count_2 && dev_count_1 == dev_count_2, detail);

    if (!cpu_reg || !blas_reg) {
        printf("FAILS=%d PASSES=%d\n", g_fails, g_passes);
        return 1;
    }

    /* Prepare deterministic reference data */
    static float  A_fp32[MAT_M * MAT_K], B_fp32[MAT_N * MAT_K];
    static float  A_q4[MAT_M * MAT_K],   B_q4[MAT_N * MAT_K];
    static double C_ref_fp32[MAT_N * MAT_M], R_ref_fp32[MAT_N * MAT_M], S_ref_fp32[MAT_N * MAT_M];
    static double C_ref_q4[MAT_N * MAT_M];

    fill_fp32_inputs(A_fp32, B_fp32);
    fill_q4_inputs(A_q4, B_q4);
    ref_matmul_f64(A_fp32, B_fp32, C_ref_fp32);
    ref_rms_norm_f64(C_ref_fp32, R_ref_fp32);
    ref_soft_max_f64(R_ref_fp32, S_ref_fp32);
    ref_matmul_f64(A_q4, B_q4, C_ref_q4);

    /* 2. CPU backend tests */
    ggml_backend_dev_t cpu_dev = ggml_backend_dev_by_name("CPU");
    ggml_backend_t cpu_be = cpu_dev ? ggml_backend_dev_init(cpu_dev, NULL) : NULL;
    record_check("cpu_backend_init", cpu_be != NULL, cpu_be ? "initialized" : "init failed");
    if (!cpu_be) {
        printf("FAILS=%d PASSES=%d\n", g_fails, g_passes);
        return 1;
    }

    static float cpu_mm[MAT_N * MAT_M], cpu_rms[MAT_N * MAT_M], cpu_sm[MAT_N * MAT_M];
    static float cpu_f16[MAT_N * MAT_M], cpu_q4[MAT_N * MAT_M];

    bool cpu_ok = run_fp32_pipeline(cpu_be, NULL, A_fp32, B_fp32, cpu_mm, cpu_rms, cpu_sm, NULL);
    if (cpu_ok) {
        double e_mm  = max_abs_err_f64(cpu_mm,  C_ref_fp32, MAT_N * MAT_M);
        double e_rms = max_abs_err_f64(cpu_rms, R_ref_fp32, MAT_N * MAT_M);
        double e_sm  = max_abs_err_f64(cpu_sm,  S_ref_fp32, MAT_N * MAT_M);
        snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_mm);
        record_check("cpu_fp32_mul_mat", e_mm < 1e-4, detail);
        snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_rms);
        record_check("cpu_fp32_rms_norm", e_rms < 1e-4, detail);
        snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_sm);
        record_check("cpu_fp32_soft_max", e_sm < 1e-4, detail);
    } else {
        record_check("cpu_fp32_pipeline", false, "graph compute failed");
    }

    if (run_typed_matmul(cpu_be, GGML_TYPE_F16, A_fp32, B_fp32, cpu_f16)) {
        double e_f16 = max_abs_err_f64(cpu_f16, C_ref_fp32, MAT_N * MAT_M);
        snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_f16);
        record_check("cpu_f16_mul_mat", e_f16 < 1e-2, detail);
    } else {
        record_check("cpu_f16_mul_mat", false, "graph compute failed");
    }

    if (run_typed_matmul(cpu_be, GGML_TYPE_Q4_0, A_q4, B_q4, cpu_q4)) {
        double e_q4 = max_abs_err_f64(cpu_q4, C_ref_q4, MAT_N * MAT_M);
        snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_q4);
        record_check("cpu_q4_0_mul_mat", e_q4 < 1e-2, detail);
    } else {
        record_check("cpu_q4_0_mul_mat", false, "graph compute failed");
    }

    /* 3. BLAS backend tests */
    ggml_backend_dev_t blas_dev = ggml_backend_dev_by_name("BLAS");
    ggml_backend_t blas_be = blas_dev ? ggml_backend_dev_init(blas_dev, NULL) : NULL;
    record_check("blas_backend_init", blas_be != NULL, blas_be ? "initialized" : "init failed");
    if (blas_be) {
        static float blas_mm[MAT_N * MAT_M], blas_rms[MAT_N * MAT_M], blas_sm[MAT_N * MAT_M];
        bool blas_supports_mm = false;
        bool blas_ok = run_fp32_pipeline(blas_be, cpu_be, A_fp32, B_fp32, blas_mm, blas_rms, blas_sm, &blas_supports_mm);
        record_check("blas_supports_fp32_gemm_64x64x64", blas_supports_mm, blas_supports_mm ? "supported" : "not supported");
        if (blas_ok) {
            double e_mm  = max_abs_err_f64(blas_mm,  C_ref_fp32, MAT_N * MAT_M);
            double e_rms = max_abs_err_f64(blas_rms, R_ref_fp32, MAT_N * MAT_M);
            double e_sm  = max_abs_err_f64(blas_sm,  S_ref_fp32, MAT_N * MAT_M);
            snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_mm);
            record_check("blas_fp32_mul_mat", e_mm < 1e-4, detail);
            snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_rms);
            record_check("blas_sched_rms_norm", e_rms < 1e-4, detail);
            snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_sm);
            record_check("blas_sched_soft_max", e_sm < 1e-4, detail);
        } else {
            record_check("blas_fp32_pipeline", false, "graph compute failed");
        }
        ggml_backend_free(blas_be);
    }

    /* 4. Vulkan backend tests (if Vulkan device enumerated) */
    if (!vk_reg) {
        printf("INFO: Vulkan backend plugin not registered (no Vulkan ICD/loader in this environment)\n");
    } else {
        size_t vk_devs = ggml_backend_reg_dev_count(vk_reg);
        printf("INFO: Vulkan backend registered with %zu device(s)\n", vk_devs);
        if (vk_devs > 0) {
            ggml_backend_dev_t vk_dev = ggml_backend_reg_dev_get(vk_reg, 0);
            printf("INFO: Testing Vulkan device[0]: %s (%s)\n",
                   ggml_backend_dev_name(vk_dev), ggml_backend_dev_description(vk_dev));
            ggml_backend_t vk_be = ggml_backend_dev_init(vk_dev, NULL);
            record_check("vulkan_backend_init", vk_be != NULL, vk_be ? ggml_backend_dev_description(vk_dev) : "init failed");
            if (vk_be) {
                static float vk_mm[MAT_N * MAT_M], vk_rms[MAT_N * MAT_M], vk_sm[MAT_N * MAT_M];
                static float vk_f16[MAT_N * MAT_M], vk_q4[MAT_N * MAT_M];
                if (run_fp32_pipeline(vk_be, NULL, A_fp32, B_fp32, vk_mm, vk_rms, vk_sm, NULL)) {
                    double e_mm     = max_abs_err_f64(vk_mm,  C_ref_fp32, MAT_N * MAT_M);
                    double e_mm_cpu = max_abs_err_f32(vk_mm,  cpu_mm,     MAT_N * MAT_M);
                    double e_rms    = max_abs_err_f64(vk_rms, R_ref_fp32, MAT_N * MAT_M);
                    double e_sm     = max_abs_err_f64(vk_sm,  S_ref_fp32, MAT_N * MAT_M);
                    snprintf(detail, sizeof(detail), "ref_err=%.2e cpu_err=%.2e", e_mm, e_mm_cpu);
                    record_check("vulkan_fp32_mul_mat", e_mm < 1e-4 && e_mm_cpu < 1e-4, detail);
                    snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_rms);
                    record_check("vulkan_fp32_rms_norm", e_rms < 1e-4, detail);
                    snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_sm);
                    record_check("vulkan_fp32_soft_max", e_sm < 1e-4, detail);
                } else {
                    record_check("vulkan_fp32_pipeline", false, "graph compute failed");
                }

                if (run_typed_matmul(vk_be, GGML_TYPE_F16, A_fp32, B_fp32, vk_f16)) {
                    double e_f16 = max_abs_err_f64(vk_f16, C_ref_fp32, MAT_N * MAT_M);
                    snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_f16);
                    record_check("vulkan_f16_mul_mat", e_f16 < 1e-2, detail);
                } else {
                    record_check("vulkan_f16_mul_mat", false, "graph compute failed");
                }

                if (run_typed_matmul(vk_be, GGML_TYPE_Q4_0, A_q4, B_q4, vk_q4)) {
                    double e_q4 = max_abs_err_f64(vk_q4, C_ref_q4, MAT_N * MAT_M);
                    snprintf(detail, sizeof(detail), "max_abs_err=%.2e", e_q4);
                    record_check("vulkan_q4_0_mul_mat", e_q4 < 1e-2, detail);
                } else {
                    record_check("vulkan_q4_0_mul_mat", false, "graph compute failed");
                }

                ggml_backend_free(vk_be);
            }
        }
    }

    ggml_backend_free(cpu_be);
    printf("FAILS=%d PASSES=%d\n", g_fails, g_passes);
    return g_fails == 0 ? 0 : 1;
}
