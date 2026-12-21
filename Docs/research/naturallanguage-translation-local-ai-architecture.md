# Track #43 Research Memo: On-Device Natural Language (`NaturalLanguage.framework`), Offline Translation (`Translation.framework`) & Local Open-Weight AI (`FoundationModels` / `llama.cpp` + `ggml` + `CTranslate2`/`Bergamot`)

- **Slot:** Slot #6 (Research-Only Architect)
- **Date:** 2026-12-21
- **Proposed Stage:** Stage 43 (`P8-NLP-1` .. `P8-NLP-4`) — follows Stage 42 (`Docs/fleet/ROADMAP.md:582`)
- **Status:** Proposal for Director Sign-Off (no codebase or `ROADMAP.md` edits made)
- **Core Policies:** Upstream-First, Zero GPL/LGPL/NC-Weights, Binary-Compatible Apple ABI (`arm64` + `amd64`), FREEDOM & Opt-In Privacy (strictly OFF / opt-in by default, 100% offline, user-owned models, zero telemetry/entitlements/nags/silent downloads), `P8-PERF-1` Zero-Idle Boot Discipline

---

## 1. Executive Summary

Modern unmodified macOS and SwiftUI applications increasingly link against three Apple linguistic and on-device AI frameworks: `NaturalLanguage.framework` (tokenization, language identification, tagging, embeddings, custom ML classifiers), `Translation.framework` (macOS 15+ offline neural translation), and `FoundationModels.framework` (macOS 26+ on-device LLM structured generation and tool calling). None of these three frameworks exist in EdenOS today.

Rather than vendoring overlapping ML runtimes or bloating the base OS ISO with multi-gigabyte weights, Track #43 proposes a **layered, zero-duplication, 100% permissive (`MIT`/`BSD`/`Apache-2.0`/`Unicode-3.0`) architecture** built directly on top of existing EdenOS infrastructure:

1. **Reuse In-Tree Infrastructure:** `Libraries/ICU` (`78.3`, `Unicode-3.0`) powers `NLTokenizer` and script/locale metadata with zero new dependencies; `Frameworks/Accelerate` (`P8-ACCEL-1`, dual LP64/ILP64 OpenBLAS `0.3.28`) accelerates CPU BLAS; `Frameworks/Metal` / Vulkan 1.3 (`P8-GPU-2`/`P8-GPU-3`, Venus + SwiftShader) powers GPU compute via `ggml-vulkan`; and `BSD/sbin/launchd` (`P8-PERF-1`) enforces lazy `MachServices` activation and `JetsamProperties` memory caps.
2. **Eliminate Cross-Track Duplication (Critical Findings):**
   - **Shared `Libraries/ggml/` with Stage 32 (`P8-SPEECH-3`):** `P8-SPEECH-3` (`whisper.cpp`) and Track #43 (`llama.cpp`) both depend on `ggml`. Promoting a single shared `/usr/lib/libggml.dylib` (`ggml-org/ggml v1.0.0+`, `MIT`, `-DGGML_BACKEND_DL=ON`) prevents vendoring two conflicting `ggml` trees.
   - **Shared `ONNX Runtime 1.32.0` with Stage 14 (`P8-IMG-5`):** `NLModel` and optional neural `NLTagger` (POS/NER/sentiment) reuse `/usr/lib/libonnxruntime.dylib` (`MIT`) staged by `P8-IMG-5`.
   - **Clean Boundary with Stage 19 (`P8-I18N-4`):** Narrow `P8-I18N-4` to `Hunspell`/`eden-spelld`/`NSSpellChecker`/`NSOrthography.m` and grant Track #43 (`P8-NLP-1`) exclusive ownership of `Frameworks/NaturalLanguage/**`, `Frameworks/Foundation/NSLinguisticTagger.{h,m}`, and `CFStringTokenizerCopyBestStringLanguage`.
3. **Permissive Upstream Engines:**
   - **Language ID:** `facebookresearch/fastText` `v0.9.2` (`MIT`) + `lid.176.ftz` (~917 KB, 176 languages) — zero protobuf dependency and far stronger short-text accuracy than `CLD3`.
   - **Offline Translation:** `OpenNMT/CTranslate2` (`MIT`) + `google/sentencepiece` (`Apache-2.0`) running Firefox-Translations/Bergamot Marian and OPUS-MT/NLLB quantized models (evaluated side-by-side against `browsermt/bergamot-translator` `MPL-2.0` and ONNX Runtime `MIT`).
   - **Local LLM & Embeddings:** `ggml-org/llama.cpp` `v1.2.0` (`MIT`) over shared `Libraries/ggml/` inside a strictly lazy-activated `eden-modeld` daemon (`RunAtLoad=false`, `KeepAlive=false`, idle unload, RAM-aware quantization gating) exposing both XPC (for `FoundationModels.framework` / `NLEmbedding`) and an opt-in localhost OpenAI-compatible HTTP endpoint.
4. **Small Base ISO & Dual-Arch Safety:** Base ISO ships only `< 2 MB` of tokenizer/language-ID tables (`lid.176.ftz`). Deterministic CI/QEMU gates use tiny `1–5 MB` micro-models. All native C/C++ builds enforce `-mno-avx -mno-avx2` on `amd64` TCG (with optional runtime-dispatched AVX2 plugins on bare metal) and NEON/FP16 on `arm64` HVF, with zero host/Homebrew leaks.

---

## 2. Codebase Audit & Cross-Track Reconciliation (Exact `file:line` Evidence)

### 2.1 Absent Frameworks & Foundation/CoreFoundation NLP Gaps

| Component | Audit Finding | Exact Codebase Citation |
|---|---|---|
| `Frameworks/NaturalLanguage` | **Absent** (53 directories under `Frameworks/`, none matching `NaturalLanguage`) | `/Users/ariya/eden-os/EdenOS/Frameworks/` |
| `Frameworks/Translation` | **Absent** | `/Users/ariya/eden-os/EdenOS/Frameworks/` |
| `Frameworks/FoundationModels` | **Absent** | `/Users/ariya/eden-os/EdenOS/Frameworks/` |
| `NSLinguisticTagger` | **Absent** (0 matches in `Frameworks/Foundation/`) | `Frameworks/Foundation/` |
| `NSString` linguistic helpers | `enumerateSubstringsInRange:options:usingBlock:` and `linguisticTagsInRange:scheme:options:orthography:tokenRanges:` are **absent** (0 matches) | `Frameworks/Foundation/` |
| `NSOrthography` | Cocotron implementation exists, but `-(NSString *)dominantLanguageForScript:(NSString *)script` has a **bug**: it ignores the `script` parameter and queries `[_languageMap objectForKey:[self dominantScript]]` | `Frameworks/Foundation/NSOrthography.m:52-55`, `Frameworks/Foundation/Headers/Foundation/NSOrthography.h`, compiled in `Frameworks/Foundation/Makefile:167` |
| `NSSpellServer` / `NSSpellEngine` | Stubbed in Foundation; owned by Stage 19 (`P8-I18N-4`) | `Frameworks/Foundation/NSSpellEngine.m:59,91`, `Frameworks/Foundation/Headers/Foundation/NSSpellServer.h:5,16` |
| `CFStringTokenizer` | Clean-room implementation over ICU `ubrk_open` (`UBRK_WORD`, `UBRK_SENTENCE`, `UBRK_LINE` + `Any-Latin` transliteration). Explicitly unimplemented: `kCFStringTokenizerAttributeLanguage`, `derivedSubTokens`, and `CFStringTokenizerCopyBestStringLanguage` (prints `"language guessing not implemented on ravynOS"` and returns `NULL`) | `Frameworks/CoreFoundation/A8CFStringTokenizer.c:84-90,196-201,212-214,238-241` |

