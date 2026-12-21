# EdenOS Shared `ggml` Tensor Compute Library (`P8-NLP-2`)

- **Upstream**: `ggml-org/ggml` tag `v1.2.0` (`4b326040f9303c302abf1ab9703261be2286b167`, MIT license) vendored under `Libraries/ggml/upstream/`.
- **Installed layout** (both `arm64` and `amd64` sysroots):
  - `/usr/lib/libggml-base.dylib`
  - `/usr/lib/libggml.dylib` (install_name `/usr/lib/libggml.dylib`)
  - `/usr/lib/ggml/libggml-cpu.dylib` (arm64 NEON/FP16/DotProd; amd64 SSE4.2-safe `-mno-avx -mno-avx2`)
  - `/usr/lib/ggml/libggml-blas.dylib` (linked to EdenOS `Accelerate.framework/.../libBLAS.dylib`)
  - `/usr/lib/ggml/libggml-vulkan.dylib` (linked to EdenOS `/usr/lib/libvulkan.1.dylib`)
  - `/usr/include/ggml*.h`, `/usr/include/gguf.h`
  - `/usr/lib/cmake/ggml/{ggml-config.cmake,ggml-config-version.cmake,ggml-targets.cmake}`
  - `/usr/lib/pkgconfig/ggml.pc`
- **Minimal EdenOS upstream patches**:
  1. `upstream/src/ggml-backend-reg.cpp`: return `.dylib` from `backend_filename_extension()` on `__APPLE__`, and short-circuit `ggml_backend_load_best()` if `ggml_backend_reg_by_name(name)` is already registered (prevents duplicate `dlopen` / upstream issue #29138).
  2. `upstream/src/CMakeLists.txt`: build dynamic backend plugins (`GGML_BACKEND_DL`) as `SHARED` (`.dylib` with `LC_ID_DYLIB`) instead of `MODULE` (`.so` bundle) on `APPLE`.
- **Build**: `tools/build-ggml.sh --arch both` (all build intermediates stay out-of-tree under `../build/ggml-build-{arm64,amd64}`).
- **Privacy & Freedom**: Pure shared compute library — zero daemons, zero telemetry, zero runtime network access, zero model downloads.
