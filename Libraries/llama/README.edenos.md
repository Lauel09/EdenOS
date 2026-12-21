# EdenOS Shared `llama.cpp` Inference Library (`P8-NLP-3`)

- **Upstream**: `ggml-org/llama.cpp` (MIT license), checked out out-of-tree at `../build/upstream-src/llama.cpp` and compiled out-of-tree in `../build/third_party/llama-{arm64,amd64}/` with zero build artifacts in the source tree.
- **Zero Duplicate `ggml`**: Built with `-DLLAMA_USE_SYSTEM_GGML=ON`, dynamically linked against EdenOS's shared `/usr/lib/libggml.dylib` and `/usr/lib/libggml-base.dylib` (staged by `P8-NLP-2`). Verified via `nm -gU` to export `0` `_ggml_*` symbols.
- **Installed layout** (both `arm64` and `amd64` sysroots):
  - `/usr/lib/libllama.dylib` (`install_name: /usr/lib/libllama.dylib`)
  - `/usr/include/llama.h`, `/usr/include/llama-cpp.h`
  - `/usr/lib/pkgconfig/llama.pc`
- **Architecture hygiene**:
  - `arm64`: `-march=armv8.2-a+fp16+dotprod`
  - `amd64`: `-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2` (`0` AVX/AVX2/FMA/F16C instructions verified by `objdump -d`).
- **Build**: `tools/build-llama.sh --arch both`
- **Privacy & Freedom**: Pure offline inference library — built with `-DLLAMA_CURL=OFF -DLLAMA_OPENSSL=OFF` (zero network dependencies).