### 2.2 In-Tree Reusable Infrastructure (NEVER Duplicate)

1. **ICU 78.3 (`Unicode-3.0`) — `Libraries/ICU/`**
   - `Libraries/ICU/Makefile:21-24,79-80` builds `/usr/lib/libicucore.A.dylib` (`-current_version,78.3`, `-compatibility_version,1`, `--disable-renaming`, `--with-data-packaging=library` with `icudt78l.dat`).
   - Required UAX #29 / script / locale headers are already present in-tree at `Libraries/ICU/source/common/unicode/ubrk.h`, `uloc.h`, and `uscript.h`.
   - `Frameworks/Foundation/Makefile:298` already links `-licucore` and sets `CFLAGS += -mno-avx -mno-avx2` on `x86_64`/`amd64` (`Frameworks/Foundation/Makefile:284-286`).
2. **Accelerate / OpenBLAS (`P8-ACCEL-1`) — `Frameworks/Accelerate/`**
   - `Frameworks/Accelerate/Makefile:1-31,37-40,141-175` implements the Apple umbrella topology (`Accelerate` cur `4.0.0` → `vImage` cur `627.1.1` + `vecLib` cur `1121.0.0` → `libBLAS.dylib` + `libLAPACK.dylib`, backed by dual LP64/ILP64 OpenBLAS `0.3.28`, `BSD-3-Clause`, built in `../build/third_party/math-media-{arm64,amd64}/lib/libopenblas_{lp64,ilp64}.a`, plus placeholder `libBNNS.dylib`).
   - Enforces `ARCH_EXTRA_CFLAGS = -mno-avx -mno-avx2` on `amd64` (`Frameworks/Accelerate/Makefile:25-26`).
   - Both `ggml-blas` and `CTranslate2` can link directly against `-framework Accelerate` (or `libopenblas_lp64.a`) with zero duplicate BLAS library.
3. **Metal / Vulkan 1.3 (`P8-GPU-2` / `P8-GPU-3`) — `Frameworks/Metal/` & `Libraries/VulkanMetal/`**
   - `Frameworks/Metal/Makefile:24-39` links `-leden_vkmetal` (`Libraries/VulkanMetal/{eden_vkmetal.h,indium_bridge.cpp,msl_to_spirv.cpp,vk_backend.cpp}` over Darling Indium + Iridium `0BSD` + Vulkan 1.3 / Mesa VirtIO-GPU Venus / SwiftShader), with `-mno-avx -mno-avx2` on `amd64` (`Frameworks/Metal/Makefile:36-37`).
   - `Frameworks/Metal/Metal.m:1-19,656-711,1008-1170` exposes `MTLComputeCommandEncoder` (`dispatchThreadgroups:`, `dispatchThreads:`) and `newComputePipelineStateWithFunction:`.
   - **Architectural insight:** Because EdenOS's `Metal.framework` translates MSL → SPIR-V → Vulkan 1.3 via Indium/Iridium, `llama.cpp` should target **`ggml-vulkan` directly** against EdenOS's Vulkan 1.3 loader rather than `ggml-metal` (avoiding double translation overhead, missing Metal 3 simdgroup-matrix intrinsics, and MSL→SPIR-V edge cases while running identically on VirtIO-GPU Venus and bare-metal Vulkan GPUs).
4. **`launchd` Lazy Activation & `JetsamProperties` (`P8-PERF-1`) — `BSD/sbin/launchd/`**
   - `BSD/sbin/launchd/core.c:548,593-598,733-738,877-903,3094` natively implements lazy `MachServices` on-demand spawning and full `JetsamProperties` (`JetsamPriority`, `JetsamMemoryLimit`, `ActiveHardMemoryLimit`, `InactiveHardMemoryLimit`, `ActiveSoftMemoryLimit`, `InactiveSoftMemoryLimit`).
   - `SystemLibrary/LaunchDaemons/com.apple.pboard.plist:10-42` provides the canonical `P8-PERF-1` daemon template (`RunAtLoad=false`, `KeepAlive=false`, `EnablePressuredExit=true`, `EnableTransactions=true`, `ExitTimeOut=15`, `JetsamProperties`).
   - `Docs/fleet/ROADMAP.md:570-573` defines Stage 40 (`P8-PERF-1..2`) zero-idle enforcement. `eden-modeld` will strictly follow this template so idle RAM/CPU at boot is **0 bytes / 0% CPU**.

### 2.3 Cross-Track Deduplication & Ownership Boundaries (Zero Overlap)

