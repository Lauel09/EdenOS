# Metal Shading Language (`newLibraryWithSource:`) facts

Clean-room record of the reference implementation's Metal source-compilation path, measured options and limits.

## Pipeline

`program -> Metal driver -> helper library-source request -> helper -> mslc process -> AIR bitcode -> SPIR-V backend`.

- On macOS, Metal sends source to a separate compiler service process. Here the helper runs the mslc tool for each library.
- The compiler is built on a vendored Metal front end (clang 19 with a Metal standard library of its own) and lowers to LLVM IR in AIR form. Built for the BSD target; the clang package comes from the system `llvm19` package.
- The compile runs in a separate process: a source that crashes the front end terminates only that compile.
- Clang 19 emits LLVM 19 bitcode with opaque pointers; the SPIR-V backend's AIR reader accepts it alongside Apple's typed-pointer bitcode.
- No container is made: the helper loads bare AIR.

## EdenOS-specific changes to the front end

- Texture reads/writes carry the read-sampler, offset and access operands; depth-format operand.
- Atomics carry the volatile flag; no sign token on load/store/exchange; compare-exchange returns the old value.
- Integer names without sign (`clz`, `ctz` with `i1`, `popcount`, `rotate`).
- Functions AIR lacks are written out: `step`, `smoothstep`, `fdim`, `cross`, `length`, `normalize`, `distance`, `reflect`, `refract`, `faceforward`.
- `copysign` maps to `llvm.copysign`.
- Threadgroup arguments become an `air.buffer` in address space 3.
- A one-word `sampler` for argument-buffer layout.
- `abs` returns `T`; SIMD-group and quad-group functions are present.

## Options and errors

- Honoured: `languageVersion`, `preprocessorMacros`, `fastMathEnabled` / `mathMode`, `libraryType` dynamic with `installName`, and `libraries` (client linking).
- Dynamic library without an `installName` returns `MTLLibraryErrorUnsupported` (code 1).
- Ignored: `preserveInvariance`, `optimizationLevel`, `mathFloatingPointFunctions`, `compileSymbolVisibility`, `maxTotalThreadsPerThreadgroup`.
- Errors use `MTLLibraryErrorDomain`, code 3 for compile failure, with clang diagnostics (`program_source:LINE:COL: error: ...`) as the description. Warnings still yield a library and no error, as measured on macOS.
- Install: mslc sits beside the helper in `/usr/local/libexec`; `EDEN_MSL` overrides the path. Clang is linked statically.

## Visible function tables

- `visible_function_table<R(A...)>` is a front-end template. A kernel or fragment argument with `[[buffer(n)]]` becomes an `air.visible_function_table` argument (a pointer in address space 1 plus a location index, like a texture).
- `t[i]` uses `air.get_function_pointer_visible_function_table`; `size()` and `is_null()` are the other two intrinsics. Calling through the pointer is an ordinary indirect call resolved by the SPIR-V backend among `[[visible]]` functions.
- Tested on EdenOS (function-table test) and in compiler smoke checks.
- Difference from Apple AIR: `air.arg_type_name` says `visible_function_table`; Apple's carries the signature. No reference AIR for a table was measured.

## Dynamic libraries facts

- `--dynamic` compiles a dynamic library: a `[[visible]]` function keeps its mangled C++ name and is listed in `!air.visible`; the helper finds exports from that.
- `--link INSTALLNAME` compiles a client: its `[[visible]]` declarations keep mangled names, and sections `air.dyld_lib_table`, `air.dyld_str_table` and `air.dyld_flat_table` (kept by `llvm.used`) list install names and called declarations.
- Without either flag, `[[visible]]` functions are linked by plain name, as function tables and linked-function sets require.
- The helper wraps a dynamic library in a metallib of file type 2 (all exports share one module), and the runtime links it into a pipeline stage at pipeline creation.
- Runtime-side facts: compile-option libraries are linked from given objects, not loaded by install name from a file; a library read from data/URL still reports executable type; clients compiled without `libraries` and linked only through preloaded libraries are refused.
- Verified by compiler smoke checks and a dynamic-library runtime test on EdenOS.

## Limits and known crashes

- Division by a literal zero (`x / 0.0f`) with safe math does not yield infinity on EdenOS: the SPIR-V backend returns other bits, while the same AIR with a runtime zero divisor yields infinity like macOS.
- The standard library is the vendored front end's, not Apple's: missing functions/types fail to compile (for example vector `mad24`).
- A function the standard library provides but the operation corpus does not call may be emitted in a form the SPIR-V backend cannot read; the pipeline then fails with `UnknownIntrinsic` or `DeclaredSignatureMismatch` naming it.
- Not tried: ray tracing, mesh shaders, imageblocks, sparse textures, indirect command encoding in shaders.
- Known front-end crash sources: `[[function_constant]]` on a parameter or struct member; an AIR function declared again with another type. The compiler dies with a signal and the program receives a compile error.
- Compilation holds the program's connection; other Metal requests from that program wait. Nothing is cached.