| Existing Track | Doc / Roadmap Reference | Overlap Risk | Resolution in Track #43 |
|---|---|---|---|
| **Stage 32 (`P8-SPEECH-3`)** | `Docs/research/speech-tts-asr-screenreader-architecture.md:120,254-267`, `Docs/fleet/ROADMAP.md:527` | `P8-SPEECH-3` plans to vendor `contrib/whisper.cpp/**` (`ggml-org/whisper.cpp >= v1.9.5`, `MIT`, `-DGGML_BLAS=ON`), which bundles its own internal `ggml`. Vendoring a second `ggml` inside `contrib/llama.cpp` would cause duplicate symbols, double binary size, and mismatched quantization/backend ABIs. | **Extract a single shared `Libraries/ggml/`** (`ggml-org/ggml v1.0.0+`, `MIT`) installed to `/usr/lib/libggml.dylib` with `-DGGML_BACKEND_DL=ON` dynamic backend plugins (`libggml-cpu.dylib`, `libggml-blas.dylib`, `libggml-vulkan.dylib`). Both `whisper.cpp` (`-DWHISPER_USE_SYSTEM_GGML=ON` / shared `ggml` target) and `llama.cpp` link `/usr/lib/libggml.dylib`. |
| **Stage 14 (`P8-IMG-5`)** | `Docs/research/imaging-pdfkit-coreimage-vision-coreml-architecture.md:229,277`, `Docs/fleet/ROADMAP.md:413` | `P8-IMG-5` already stages `contrib/onnxruntime` (`ONNX Runtime 1.32.0`, `MIT`, `/usr/lib/libonnxruntime.dylib`) for `CoreML.framework` and `Vision.framework`. | **Zero duplicate ONNX Runtime.** `NLModel` delegates `.mlmodel`/`.mlmodelc` to `CoreML.framework` and loads `.onnx` directly via `/usr/lib/libonnxruntime.dylib`. Optional neural `NLTagger` POS/NER/sentiment packs also execute on `/usr/lib/libonnxruntime.dylib`. |
| **Stage 19 (`P8-I18N-4`)** | `Docs/research/i18n-ime-text-input-layouts-spellcheck-architecture.md:208-221,267`, `Docs/fleet/ROADMAP.md:444` | `P8-I18N-4` tentatively listed `Frameworks/NaturalLanguage/**` and `Frameworks/Foundation/NSLinguisticTagger.{h,m}` alongside `Hunspell`/`eden-spelld`/`NSSpellChecker`. | **Clean ownership split:** Narrow `P8-I18N-4` strictly to `Hunspell`/`eden-spelld`/`NSSpellChecker`, `NSSpellServer`, and fixing `NSOrthography.m:52-55`. Grant Track #43 (`P8-NLP-1`) **exclusive ownership** of `Frameworks/NaturalLanguage/**`, `Frameworks/Foundation/NSLinguisticTagger.{h,m}`, `NSString` linguistic enumeration, and `CFStringTokenizerCopyBestStringLanguage` (wired to `NLLanguageRecognizer`). |

---

## 3. Apple / macOS Exact Technical Mechanisms & ABI Surface

Verified directly against the host macOS SDK `.tbd` stubs under `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/`.

### 3.1 `NaturalLanguage.framework`

- **Install Name:** `/System/Library/Frameworks/NaturalLanguage.framework/Versions/A/NaturalLanguage`
- **Compatibility / Current Version:** `compatibility-version: 1`, `current-version: 114`
- **ABI Surface (ObjC + Swift overlay):**
  - `NLTokenizer`: Wraps ICU `ubrk_*` (`Libraries/ICU`) for `NLTokenUnit` (`Word`, `Sentence`, `Paragraph`, `Document`), `setLanguage:`, `tokenRangeAtIndex:`, `tokenRangeForRange:`, `tokensForRange:`, `enumerateTokensInRange:usingBlock:` (with `NLTokenizerAttributes`: `Numeric`, `Symbolic`, `Emoji`).
  - `NLLanguageRecognizer` (and `NLCFROLanguageRecognizer` alias): `dominantLanguageForString:`, `processString:`, `reset`, `dominantLanguage`, `languageHypothesesWithMaximum:`, `languageConstraints`, `languageHints`. Maps BCP-47 / ISO 639-1/639-3 tags to `NLLanguage` string constants (`NLLanguageEnglish`, `NLLanguageUndetermined`, etc.). Backed by `fastText` (`lid.176.ftz`) + ICU `uscript_*` script prior for ultra-short strings (1–3 tokens).
  - `NLTagger`: Supports `NLTagScheme` (`TokenType`, `LexicalClass`, `NameType`, `NameTypeOrLexicalClass`, `Lemma`, `Language`, `Script`, `SentimentScore`), `tagAtIndex:unit:scheme:tokenRange:`, `tagsInRange:unit:scheme:options:tokenRanges:`, `tagHypothesesAtIndex:...`, `enumerateTagsInRange:...`, `setModels:forTagScheme:`, `setGazetteers:forTagScheme:`, `setOrthography:range:`, `dominantLanguage`.
    - **Tiered execution:** `TokenType`, `Script`, `Language`, and basic `LexicalClass` (whitespace/punctuation/number/word) execute deterministically in-process via ICU + `fastText` with zero external packs. Full POS/NER/Sentiment/Lemma execute via optional compact quantized ONNX models (`ONNX Runtime 1.32.0`) or user-supplied `NLModel`/`NLGazetteer`.
  - `NLEmbedding` & `NLContextualEmbedding` / `NLContextualEmbeddingResult`: `wordEmbeddingForLanguage:`, `sentenceEmbeddingForLanguage:`, `embeddingWithContentsOfURL:error:`, `distanceBetweenString:andString:distanceType:` (`NLDistanceTypeCosine`), `enumerateNeighborsForString:maximumCount:maximumDistance:distanceType:usingBlock:`, `vectorForString:`. Supports both static quantized `.bin`/`.vec` word vectors (mmap'd, zero-copy) and dense sentence embeddings via `eden-modeld` (`llama.cpp` embedding mode or ONNX MiniLM).
  - `NLModel` & `NLModelConfiguration`: `modelWithContentsOfURL:error:`, `modelWithMLModel:error:`, `predictedLabelForString:`, `predictedLabelHypothesesForString:maximumCount:`, `predictedLabelsForTokens:`. Supports `.mlmodel`/`.mlmodelc` via `CoreML.framework` (`P8-IMG-5`), direct `.onnx` models via `libonnxruntime.dylib`, and GGUF classifiers via `eden-modeld`.
  - `NLGazetteer` & `NLLexicon`: Fast static FST/trie dictionary lookup (`gazetteerWithContentsOfURL:error:`, `labelForString:`).
  - `NLLanguageModel` / `NLLanguageModelSession` / `NLLMLanguageModelSession`: Thin ObjC bridge to `eden-modeld` for token log-probabilities and next-token prediction.
- **Foundation Bridge (`NSLinguisticTagger` & `NSString`):**
  - Implement `NSLinguisticTagger` in `Frameworks/Foundation/NSLinguisticTagger.{h,m}` as a thin compatibility facade delegating directly to `NLTagger`/`NLTokenizer` (soft-linked or shared internal `libeden_nlp_core.dylib`), plus `NSString -enumerateSubstringsInRange:options:usingBlock:` (`NSStringEnumerationByWords`, `BySentences`, `ByParagraphs`, `ByComposedCharacterSequences`) over ICU `ubrk_*`.

### 3.2 `Translation.framework` (macOS 15+ / 26+)

- **Install Name:** `/System/Library/Frameworks/Translation.framework/Versions/A/Translation`
- **Compatibility / Current Version:** `compatibility-version: 0`, `current-version: 350`, `swift-abi-version: 7`
- **ABI Surface (Swift-first + C/ObjC XPC bridge `libeden_translate_client`):**
  - `LanguageAvailability`: `status(from:to:)` and `status(for:to:)` returning `.installed`, `.supported`, or `.unsupported`, plus `supportedLanguages`.
  - `TranslationSession`:
    - `TranslationSession.Configuration(source:target:)` (for SwiftUI `.translationTask(_:action:)` modifier).
    - `TranslationSession(installedSource:target:)` (macOS 26+ headless/non-SwiftUI initializer — critical for CLI tools, browsers, and AppKit/Harmony editors).
    - `translate(_ string: String) async throws -> TranslationSession.Response`
    - `translations(from requests: [TranslationSession.Request]) async throws -> [TranslationSession.Response]` (batch translation)
    - `translate(batch:) -> AsyncThrowingStream<TranslationSession.Response, Error>`
    - `prepareTranslation() async throws` (triggers on-demand pack download/verification with user consent)
    - `canRequestDownloads`, `cancelAllRequests()`.
  - `TranslationSession.Request` (`sourceText`, `clientIdentifier`) and `TranslationSession.Response` (`sourceLanguage`, `targetLanguage`, `sourceText`, `targetText`, `clientIdentifier`).
  - `TranslationError` (`nothingToTranslate`, `unableToIdentifyLanguage`, `unsupportedLanguagePairing`, `unsupportedSourceLanguage`, `unsupportedTargetLanguage`, `internalError`).
- **Offline Pack Storage & FREEDOM Policy:**
  - Zero Apple `MobileAsset`, zero SIP walls, zero Apple ID.
  - System-wide packs: `/Library/Application Support/EdenAI/translation-models/<src>-<tgt>/`
  - Per-user packs (override system): `~/Library/Application Support/EdenAI/translation-models/<src>-<tgt>/`
  - Each pack directory contains `manifest.json` (source/target BCP-47, engine type `ctranslate2` or `onnx`, license SPDX, SHA-256 digest, pivot language if any), quantized model weights (`model.bin` INT8), and SentencePiece vocab (`spm.model` / `vocab.json`).
  - Automatic English-pivot routing when a direct pair `<A>-<B>` is absent but `<A>-en` and `en-<B>` are installed (matches Firefox Translations behavior).

### 3.3 `FoundationModels.framework` (macOS 26+) & `eden-modeld`

- **Install Name:** `/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels`
- **Compatibility / Current Version:** `compatibility-version: 1`, `current-version: 1.0.49`, `swift-abi-version: 7`
- **ABI Surface (Swift + C/ObjC client shim `EdenAI.h`):**
  - `SystemLanguageModel.default`:
    - `availability` enum: `.available`, `.unavailable(.deviceNotEligible)`, `.unavailable(.modelNotReady)`, `.unavailable(.appleIntelligenceNotEnabled)` (mapped cleanly on EdenOS to user opt-in state and RAM eligibility, e.g., when no local GGUF model is installed or guest RAM is below the configured minimum).
    - `supportsLocale(_:)`.
  - `LanguageModelSession`:
    - `init(model:guardrails:tools:instructions:)` and `init(model:tools:transcript:)`
    - `respond(to:options:) async throws -> Response<String>`
    - `respond(to:generating:options:) async throws -> Response<T>` where `T: Generable`
    - `respond(to:schema:options:) async throws -> Response<GeneratedContent>` (`DynamicGenerationSchema`)
    - `streamResponse(to:...) -> ResponseStream<T>` (token-by-token streaming)
    - `prewarm(promptPrefix:)`
    - `transcript: Transcript` (`Prompt`, `Instructions`, `Response`, `ToolCalls`, `ToolOutput`, `TextSegment`).
  - **Constrained / Structured Output (`@Generable` & `DynamicGenerationSchema`):**
    - `FoundationModels` serializes `@Generable` types and `DynamicGenerationSchema` into a standard JSON Schema, which `eden-modeld` compiles directly into a **GBNF grammar** via `llama.cpp`'s built-in `json_schema_to_grammar()` + `llama_sampler_init_grammar()`. This guarantees 100% syntactically valid, schema-conforming JSON outputs even on small 1B–3B quantized models.
  - **Tool Calling (`protocol Tool`):**
    - Registered `Tool` definitions are injected into the prompt/grammar schema; when the model emits a structured tool-call object, `LanguageModelSession` invokes `tool.call(arguments:)` in the client process, appends `Transcript.ToolOutput`, and resumes generation.
- **`eden-modeld` Architecture, `P8-PERF-1` Zero-Idle Discipline & Jetsam Safety:**
  - **Launchd plist:** `/System/Library/LaunchDaemons/org.edenos.modeld.plist` modeled directly on `SystemLibrary/LaunchDaemons/com.apple.pboard.plist:10-42`:
    - `MachServices`: `{ "org.edenos.modeld.xpc" = true; }`
    - `RunAtLoad = false`, `KeepAlive = false`, `EnablePressuredExit = true`, `EnableTransactions = true`, `ExitTimeOut = 15`.
    - **Idle Unload Timer:** Unloads active model weights after `N` seconds of zero active XPC sessions (default `120s`, user-configurable) and exits cleanly via `xpc_transaction_end()` so resident RAM returns to **0 bytes**.
  - **RAM-Aware Model Gating & `JetsamProperties`:**
    - On startup and before `llama_model_load_from_file()`, `eden-modeld` queries `sysctlbyname("hw.memsize")` and available memory (`vm_statistics64` / `memorystatus`).
    - Hard admission policy: refuse to load any model whose estimated footprint (`file_size * 1.15 + kv_cache_bytes`) exceeds `min(50% of hw.memsize, ActiveHardMemoryLimit - 256 MiB)`.
    - On `2 GiB` QEMU VMs: automatically down-selects or restricts to micro/tiny models (`<= 512 MiB` total footprint, e.g., CI test micro-models or `Q4_K_M` 0.5B models with `n_ctx <= 1024`) and returns `.unavailable(.deviceNotEligible)` / `EDEN_AI_ERR_INSUFFICIENT_RAM` cleanly rather than triggering an OOM/Jetsam storm.
    - `JetsamProperties`: `JetsamPriority = 40` (below WindowServer/CoreServices, evictable under memory pressure), `InactiveHardMemoryLimit = 64` (MB), `ActiveSoftMemoryLimit` / `ActiveHardMemoryLimit` dynamically bounded (default cap `4096` MB on 16+ GB hosts, scaled down by boot-time or daemon self-check on low-RAM guests).
  - **Optional Local OpenAI-Compatible HTTP Endpoint:**
    - Disabled by default (`127.0.0.1:11435` opt-in via Settings / `defaults write org.edenos.modeld EnableLocalHTTP -bool true`), exposing `/v1/models`, `/v1/chat/completions`, and `/v1/embeddings` backed by the same `llama.cpp` engine — zero cloud telemetry, loopback-only.
  - **FREEDOM & Opt-In-by-Default Policy:**
    - **Strictly OFF by default:** Local AI (`FoundationModels` / `eden-modeld`) and downloadable model/translation packs are **disabled by default** (`SystemLanguageModel.default.availability` reports `.unavailable(.appleIntelligenceNotEnabled)` / opt-in disabled until the user explicitly enables it in Settings or via `eden-ai-ctl`, and `eden-modeld` never auto-starts or downloads anything in the background).
    - Directories: `/Library/Application Support/EdenAI/models/` and `~/Library/Application Support/EdenAI/models/`.
    - Any standard `.gguf` (LLM/embeddings) or `.onnx` (classifier/tagger) dropped into either directory is automatically discovered via GGUF header metadata once opted in (no code-signing, no Apple ID, no entitlement check, no Private Cloud Compute). Users pick their default model freely in System Settings or via `eden-ai-ctl`.

---

## 4. Upstream-First Permissive Engine Evaluation (ZERO GPL/LGPL)

### 4.1 Tokenization & Script/Locale (`NLTokenizer`)

| Candidate | Repo / Version | License | Binary / Data Size | Dual-Arch / SIMD | Verdict |
|---|---|---|---|---|---|
| **In-Tree `Libraries/ICU`** | `ICU 78.3` (`Libraries/ICU/Makefile:21-24`) | `Unicode-3.0` | **0 B added** (already in `/usr/lib/libicucore.A.dylib`) | `arm64` + `amd64` verified | **SELECTED.** Full UAX #29 word/sentence/grapheme `ubrk_*`, `uscript_*`, `uloc_*`. Zero new dependency. |

### 4.2 Language Identification (`NLLanguageRecognizer`)

| Candidate | Repo / Version | License | Code / Model Size | External Deps | Short-Text Accuracy | Verdict |
|---|---|---|---|---|---|---|
| **`facebookresearch/fastText`** | `https://github.com/facebookresearch/fastText` `v0.9.2` | `MIT` | ~250 KB lib + **917 KB** `lid.176.ftz` (176 langs) | **None** (pure C++11; minor `#include <cstdint>` patch for Clang 18+) | **High** (176 langs, subword n-grams + ICU script prior) | **RECOMMENDED.** Smallest C++11 footprint, zero deps, 176 languages. |
| `google/cld3` | `https://github.com/google/cld3` | `Apache-2.0` | ~440 KB (F16) / ~1.5 MB (FP32), 109 langs | **Requires `libprotobuf`** | Weak on `< 50` chars (e.g., `"Hello world"` misclassified as `ky`) | Rejected: protobuf dep + poor short-string accuracy. |
| `greyblake/whatlang-rs` | `https://github.com/greyblake/whatlang-rs` | `MIT` | ~3.6 MB repo, ~69 langs | Requires Rust toolchain | Medium | Rejected: introduces Rust into core OS C/ObjC framework build. |
| `pemistahl/lingua-rs` | `https://github.com/pemistahl/lingua-rs` | `Apache-2.0` | **~300 MB** models (75 langs) | Requires Rust toolchain | Very high | Rejected: 300 MB model size violates base ISO budget + Rust dep. |

### 4.3 POS / NER / Lemmatization (`NLTagger`)

| Candidate | Repo / Version | License | Notes | Verdict |
|---|---|---|---|---|
| **Hybrid: ICU + `ONNX Runtime 1.32.0` (`P8-IMG-5`) + FST `NLGazetteer`** | `microsoft/onnxruntime` `1.32.0` (already staged by `P8-IMG-5`) | `MIT` | Zero new runtime. Base OS handles `TokenType`/`Script`/`Language`/basic `LexicalClass` via ICU+fastText. Optional INT8 ONNX token-classification packs (e.g., DistilBERT / DeBERTa-v3-xsmall / MiniLM `MIT`/`Apache-2.0`) enable full POS/NER/Sentiment on demand. | **RECOMMENDED.** Zero duplicate runtime, zero ISO bloat, 100% permissive. |
| `ufal/udpipe` | `https://github.com/ufal/udpipe` | Code: `MPL-2.0`; **Models: `CC BY-NC-SA 4.0`** | **CRITICAL LICENSE TRAP:** Pre-trained UD models are Non-Commercial (`CC BY-NC-SA 4.0`), violating EdenOS's permissive weights policy. | Rejected for pre-trained weights; avoid dependency. |
| `mit-nlp/MITIE` | `https://github.com/mit-nlp/MITIE` | `BSL-1.0` | Permissive C++ (dlib), but legacy ~300+ MB English NER models and stagnant upstream. | Rejected: oversized legacy models. |
| `Stanford CoreNLP` / `OpenNLP` / `spaCy` | — | `GPL-3.0` / Java / Python | `GPL-3.0` prohibited; JVM/Python runtimes inappropriate for `NaturalLanguage.framework`. | **Explicitly Rejected.** |

### 4.4 Offline Neural Translation (`Translation.framework`)

| Candidate | Repo / Version | License | SIMD & `-mno-avx` `amd64` TCG Safety | Model Ecosystem | Verdict |
|---|---|---|---|---|---|
| **`OpenNMT/CTranslate2` + `google/sentencepiece`** | `https://github.com/OpenNMT/CTranslate2` `v4.5+` + `https://github.com/google/sentencepiece` `v0.2.0` | `MIT` + `Apache-2.0` | **Clean.** Supports `Accelerate` / OpenBLAS (`P8-ACCEL-1`) and `Ruy` (`Apache-2.0`) on `arm64` NEON and `amd64` `-mno-avx -mno-avx2` scalar/SSE2 baseline, plus optional runtime CPUID dispatch (`-DENABLE_CPU_DISPATCH=ON`) on bare metal. | Actively maintained; native converters for **Firefox-Translations/Bergamot Marian**, **OPUS-MT** (`CC-BY-4.0`/`MIT`), and **NLLB-200** (`CC-BY-NC` excluded; use `CC-BY-4.0`/Helsinki-NLP OPUS-MT & Mozilla Bergamot models). | **RECOMMENDED.** Active upstream, pure `MIT`/`Apache-2.0`, reuses `Accelerate`/OpenBLAS, zero `intgemm` AVX2 TCG traps. |
| `browsermt/bergamot-translator` | `https://github.com/browsermt/bergamot-translator` (wraps `marian-dev` `MIT`, `sentencepiece` `Apache-2.0`, `intgemm` `MIT`/`Apache-2.0`, `ruy` `Apache-2.0`, `simd_utils` `BSD-2-Clause`) | `MPL-2.0` | **Tricky on `amd64` TCG:** `intgemm` targets SSSE3/AVX2/AVX512 and requires patching/forcing `ruy` or scalar fallback when compiling with `-mno-avx -mno-avx2`. Also upstream `browsermt` repo last updated May 2024 (active maintenance moved into `mozilla-central`). | Native Firefox Translations `.bin` INT8 models (~15–35 MB/pair, fast shortlisted decoding). | **Strong Runner-Up** (Option B for Director sign-off if direct unmodified Firefox Translations pack binary compatibility is prioritized over `MIT` licensing and build simplicity). |
| `ONNX Runtime 1.32.0` (`P8-IMG-5`) | Already in-tree via `P8-IMG-5` | `MIT` | Already dual-arch safe (`P8-IMG-5`). | Runs quantized ONNX OPUS-MT models, but lacks native beam-search + KV-cache + Bergamot vocabulary shortlists (~3–5x slower on CPU). | **Viable Zero-Dep Fallback** (Option C if Director prefers zero new translation C++ library). |

### 4.5 Local LLM & Embeddings (`FoundationModels` & `NLEmbedding`)

| Component | Repo / Version | License | Key Capabilities | Backend Strategy |
|---|---|---|---|---|
| **Shared `Libraries/ggml/`** | `https://github.com/ggml-org/ggml` `v1.0.0+` (synchronized with `llama.cpp v1.2.0`, shipped Nov–Dec 2026) | `MIT` | Stable SemVer C API + **dynamically loadable backends (`-DGGML_BACKEND_DL=ON`)**. Single `/usr/lib/libggml.dylib` shared by **both** `whisper.cpp` (Stage 32 `P8-SPEECH-3`) and `llama.cpp` (Stage 43 `P8-NLP-3`). | 1. `libggml-cpu.dylib` (`arm64` NEON/FP16/DotProd; `amd64` `-mno-avx -mno-avx2` SSE4.2-safe baseline, plus optional bare-metal `libggml-cpu-avx2.dylib` loaded only when CPUID confirms AVX2).<br>2. `libggml-blas.dylib` → `Accelerate` / OpenBLAS (`P8-ACCEL-1`).<br>3. `libggml-vulkan.dylib` → Vulkan 1.3 loader (`P8-GPU-2`, VirtIO-GPU Venus + bare-metal GPUs). |
| **`contrib/llama.cpp/`** | `https://github.com/ggml-org/llama.cpp` `v1.2.0` | `MIT` | Stable C API (`llama.h`), GGUF mmap loading, **GBNF / JSON-Schema grammar-constrained decoding** (`json_schema_to_grammar` + `llama_sampler_init_grammar`), embeddings (`llama_get_embeddings_seq`), OpenAI-compatible HTTP server, tool-call templates. | Links `/usr/lib/libggml.dylib` (never builds a duplicate `ggml`). Single canonical `/usr/lib/libggml-vulkan.dylib` path (avoids upstream duplicate-`dlopen` issue #29138). |

**Why `ggml-vulkan` over `ggml-metal` on EdenOS:** EdenOS's `Metal.framework` (`P8-GPU-3`) translates MSL → SPIR-V → Vulkan 1.3 via Indium/Iridium (`Libraries/VulkanMetal/`). Compiling `ggml-vulkan` directly targets Vulkan 1.3 compute shaders natively without MSL translation overhead, supports both VirtIO-GPU Venus and bare-metal AMD/Intel/NVIDIA GPUs, and falls back cleanly to `ggml-cpu` + `ggml-blas` on headless/SwiftShader/TCG guests.

---

## 5. Dual-Arch Build, Model Distribution & Testing Strategy

### 5.1 Base ISO Budget vs. CI Micro-Models vs. User Downloads

| Tier | Contents | Size Budget | Where Stored |
|---|---|---|---|
| **Tier 1: Base OS ISO (Always Included)** | ICU 78.3 (already present) + `fastText` `lid.176.ftz` (917 KB, 176 languages) + `NaturalLanguage`/`Translation`/`FoundationModels` frameworks + `eden-modeld` binary + `libggml.dylib` + `libctranslate2.dylib` | **`< 2 MB` data** (zero multi-GB weights in ISO) | `/System/Library/Frameworks/`, `/System/Library/LinguisticData/fasttext/lid.176.ftz`, `/usr/lib/` |
| **Tier 2: Deterministic CI / QEMU Test Fixtures** | (a) `lid.176.ftz` (917 KB) for `NLLanguageRecognizer`; (b) tiny synthetic/distilled `~1–3 MB` CTranslate2 `en-es` micro-model for `Translation.framework`; (c) tiny `~1–4 MB` `SmolLM` / `stories260K.gguf` (`Q8_0`, 260K–15M params, MIT/Apache-2.0) for `eden-modeld` + GBNF JSON-schema conformance test | **`< 8 MB` total** (mounted via test disk / CI fixture, not baked into release ISO) | `tests/nlp/fixtures/` (fetched/cached in CI build dir, never committed as large blobs to git) |
| **Tier 3: On-Demand User Packs (FREEDOM)** | Full translation pairs (~15–35 MB each, Mozilla Bergamot / Helsinki-NLP OPUS-MT `CC-BY-4.0`/`MIT`) and user-chosen `.gguf` LLMs (e.g., Qwen2.5 / Llama / Gemma / SmolLM2 `0.5B–8B` `Q4_K_M`) & `.onnx` tagger packs | User-controlled (0 B until opted in) | `/Library/Application Support/EdenAI/{translation-models,models,tagger-models}/` and `~/Library/Application Support/EdenAI/...` |

### 5.2 Dual-Arch Compilation Discipline (`arm64` HVF + `amd64` TCG)

- **`amd64` TCG Safety (`-mno-avx -mno-avx2`):** Following `Frameworks/Accelerate/Makefile:25-26`, `Frameworks/Metal/Makefile:36-37`, and `Frameworks/Foundation/Makefile:284-286`:
  - `Libraries/ggml`: Build default `libggml-cpu.dylib` with `-DGGML_NATIVE=OFF -DGGML_AVX=OFF -DGGML_AVX2=OFF -DGGML_AVX512=OFF -DGGML_F16C=OFF -DGGML_FMA=OFF -DCMAKE_C_FLAGS="-mno-avx -mno-avx2"` so QEMU TCG (`amd64`) never hits `SIGILL`. With `-DGGML_BACKEND_DL=ON`, an optional `libggml-cpu-avx2.dylib` plugin can be built separately and loaded strictly via runtime CPUID check on bare-metal x86_64.
  - `CTranslate2` & `fastText`: Build with `-DENABLE_CPU_DISPATCH=OFF` (or strict `-mno-avx -mno-avx2` baseline) + `-DWITH_OPENBLAS=ON` pointing to EdenOS's `../build/third_party/math-media-amd64/` OpenBLAS (`P8-ACCEL-1`) and `-DWITH_MKL=OFF -DWITH_DNNL=OFF`.
- **`arm64` HVF Optimization:** Enable standard ARMv8.2-A NEON + FP16 + DotProd (`-DGGML_NATIVE=OFF` with explicit `-march=armv8.2-a+fp16+dotprod`) compatible with Apple Silicon HVF and QEMU `max`/host CPU.
- **Zero Host / Homebrew Leaks:** All third-party builds (`ggml`, `llama.cpp`, `fastText`, `CTranslate2`, `sentencepiece`) cross-compile strictly with the EdenOS sysroot (`--sysroot=$(SYSROOT)`), `-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY`, `-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY`, and post-build `otool -L` verification asserting zero `/opt/homebrew`, `/usr/local`, or host `/Library` references.

### 5.3 Host-vs-Guest Parity & QEMU Verification Gates

1. **Host-vs-Guest Parity Probe (`tests/nlp/parity_probe.m`):** Runs identical inputs on host macOS (`NaturalLanguage.framework`) and EdenOS guest (`arm64` HVF + `amd64` TCG) comparing:
   - `NLTokenizer` word/sentence token ranges across English, CJK (Japanese/Chinese), Arabic (RTL), and Emoji grapheme clusters (exact range parity via ICU UAX #29).
   - `NLLanguageRecognizer` dominant language on 10 languages (`en`, `fr`, `de`, `es`, `ja`, `zh-Hans`, `ar`, `hi`, `ru`, `ko`) + `languageHypothesesWithMaximum:3` sum `<= 1.0`.
   - `NLTagger` `TokenType`, `Script`, `Language`, and `NLGazetteer` custom entity tagging.
2. **Offline Translation Gate (`tests/nlp/translation_probe`):** Verifies `LanguageAvailability.status(from:to:)` returns `.installed` for the CI `en-es` micro-pack and `.unsupported` for missing pairs, translates single and batch requests offline (network disabled in QEMU), and confirms zero outbound sockets.
3. **Local AI / `eden-modeld` Gate (`tests/nlp/modeld_probe`):**
   - **Zero-Idle Boot Check (`P8-PERF-1`):** After fresh boot, assert `pgrep eden-modeld` returns empty (0 processes, 0 bytes RAM).
   - **Lazy XPC Activation & GBNF Structured Output:** Connect to `org.edenos.modeld.xpc`, load `stories260K.gguf`, run a JSON-Schema-constrained generation request (`{"type":"object","properties":{"title":{"type":"string"},"score":{"type":"integer"}},"required":["title","score"]}`), and assert the output parses as valid JSON conforming to the schema.
   - **Low-RAM Refusal Check:** Request a mock oversized GGUF header (declaring 8 GiB tensor footprint) on a `2 GiB` QEMU VM and assert `eden-modeld` returns `EDEN_AI_ERR_INSUFFICIENT_RAM` cleanly with zero Jetsam kill or kernel panic.
   - **Idle Unload Check:** With idle timeout set to `5s` in test config, verify `eden-modeld` unloads weights and exits cleanly after `5s` of inactivity.

---

## 6. Phased Work-Package Proposal (Proposed Stage 43: `P8-NLP-1` .. `P8-NLP-4`)

All packages are **strictly file-disjoint** from each other and from Stages 1–42 (assuming Director approves the Stage 19 `P8-I18N-4` narrowing and Stage 32 `P8-SPEECH-3` shared-`ggml` handoff).

### `P8-NLP-1`: `NaturalLanguage.framework`, `fastText` & `NSLinguisticTagger` Bridge
- **Scope:**
  - Build `contrib/fastText` (`v0.9.2`, `MIT`) and ship `lid.176.ftz` (917 KB) in base OS linguistic data.
  - Implement `Frameworks/NaturalLanguage` (`install-name: /System/Library/Frameworks/NaturalLanguage.framework/Versions/A/NaturalLanguage`, `current-version: 114`): `NLTokenizer` (ICU `ubrk_*`), `NLLanguageRecognizer` (`fastText` + ICU `uscript_*`), `NLTagger` (ICU/rule baseline + optional ONNX Runtime `P8-IMG-5` backend), `NLGazetteer`, `NLLexicon`, `NLModel` (delegating `.mlmodel` to `CoreML` and `.onnx` to `libonnxruntime.dylib`), and static `NLEmbedding`.
  - Add `Frameworks/Foundation/NSLinguisticTagger.{h,m}` + `NSString` linguistic enumeration, and wire `CFStringTokenizerCopyBestStringLanguage` (`Frameworks/CoreFoundation/A8CFStringTokenizer.c:238-241`) to `NLLanguageRecognizer`.
- **Owned Files:** `contrib/fastText/**`, `Frameworks/NaturalLanguage/**`, `Frameworks/Foundation/NSLinguisticTagger.{h,m}`, `Frameworks/Foundation/NSString+Linguistic.m`, `tests/nlp/nl_parity_probe.m` (plus targeted 5-line hook in `Frameworks/CoreFoundation/A8CFStringTokenizer.c` after `P8-I18N-4` lands).
- **Dependencies:** `Libraries/ICU` (in-tree), `P8-IMG-5` (optional soft-link to `libonnxruntime.dylib`).
- **Gates:** Dual-arch (`arm64` HVF + `amd64` TCG) build, zero Homebrew leaks (`otool -L`), host-vs-guest `NLTokenizer`/`NLLanguageRecognizer`/`NLTagger` parity probe PASS.

### `P8-NLP-2`: Shared `Libraries/ggml/` Deduplication (`ggml-cpu` + `ggml-blas` + `ggml-vulkan`)
- **Scope:**
  - Vendor `ggml-org/ggml` (`v1.0.0+`, `MIT`) as a first-class shared system library in `Libraries/ggml/`, building `/usr/lib/libggml.dylib` with `-DGGML_BACKEND_DL=ON` and dynamic plugins:
    - `/usr/lib/libggml-cpu.dylib` (`arm64` NEON/FP16/DotProd; `amd64` `-mno-avx -mno-avx2` TCG-safe)
    - `/usr/lib/libggml-blas.dylib` (linked to `Frameworks/Accelerate` / OpenBLAS `P8-ACCEL-1`)
    - `/usr/lib/libggml-vulkan.dylib` (linked to Vulkan 1.3 loader `P8-GPU-2`, single canonical path)
  - Provide clean CMake/Makefile find-package exports so both Stage 32 `P8-SPEECH-3` (`whisper.cpp`) and `P8-NLP-3` (`llama.cpp`) link `/usr/lib/libggml.dylib` with zero duplicate `ggml` symbols.
- **Owned Files:** `Libraries/ggml/**`, `tests/nlp/ggml_backend_probe.c`.
- **Dependencies:** `P8-ACCEL-1` (Accelerate/OpenBLAS), `P8-GPU-2` (Vulkan 1.3 loader).
- **Gates:** Dual-arch `arm64` HVF + `amd64` TCG matrix-multiply parity test across `ggml-cpu`, `ggml-blas`, and `ggml-vulkan` (SwiftShader/Venus), zero `SIGILL` on `amd64` TCG.

### `P8-NLP-3`: Local AI Daemon (`eden-modeld`), `llama.cpp` & `FoundationModels.framework`
- **Scope:**
  - Build `contrib/llama.cpp` (`v1.2.0`, `MIT`) linked strictly against shared `Libraries/ggml/` (`/usr/lib/libggml.dylib`).
  - Implement lazy-activated `CoreServices/eden-modeld/` + `/System/Library/LaunchDaemons/org.edenos.modeld.plist` (`RunAtLoad=false`, `KeepAlive=false`, `EnablePressuredExit=true`, `JetsamProperties`, `120s` idle unload, RAM-aware model admission gating, GGUF discovery in `/Library/Application Support/EdenAI/models/` and `~/Library/...`, opt-in loopback OpenAI HTTP API).
  - Implement `Frameworks/FoundationModels` (`install-name: /System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels`, `current-version: 1.0.49`): `SystemLanguageModel`, `LanguageModelSession`, streaming responses, GBNF/JSON-Schema `@Generable` / `DynamicGenerationSchema` structured decoding, and `Tool` calling callbacks.
  - Connect `NLEmbedding` dense sentence embeddings and `NLLanguageModelSession` in `NaturalLanguage.framework` to `eden-modeld` over XPC.
- **Owned Files:** `contrib/llama.cpp/**`, `CoreServices/eden-modeld/**`, `SystemLibrary/LaunchDaemons/org.edenos.modeld.plist`, `Frameworks/FoundationModels/**`, `usr.bin/eden-ai-ctl/**`, `tests/nlp/modeld_probe.m`.
- **Dependencies:** `P8-NLP-2` (`Libraries/ggml`), `P8-PERF-1` (`launchd` `JetsamProperties`).
- **Gates:** `P8-PERF-1` zero-idle boot check (0 processes at boot), `stories260K.gguf` GBNF JSON-schema conformance test on `arm64` HVF + `amd64` TCG, low-RAM (`2 GiB`) graceful refusal test, idle auto-exit verification.

### `P8-NLP-4`: Offline Neural Translation (`Translation.framework` + `CTranslate2` + `SentencePiece`)
- **Scope:**
  - Build `contrib/sentencepiece` (`v0.2.0`, `Apache-2.0`) and `contrib/CTranslate2` (`v4.5+`, `MIT`, linked to `Accelerate`/OpenBLAS `P8-ACCEL-1`, `-mno-avx -mno-avx2` on `amd64`).
  - Implement `Frameworks/Translation` (`install-name: /System/Library/Frameworks/Translation.framework/Versions/A/Translation`, `current-version: 350`): `LanguageAvailability`, `TranslationSession` (including macOS 26+ `init(installedSource:target:)` and SwiftUI `.translationTask`), batch translation, English-pivot routing, and on-demand pack manager reading `/Library/Application Support/EdenAI/translation-models/` and `~/Library/...` (reusing `eden-modeld` XPC worker or lightweight lazy `org.edenos.translated` helper so large translation models unload cleanly after idle).
- **Owned Files:** `contrib/sentencepiece/**`, `contrib/CTranslate2/**`, `Frameworks/Translation/**`, `tests/nlp/translation_probe.m`.
- **Dependencies:** `P8-ACCEL-1` (OpenBLAS), `P8-NLP-1` (`NLLanguageRecognizer` for auto-source language detection).
- **Gates:** Dual-arch `arm64` HVF + `amd64` TCG offline translation test with CI `en-es` micro-pack, batch translation parity, `.installed`/`.supported`/`.unsupported` status checks, zero network calls.

---

## 7. Concrete Decisions Required for Director Sign-Off

1. **Decision 1 — Shared `Libraries/ggml/` Deduplication (with Stage 32 `P8-SPEECH-3`):**
   - *Recommendation:* **Approve `P8-NLP-2`** as a shared `Libraries/ggml/` (`MIT`, `/usr/lib/libggml.dylib`, `-DGGML_BACKEND_DL=ON`) prerequisite for both `P8-SPEECH-3` (`whisper.cpp`) and `P8-NLP-3` (`llama.cpp`) so EdenOS never vendors two copies of `ggml`.
2. **Decision 2 — `NaturalLanguage` / `NSLinguisticTagger` Ownership Split (with Stage 19 `P8-I18N-4`):**
   - *Recommendation:* **Narrow `P8-I18N-4`** strictly to `Hunspell`/`eden-spelld`/`NSSpellChecker`/`NSOrthography.m`, and assign `Frameworks/NaturalLanguage/**` + `NSLinguisticTagger` exclusively to `P8-NLP-1`.
3. **Decision 3 — `NLLanguageRecognizer` Engine (`fastText` vs. `CLD3`):**
   - *Recommendation:* **`facebookresearch/fastText` `v0.9.2` (`MIT`) + `lid.176.ftz` (917 KB, 176 languages)** — zero protobuf dependency, sub-1 MB base ISO footprint, superior short-text accuracy.
4. **Decision 4 — `Translation.framework` Engine (`CTranslate2` vs. `Bergamot` vs. `ONNX Runtime`):**
   - *Recommendation:* **`OpenNMT/CTranslate2` (`MIT`) + `google/sentencepiece` (`Apache-2.0`)** over `Accelerate`/OpenBLAS (active upstream, clean `-mno-avx` `amd64` TCG support, runs converted Bergamot/OPUS-MT models). Alternative: `browsermt/bergamot-translator` (`MPL-2.0`) if unmodified Firefox Translations binary packs are preferred over `MIT` licensing and TCG simplicity.
5. **Decision 5 — `ggml` GPU Backend (`ggml-vulkan` vs. `ggml-metal`):**
   - *Recommendation:* **`ggml-vulkan`** directly over EdenOS's Vulkan 1.3 loader (`P8-GPU-2`), avoiding Indium/Iridium MSL→SPIR-V double translation overhead, with `ggml-cpu` + `ggml-blas` as TCG/headless fallback.
6. **Decision 6 — Base ISO Model Size Cap:**
   - *Recommendation:* Enforce a hard **`<= 2 MB` base-ISO linguistic data cap** (shipping only `lid.176.ftz` at ~917 KB alongside existing ICU); all translation packs, ONNX tagger models, and GGUF LLMs are strictly opt-in user downloads under `/Library/Application Support/EdenAI/` or `~/Library/Application Support/EdenAI/`, with `< 8 MB` micro-models used solely in CI/QEMU test fixtures.
