# EdenOS Speech Synthesis (TTS), On-Device Speech Recognition (ASR) & Harmony Screen Reader Architecture

**Track:** Research Track #32 (Stage 32)  
**Status:** Architecture Specification — Ready for Director Audit & Phase 8 Promotion (`P8-SPEECH-1`..`P8-SPEECH-4`)  
**Target Architectures:** Dual-Arch Parity (`arm64` HVF + `amd64`/`x86_64` TCG & bare metal)  
**Policy Compliance:** Strict **Zero-GPL** (no `espeak-ng`, no GPL phonemizers/dictionaries/utilities) & **FREEDOM** (zero TCC blocking prompts; `SFSpeechRecognizer`, microphone, and `AXUIElement` APIs always permit the owner)

---

## Executive Summary

EdenOS currently has virtually no speech synthesis, speech recognition, or screen-reader infrastructure: `SpeechSynthesis.framework` exports only a 14-line stub returning a zeroed `SpeechManagerVersion()`, `AVFAudio.framework` and `Speech.framework` do not exist, `AppKit` lacks `NSSpeechSynthesizer`/`NSSpeechRecognizer`, `/usr/bin/say` is absent, and `WebKit` has zero `window.speechSynthesis` hooks. Meanwhile, the foundational layers required to build a macOS-grade speech and accessibility stack are either already landed or architected in sibling Phase 8 stages: `HIServices` `AXUIElement`/`AXObserver` (`P8-DSK-2`, already landed at 1,428 LoC), `coreaudiod` + `AudioToolbox` (`P8-MEDIA-2/3`), shared `ONNX Runtime` (`P8-IMG-5`), `Accelerate`/OpenBLAS (`P8-ACCEL-1`), `ICU 78.3` (`P8-I18N-4`), and `NSURLSession` (`P8-NET-4`).

This memo specifies a **100% zero-GPL, upstream-first, dual-arch** speech and screen-reader architecture centered on a single LaunchAgent/daemon (`CoreServices/edenspeechd/`):

1. **Zero-Download Baseline TTS:** **CMU Flite 2.2** (`festvox/flite`, BSD-like CMU license, pure C99, ~2.5 MB `cmu_us_kal16` voice) built into the base OS image so `/usr/bin/say`, `AVSpeechSynthesizer`, `NSSpeechSynthesizer`, `SpeechSynthesis`, and the screen reader work out of the box with zero network access and exact word-boundary callbacks.
2. **Zero-GPL High-Quality Neural TTS (On-Demand):** **`k2-fsa/sherpa-onnx` v2.0.4** (`Apache-2.0` — which explicitly **removed `espeak-ng` and `piper-phonemize` in v2.0.0** via PR #4055) linked against EdenOS's **shared `libonnxruntime.dylib`** (`MIT`, from `P8-IMG-5`), running **`hexgrad/Kokoro-82M` v1.0** (`Apache-2.0` weights, 82M params, 54 voices, ~88 MB INT8) fed by a **pure permissive C/C++ G2P** (**CMUdict** BSD + **Flite 2.2 LTS rules** + **ICU 78.3** text normalization + optional **OpenJTalk** `BSD-3-Clause` for Japanese). GPLv3 `espeak-ng`, `OHF-Voice/piper1-gpl`, `OpenRAIL-M` Supertonic weights, and proprietary KittenTTS 2 are explicitly rejected.
3. **Dual-Mode On-Device ASR (`Speech.framework`):** **`sherpa-onnx` v2.0.4** streaming Zipformer transducer (`sherpa-onnx-streaming-zipformer-en-2023-06-26`, `Apache-2.0`, ~70 MB INT8) for low-latency (`160–320 ms`) partial hypotheses in `SFSpeechAudioBufferRecognitionRequest`, paired with **`ggml-org/whisper.cpp` >= v1.9.5** (`MIT`, core library only with `WHISPER_FFMPEG=OFF` and `WHISPER_BUILD_EXAMPLES=OFF` to avoid GPL-2.0 `examples/ffmpeg-transcode.cpp` and CVE-2026-150756 in `whisper-server`) over `Accelerate`/OpenBLAS (`P8-ACCEL-1`) for high-accuracy multilingual file transcription (`SFSpeechURLRecognitionRequest`).
4. **Harmony Screen Reader (`CoreServices/HarmonyVoiceOver/`):** Consumes the already-landed `P8-DSK-2` `AXUIElement`/`AXObserver` Mach IPC transport, binds global `Cmd+F5` toggle and `Ctrl+Opt` (`VO`) navigation chords, renders a Retina `2x` Harmony focus-ring overlay via `SkyLightServer`/`AppKit`, and drives interruptible utterances into `edenspeechd`, controlled from a new `SystemSettings` **Accessibility → Spoken Content / VoiceOver / Dictation** pane.

---

## 1. Current EdenOS Codebase Audit

Every claim below was verified directly against `/Users/ariya/eden-os/EdenOS` and the host macOS SDK (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`).

| Subsystem / Framework | Current In-Tree Files (`file:line`) | Current State & Gaps |
|---|---|---|
| **`AVFAudio.framework`** | **Absent** (`Frameworks/AVFAudio/` does not exist; `Frameworks/Makefile:26-62` has no `AVFAudio` target). | Missing entirely. No `AVSpeechSynthesizer`, `AVSpeechUtterance`, `AVSpeechSynthesisVoice`, `AVSpeechSynthesizerDelegate`, `AVSpeechSynthesisMarker`, or `writeUtterance:toBufferCallback:`. |
| **`AVFoundation.framework`** | `Frameworks/AVFoundation/Makefile:1-39`, `AVFoundation.h:1-21`, `AVAudio.m:1-1910`, `AVAudioBuffer.h:1-45`, `AVAssetPlayer.m:46-419`. | Implements `AVAudioFormat`, `AVAudioBuffer`, `AVAudioPCMBuffer`, `AVAudioFile`, `AVAudioPlayer`, `AVAudioEngine`, `AVPlayer`, `AVCaptureDevice` directly inside `AVFoundation` (`-current_version 2.0.0`, `Makefile:30`). Does **not** re-export `AVFAudio.framework` and contains zero `AVSpeech*` classes. |
| **`ApplicationServices` / `SpeechSynthesis.framework`** | `Frameworks/ApplicationServices/SpeechSynthesis/SpeechSynthesis.h:1-7`, `SpeechSynthesis.c:1-14`, `Makefile:1-18`; re-exported by `Frameworks/ApplicationServices/Makefile:17,55`. | Install name (`/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/SpeechSynthesis.framework/Versions/A/SpeechSynthesis`) and umbrella re-export are wired, but implementation is a **1-symbol stub**: only `SpeechManagerVersion()` returning `{0,0,0,0}` (`SpeechSynthesis.c:11-14`). Missing all ~85 C API symbols (`NewSpeechChannel`, `SpeakCFString`, `StopSpeech`, `PauseSpeechAt`, `CountVoices`, `GetVoiceInfo`, `SetSpeechProperty`, `kSpeech*`). |
| **`AppKit.framework` Speech** | `Frameworks/AppKit/` (grep across tree returned zero matches for `NSSpeech*`). | Missing `NSSpeechSynthesizer`, `NSSpeechSynthesizerDelegate`, `NSSpeechRecognizer`, `NSSpeechRecognizerDelegate`, and all `NSVoice*`/`NSSpeech*` attribute/property constants. |
| **`Speech.framework` (ASR)** | **Absent** (`Frameworks/Speech/` does not exist). | Missing `SFSpeechRecognizer`, `SFSpeechRecognitionRequest`, `SFSpeechAudioBufferRecognitionRequest`, `SFSpeechURLRecognitionRequest`, `SFSpeechRecognitionTask`, `SFSpeechRecognitionResult`, `SFTranscription`, `SFTranscriptionSegment`, `SFSpeechErrorDomain`. |
| **`/usr/bin/say` CLI** | **Absent** (`BSD/usr.bin/say` does not exist; `BSD/usr.bin/Makefile:19-24` has no `say` leaf). | Missing CLI (`-v`, `-r`, `-o`, `--file-format`, `--data-format`, `-f`, `-i`, `--progress`, `-a`). |
| **`WebKit.framework` Web Speech** | `Frameworks/WebKit/` (grep returned zero matches for `speechSynthesis`/`SpeechRecognition`). | No `window.speechSynthesis` platform bridge (`PlatformSpeechSynthesizer`) wired to `AVSpeechSynthesizer` / `edenspeechd`. |
| **`HIServices` Accessibility (`P8-DSK-2`)** | `Frameworks/ApplicationServices/HIServices/HIServices.c:27-1387` (1,428 LoC), `AXUIElement.h:1-200`, `AXValue.h:1-42`, `AXError.h:1-36`. | **Already landed!** Exports `AXAPIEnabled`, `AXIsProcessTrusted`, `AXIsProcessTrustedWithOptions` (FREEDOM), `AXUIElementCreateSystemWide`, `AXUIElementCreateApplication`, `AXUIElementCopyAttributeValue`, `AXUIElementPerformAction`, `AXUIElementCopyElementAtPosition`, `AXObserverCreate`, `AXObserverAddNotification`, `AXValueCreate`. Harmony VoiceOver builds directly on this without modifying `HIServices`. |
| **`AudioToolbox` / `CoreAudio`** | `Frameworks/AudioToolbox/{AudioConverter.c,AudioQueue.c,AudioUnit.c,FFmpegBridge.c}`, `Frameworks/CoreAudio/{AudioHardware.c,HALEngine.c}`. | `AVAudioPCMBuffer` (`AVFoundation/AVAudioBuffer.h:16-28`) and `AudioConverter` already exist; `P8-MEDIA-2` (`coreaudiod`) and `P8-MEDIA-3` (shared `FFmpeg n7.1.2` `libswresample` + lock-free `AudioQueue`/`AudioUnit`) provide the RT audio output and resampling substrate. |
| **`SystemSettings.app`** | `CoreServices/SystemSettings/SSAppController.m:259-295`, `SSPaneViews.m:1129-1264`. | Currently registers 7 panes (`About`, `Appearance`, `Displays`, `Sound`, `Network`, `Keyboard`, `Users`, `SSAppController.m:295`). No `Accessibility` pane exists yet. |

---

## 2. Apple macOS Architecture & ABI Fidelity Analysis

### 2.1 Framework Re-Export Topology & Host macOS SDK `.tbd` Verification

Inspected directly from `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`:

1. **`AVFAudio.framework` ↔ `AVFoundation.framework`:**
   - `AVFAudio.tbd`:
     - `install-name: '/System/Library/Frameworks/AVFAudio.framework/Versions/A/AVFAudio'`
     - Compatibility history: `$ld$previous$/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation$$1$1.0$11.3$$` (apps compiled against macOS < 11.3 link `AVFoundation`; newer apps link `AVFAudio` directly).
     - Exported ObjC classes: `AVSpeechSynthesizer`, `AVSpeechUtterance`, `AVSpeechSynthesisVoice`, `AVSpeechSynthesisMarker`, `AVSpeechSynthesisProviderAudioUnit`, `AVSpeechSynthesisProviderRequest`, `AVSpeechSynthesisProviderVoice`.
     - Exported symbols: `_AVSpeechUtteranceMinimumSpeechRate`, `_AVSpeechUtteranceMaximumSpeechRate`, `_AVSpeechUtteranceDefaultSpeechRate`, `_AVSpeechSynthesisVoiceIdentifierAlex`, `_AVSpeechSynthesisIPANotationAttribute`, `_AVSpeechSynthesisAvailableVoicesDidChangeNotification`.
   - `AVFoundation.tbd`:
     - `install-name: '/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation'`, `current-version: 2`.
     - `reexported-libraries` includes `'/System/Library/Frameworks/AVFAudio.framework/Versions/A/AVFAudio'`.
   - **EdenOS ABI Rule:** Move/host `AVSpeech*` (and eventually `AVAudio*` re-exports) in `Frameworks/AVFAudio/` with install-name `/System/Library/Frameworks/AVFAudio.framework/Versions/A/AVFAudio`, and add `-Wl,-reexport_framework,AVFAudio` to `Frameworks/AVFoundation/Makefile` so binaries linked against either `AVFAudio` or `AVFoundation` resolve `AVSpeech*` seamlessly.

2. **`ApplicationServices/SpeechSynthesis.framework`:**
   - `SpeechSynthesis.tbd`:
     - `install-name: '/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/SpeechSynthesis.framework/Versions/A/SpeechSynthesis'`
     - `parent-umbrella: ApplicationServices` (already re-exported in `Frameworks/ApplicationServices/Makefile:17`).
     - Core C symbols required by macOS apps, `AppKit`, and `/usr/bin/say`: `NewSpeechChannel`, `DisposeSpeechChannel`, `SpeakCFString`, `SpeakString`, `SpeakText`, `SpeakBuffer`, `StopSpeech`, `StopSpeechAt`, `PauseSpeechAt`, `ContinueSpeech`, `SpeechBusy`, `SpeechBusySystemWide`, `CountVoices`, `GetIndVoice`, `GetVoiceInfo`, `GetVoiceDescription`, `MakeVoiceSpec`, `MakeVoiceSpecForIdentifierString`, `CopyIdentifierStringForVoiceSpec`, `CopyIdentifierStringForPreferredVoiceWithLocale`, `SetSpeechRate`, `GetSpeechRate`, `SetSpeechPitch`, `GetSpeechPitch`, `SetSpeechProperty`, `CopySpeechProperty`, `CopyPhonemesFromText`, `SpeechManagerVersion`, plus `kSpeechRateProperty`, `kSpeechPitchBaseProperty`, `kSpeechVolumeProperty`, `kSpeechCurrentVoiceProperty`, `kSpeechOutputToFileURLProperty`, `kSpeechOutputToExtAudioFileProperty`, `kSpeechOutputToAudioDeviceProperty`, `kSpeechWordCFCallBack`, `kSpeechSpeechDoneCallBack`, `kSpeechStatusProperty`.

3. **`AppKit.framework` (`NSSpeechSynthesizer` & `NSSpeechRecognizer`):**
   - `AppKit.tbd` exports ObjC classes `NSSpeechSynthesizer` and `NSSpeechRecognizer`, plus `NSVoiceName`, `NSVoiceIdentifier`, `NSVoiceAge`, `NSVoiceGender`, `NSVoiceDemoText`, `NSVoiceLocaleIdentifier`, `NSVoiceGenderMale`/`Female`/`Neuter`/`Neutral`, and `NSSpeech*Property` keys.
   - `NSSpeechSynthesizer` is a thin Objective-C facade over `SpeechSynthesis` / `edenspeechd` (supporting `startSpeakingString:`, `startSpeakingString:toURL:`, `stopSpeakingAtBoundary:`, `pauseSpeakingAtBoundary:`, `continueSpeaking`, `rate`, `volume`, `availableVoices`, `attributesForVoice:`, and delegate callbacks `speechSynthesizer:willSpeakWord:ofString:` / `didFinishSpeaking:`).

4. **`Speech.framework` (On-Device ASR):**
   - `Speech.tbd`:
     - `install-name: '/System/Library/Frameworks/Speech.framework/Versions/A/Speech'`
     - Exported ObjC classes: `SFSpeechRecognizer`, `SFSpeechRecognitionRequest`, `SFSpeechAudioBufferRecognitionRequest`, `SFSpeechURLRecognitionRequest`, `SFSpeechRecognitionTask`, `SFSpeechRecognitionResult`, `SFTranscription`, `SFTranscriptionSegment`, `SFSpeechRecognitionMetadata`, `SFVoiceAnalytics`, `SFAcousticFeature`.
     - Exported symbols: `_SFSpeechErrorDomain`, `_SFSpeechErrorCodeNoModel`, `_SFSpeechErrorCodeNoSpeechDetected`, `_SFSpeechErrorCodeAudioDisordered`, `_SFSpeechErrorCodeIncompatibleAudioFormats`.
   - **FREEDOM Policy:** `[SFSpeechRecognizer authorizationStatus]` MUST always return `SFSpeechRecognizerAuthorizationStatusAuthorized` (`3`), and `[SFSpeechRecognizer requestAuthorization:]` MUST invoke its handler immediately with `SFSpeechRecognizerAuthorizationStatusAuthorized` without spawning any TCC modal dialog.

### 2.2 TTS Synthesis Pipeline, Word-Boundary Highlighting & Offline Render
On macOS, `AVSpeechSynthesizer`, `NSSpeechSynthesizer`, `SpeechSynthesis`, and `/usr/bin/say` all serialize utterances to `speechsynthesisd` (`com.apple.speech.synthesis.speechsynthesisd`):
- **Utterance Queue & Interrupts:** Each client channel holds a FIFO queue of utterances. `AVSpeechBoundaryImmediate` / `NSSpeechImmediateBoundary` / `kImmediate` flushes the ring buffer and stops playback within `< 20 ms`; `AVSpeechBoundaryWord` finishes the active word before halting; `pauseSpeakingAtBoundary:` / `continueSpeaking` suspends/resumes the `coreaudiod` playback stream without dropping queued PCM.
- **Word-Boundary Callbacks (`willSpeakRangeOfSpeechString:utterance:` / `kSpeechWordCFCallBack` / `say -i`):** Every synthesis engine must emit `(utf16_location, utf16_length, sample_offset)` markers alongside generated PCM chunks. `edenspeechd` aligns marker sample offsets to the `coreaudiod` playback clock (`AudioTimeStamp.mSampleTime`) so callbacks fire in lockstep with audible speech rather than at batch-synthesis time.
- **Offline PCM Rendering (`writeUtterance:toBufferCallback:` & `say -o`):** Bypasses `coreaudiod` completely, streaming `AVAudioPCMBuffer` chunks (float32 or int16 at the voice's native sample rate, or resampled via `AudioConverter` to the requested `--data-format`) directly to the caller's block or `ExtAudioFile` (`AIFF` default, `WAV`/`CAF`/`M4A` via `AudioToolbox`/`FFmpegBridge`).

### 2.3 ASR Ingestion Pipeline (`SFSpeechRecognizer`)
- **Live Audio (`SFSpeechAudioBufferRecognitionRequest`):** Apps tap `AVAudioEngine.inputNode` (typically 48 kHz or 44.1 kHz stereo/mono float32) and call `appendAudioPCMBuffer:`. `Speech.framework` resamples incoming buffers to **16 kHz mono float32** using in-tree `AudioToolbox` `AudioConverter` (backed by `P8-MEDIA-3` shared `libswresample`) and streams 320-sample (`20 ms`) frames over XPC shared memory (`mach_vm_remap`) to `edenspeechd`.
- **File Audio (`SFSpeechURLRecognitionRequest`):** Decodes any supported container (`WAV`, `AIFF`, `CAF`, `MP3`, `M4A`, `FLAC`) via `AVAudioFile` / `ExtAudioFile` (`AudioToolbox`), resamples to 16 kHz mono float32, and submits to the ASR worker.
- **Hypotheses & Segments:** Streaming Zipformer emits incremental `SFSpeechRecognitionResult` (`isFinal == NO`) every `160–320 ms` when `shouldReportPartialResults == YES`, followed by a final result (`isFinal == YES`) with per-word `SFTranscriptionSegment` (`substring`, `substringRange`, `timestamp`, `duration`, `confidence`, `alternativeSubstrings`).

### 2.4 VoiceOver / Screen Reader Architecture
On macOS, VoiceOver runs as a user-session LaunchAgent (not inside `WindowServer`) that:
1. Subscribes via `AXObserverCreate` + `AXObserverAddNotification` (`Frameworks/ApplicationServices/HIServices/HIServices.c:1335-1387`) to `AXFocusedApplicationChanged`, `AXFocusedUIElementChanged`, `AXFocusedWindowChanged`, `AXValueChanged`, `AXSelectedTextChanged`, `AXTitleChanged`, and `AXUIElementDestroyed`.
2. Maintains a virtual **VoiceOver cursor** (`AXUIElementRef`) independent of keyboard focus, walking `AXChildren`, `AXParent`, `AXRole`, `AXSubrole`, `AXTitle`, `AXDescription`, `AXValue`, `AXEnabled`, and `AXPosition`/`AXSize` (`AXValueGetValue` `kAXValueTypeCGPoint`/`CGSize`).
3. Renders a click-through, non-activating **focus-ring halo overlay** (`NSWindow` with `ignoresMouseEvents = YES`, `level = NSScreenSaverWindowLevel` / `kCGAssistiveTechHighWindowLevel`, transparent background, Harmony accent stroke + soft glow matching Light/Dark `NSAppearance`) positioned around the focused element's `AXFrame`.
4. Interrupts any in-flight utterance immediately (`AVSpeechBoundaryImmediate`) on focus change and speaks a concise, structured description (`"<Title>, <RoleDescription>, <Value/State>"`).

---

## 3. Upstream-First Permissive Engine & License Audit (STRICT ZERO-GPL)

### 3.1 The GPL Phonemizer Trap & Rejected Engines

Many popular open-source TTS projects appear permissively licensed on their GitHub front page while silently linking **GPLv3 `espeak-ng`** for grapheme-to-phoneme (G2P) conversion or shipping non-permissive model weights. EdenOS **strictly rejects** all of the following:

| Component | Upstream URL | Code License | Weights / Deps License | Verdict & Exact Reason |
|---|---|---|---|---|
| **`espeak-ng`** | `https://github.com/espeak-ng/espeak-ng` | **`GPL-3.0-or-later`** | `GPL-3.0` | **REJECTED** — Violates EdenOS zero-GPL policy. |
| **`rhasspy/piper-phonemize`** | `https://github.com/rhasspy/piper-phonemize` | `MIT` (wrapper) | **`GPL-3.0` (`espeak-ng`)** | **REJECTED** — Archived July 10, 2025; directly links GPLv3 `espeak-ng`. |
| **`OHF-Voice/piper1-gpl`** | `https://github.com/OHF-Voice/piper1-gpl` | **`GPL-3.0`** | `MIT` / mixed voices | **REJECTED** — Successor to Piper; explicitly GPLv3 due to embedded `espeak-ng`. |
| **`KittenML/KittenTTS` (v2)** | `https://github.com/KittenML/KittenTTS` | `Apache-2.0` (v0.8) / **Proprietary (v2)** | **Stellon Labs Community License** | **REJECTED** — Non-OSI / non-permissive community license on v2. |
| **`supertone-oss-archive/supertonic` (v2/v3)** | `https://github.com/supertone-oss-archive/supertonic` | `MIT` (archived) | **`OpenRAIL-M`** (use-restricted) | **REJECTED** — Repo archived (unmaintained) and weights carry OpenRAIL-M behavioral restrictions (fails strict OSI permissive allowlist). |
| **`whisper.cpp` `examples/ffmpeg-transcode.cpp` & `whisper-server`** | `https://github.com/ggml-org/whisper.cpp` | **`GPL-2.0`** (`examples/ffmpeg-transcode.cpp`, Issue #3838) | `MIT` (core `libwhisper` + Whisper weights) | **PARTIAL EXCLUSION** — Core `libwhisper`/`libggml` is pure `MIT`, but EdenOS **MUST** build with `-DWHISPER_FFMPEG=OFF -DWHISPER_BUILD_EXAMPLES=OFF -DWHISPER_BUILD_SERVER=OFF` (also avoids CVE-2026-150756 in `whisper-server`). |

### 3.2 Approved 100% Permissive (Zero-GPL) Upstream Stack

| Role | Upstream Project & Pinned Tag/Commit | Upstream URL | Code SPDX | Weights / Data SPDX | Dual-Arch (`arm64` + `amd64`) & Footprint Notes |
|---|---|---|---|---|---|
| **1. Baseline Zero-Download TTS & LTS G2P** | **CMU Flite `v2.2`** | `https://github.com/festvox/flite` (tag `v2.2`) | `MIT-CMU` (BSD-like `COPYING`) | `MIT-CMU` (`cmu_us_kal16` / `cmu_us_slt`) | Pure C99, zero external deps. `cmu_us_kal16` (16 kHz diphone) ~2.5 MB; optional `cmu_us_slt.flitevox` (clustergen) ~16 MB. Native `cst_relation` Word/Segment timestamps. Compiles cleanly with `-O2` on `arm64` & baseline `x86-64`. |
| **2. Neural TTS & Streaming ASR Runtime** | **`k2-fsa/sherpa-onnx` `v2.0.4`** | `https://github.com/k2-fsa/sherpa-onnx` (tag `v2.0.4`, post-PR #4055 / commit `0b36476`) | **`Apache-2.0`** (100% pure — `espeak-ng` & `piper-phonemize` **removed in v2.0.0**) | Per-model (allowlisted below) | C++17 CMake library linking EdenOS's **shared `libonnxruntime.dylib`** (`MIT`, staged by `P8-IMG-5`, `-DSHERPA_ONNX_USE_SYSTEM_ONNXRUNTIME=ON`). Zero duplicate ONNX Runtime. |
| **3. Neural TTS Model (On-Demand)** | **`hexgrad/Kokoro-82M` `v1.0`** (ONNX INT8 / FP32) | `https://huggingface.co/hexgrad/Kokoro-82M` (rev `model-files-v1.0`, SHA-256 `496dba11...`) | `Apache-2.0` (`hexgrad/kokoro`) | **`Apache-2.0`** (public domain + CC-BY-3.0/4.0 + synthetic) | 82M params, StyleTTS2 + iSTFTNet, 24 kHz mono float32, 54 voices (`voices-v1.0.bin` 28 MB). INT8 ONNX ~88 MB (RAM ~180 MB — fits comfortably in 2 GiB QEMU guests); FP32 ~325 MB. |
| **4. Zero-GPL G2P Lexicons** | **CMUdict** + **Flite 2.2 LTS** + **ICU 78.3** (+ optional **OpenJTalk**) | `https://github.com/cmusphinx/cmudict` (`7479086`), in-tree `libicucore` (`P8-I18N-4`), `https://open-jtalk.sourceforge.net/` | `BSD-2-Clause` / `MIT-CMU` / `Unicode-3.0` / `BSD-3-Clause` | `BSD-2-Clause` / `BSD-3-Clause` | Pure C/C++ ARPAbet→Kokoro IPA mapper (`~400 LoC`): ICU 78.3 `UBreakIterator` + number/date expansion → CMUdict 134k-word lookup → Flite 2.2 LTS rules for OOV words → feeds `sherpa-onnx` `GenerationConfig::tokens`. Zero `espeak-ng`, zero Python. |
| **5. Streaming Live ASR Model (On-Demand)** | **`sherpa-onnx-streaming-zipformer-en-2023-06-26`** (INT8) | `https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models` | `Apache-2.0` | **`Apache-2.0`** | ~66M params, INT8 ~70 MB on disk, ~160 MB RSS. True chunked streaming transducer emitting partial hypotheses every `160–320 ms` with per-token timestamps for `SFSpeechAudioBufferRecognitionRequest`. |
| **6. Offline / Multilingual ASR Engine** | **`ggml-org/whisper.cpp` `>= v1.9.5`** (fixes CVE-2026-110810) | `https://github.com/ggml-org/whisper.cpp` (tag `v1.9.5+`) | **`MIT`** (`libwhisper` + `libggml` only; `WHISPER_FFMPEG=OFF`, `EXAMPLES=OFF`, `SERVER=OFF`) | **`MIT`** (`ggml-tiny.en-q5_1.bin` ~31 MB, `ggml-base.en-q5_1.bin` ~57 MB) | Uses `GGML_BLAS=ON` linked to EdenOS `Accelerate.framework` (`P8-ACCEL-1` OpenBLAS) + optional `GGML_VULKAN=ON` (`P8-GPU-2`) / `GGML_METAL=ON` (`P8-GPU-3`). On `amd64`, compile baseline `x86-64` (`-mno-avx -mno-avx2`) for QEMU TCG safety with runtime CPUID dispatch (`GGML_BACKEND_DL=ON`) for bare-metal AVX2. |
| **7. Audio Resampling & I/O** | **In-tree `AudioToolbox` / `CoreAudio` / `libswresample`** | In-tree (`P8-MEDIA-2`, `P8-MEDIA-3`) | `MPL-2.0` / `LGPL-2.1` (shared `.dylib`) | N/A | **Zero duplicate resamplers.** All 48/44.1 kHz ↔ 16 kHz (ASR) and 16/24 kHz ↔ 48 kHz (TTS→`coreaudiod`) conversions use `AudioConverterFillComplexBuffer` / shared `libswresample.dylib`. |

### 3.3 ASR Comparison: `sherpa-onnx` Zipformer vs. `whisper.cpp` in 2 GiB QEMU Guests

| Metric | `sherpa-onnx` Streaming Zipformer (`en`, INT8) | `whisper.cpp` (`tiny.en-q5_1` / `base.en-q5_1`) |
|---|---|---|
| **Streaming Partial Hypotheses** | **Native** (`160–320 ms` chunk latency, ideal for live `SFSpeechAudioBufferRecognitionRequest`) | Batch 30 s window (simulated streaming via sliding window has `1–3 s` lag & re-decode jitter) |
| **Peak RSS (2 GiB QEMU Guest)** | `~160–220 MiB` | `~130 MiB` (`tiny.en-q5_1`) / `~260 MiB` (`base.en-q5_1`) |
| **Model Download Size** | `~70 MB` (`en`) | `~31 MB` (`tiny.en`) / `~57 MB` (`base.en`) / `~148 MB` (`small` multilingual) |
| **Multilingual Coverage** | Per-language models (`en`, `zh`, `de`, `fr`, `es`, `ko`, `ja`, etc.) | Single multilingual model covers 99 languages |
| **Word Timestamps (`SFTranscriptionSegment`)** | Native frame-aligned token timestamps | Native DTW / token-level timestamps (`token_timestamps = true`) |
| **EdenOS Routing Rule** | **Default for live streaming** (`SFSpeechAudioBufferRecognitionRequest` when `shouldReportPartialResults == YES`) | **Default for offline files** (`SFSpeechURLRecognitionRequest`) and multilingual locales without a streaming Zipformer model |

---

## 4. Proposed EdenOS Architecture & Daemon Topology

```
┌──────────────────────────────────────────────────────────────────────────────┐
│  User Apps, WebKit (window.speechSynthesis), /usr/bin/say, HarmonyVoiceOver │
├──────────────┬───────────────────┬──────────────────┬────────────────────────┤
│ AVFAudio.fw  │ SpeechSynthesis   │ AppKit.fw        │ Speech.framework       │
│ (re-exported │ (ApplicationSvcs  │ NSSpeechSynth +  │ SFSpeechRecognizer     │
│  by AVFound) │  sub-framework)   │ NSSpeechRecog    │ (FREEDOM: .authorized) │
└──────┬───────┴─────────┬─────────┴────────┬─────────┴───────────┬────────────┘
       │                 │                  │                     │
       └─────────────────┴────────┬─────────┴─────────────────────┘
                                  │ Mach / XPC (`com.apple.speech.synthesis.speechsynthesisd`
                                  │           & `com.apple.speech.recognition.edenspeechd`)
                                  ▼
┌──────────────────────────────────────────────────────────────────────────────┐
│                 CoreServices/edenspeechd/ (LaunchAgent)                      │
│  ┌───────────────────────┐ ┌─────────────────────┐ ┌──────────────────────┐  │
│  │ Voice & Model Registry│ │ Utterance Queue &   │ │ ASR Session Manager  │  │
│  │ /System/Library/Speech│ │ Word-Boundary Clock │ │ 16kHz Shm Ring       │  │
│  │ ~/Library/Speech      │ │ (Interrupt/Pause)   │ │ Partial+Final Events │  │
│  └───────────┬───────────┘ └──────────┬──────────┘ └──────────┬───────────┘  │
│              │                        │                       │              │
│  ┌───────────▼───────────┐ ┌──────────▼──────────┐ ┌──────────▼───────────┐  │
│  │ Baseline TTS Engine   │ │ Neural TTS Engine   │ │ Dual ASR Engines     │  │
│  │ CMU Flite 2.2 (C99)   │ │ sherpa-onnx 2.0.4   │ │ 1. sherpa-onnx Zipf. │  │
│  │ (Zero-download, 2.5MB)│ │ + Kokoro-82M (Ap-2) │ │ 2. whisper.cpp 1.9.5+│  │
│  │                       │ │ + Zero-GPL G2P      │ │    (MIT, Accelerate) │  │
│  └───────────┬───────────┘ └──────────┬──────────┘ └──────────┬───────────┘  │
└──────────────┼────────────────────────┼───────────────────────┼──────────────┘
               │ Shared Libraries (Zero Duplication):           │
               ├── libonnxruntime.dylib (P8-IMG-5, MIT)         │
               ├── Accelerate.framework / OpenBLAS (P8-ACCEL-1) │
               ├── libicucore.A.dylib (ICU 78.3, P8-I18N-4)     │
               ├── AudioToolbox AudioConverter (P8-MEDIA-3)     │
               └── CoreAudio -> coreaudiod (P8-MEDIA-2)         │
                                                                │
┌───────────────────────────────────────────────────────────────▼──────────────┐
│            CoreServices/HarmonyVoiceOver/ (Screen Reader Agent)              │
│  • Consumes landed P8-DSK-2 HIServices AXUIElement + AXObserver Mach IPC     │
│  • Global Cmd+F5 toggle & Ctrl+Opt (VO) cursor/rotor chords via SkyLight     │
│  • Floating Retina 2x focus-ring overlay (Harmony Light/Dark tokens)         │
│  • Controlled by SystemSettings -> Accessibility (Spoken Content/Dictation)  │
└──────────────────────────────────────────────────────────────────────────────┘
```

### 4.1 `CoreServices/edenspeechd/` Service Design
- **Mach Bootstrap Services:** Registers `com.apple.speech.synthesis.speechsynthesisd` (TTS) and `com.apple.speech.recognition.edenspeechd` (ASR) via `launchd` user-agent plist in `/System/Library/LaunchAgents/com.apple.speech.synthesis.speechsynthesisd.plist`.
- **Voice & Model Registry:** Scans `/System/Library/Speech/Voices/*.SpeechVoice` (system baseline Flite voice) and `~/Library/Speech/Voices/` + `~/Library/Speech/Models/` (user-downloaded Kokoro-82M / Zipformer / Whisper packs). Each pack contains a `manifest.plist` with `VoiceIdentifier`, `VoiceLocale`, `EngineType` (`flite` | `sherpa-kokoro` | `sherpa-zipformer` | `whisper`), `SampleRate`, `LicenseSPDX`, and `SHA256`.
- **Audio Output & Ducking:** Opens a single `AudioQueue` / `AudioUnit` client stream to `coreaudiod` (`P8-MEDIA-2`) with lock-free SPSC ring buffer. Supports `kSpeechAudioDuckingProperty` (signaling `coreaudiod` to attenuate background media streams by `-12 dB` during VoiceOver speech) and offline PCM return via `mach_vm_remap` shared buffers for `writeUtterance:toBufferCallback:` and `say -o`.

### 4.2 Offline-First Model & Voice Packaging Policy
- **Base OS Image Footprint (`<= 4 MB` added):** Ships **only** `CMU Flite 2.2` + `cmu_us_kal16` (~2.5 MB) in `/System/Library/Speech/Voices/EdenDefault.SpeechVoice`. Every TTS API, `/usr/bin/say`, and Harmony VoiceOver works immediately on first boot with zero network access.
- **On-Demand Neural Downloads:** High-quality neural TTS (`Kokoro-82M` INT8 ~88 MB + `voices-v1.0.bin` ~28 MB) and ASR (`streaming-zipformer-en` ~70 MB, `whisper-tiny.en-q5_1` ~31 MB) download on-demand via `NSURLSession` (`P8-NET-4`) with mandatory **SHA-256 verification** against pinned manifest hashes before atomic move into `~/Library/Speech/Models/`.
- **System Settings UI (`SystemSettings.app`):** Adds an **Accessibility** pane to `CoreServices/SystemSettings/SSAppController.m` (`allPanes` array, line 295) using Harmony `NSVisualEffectView` backdrop materials, Light/Dark semantic tokens, SF-style vector symbols (`accessibility`, `waveform`, `mic.fill`), and three sections: **VoiceOver** (enable toggle, `Cmd+F5` shortcut, focus-ring color/width), **Spoken Content** (voice picker, speaking rate slider, Play Sample button, neural voice download manager), and **Dictation / On-Device ASR** (model download manager, locale selector).

### 4.3 Harmony Screen Reader (`CoreServices/HarmonyVoiceOver/`)
- **Zero Duplication of `P8-DSK-2`:** Links `ApplicationServices.framework` (`HIServices`) and calls the already-landed `AXUIElementCreateSystemWide()`, `AXUIElementCopyAttributeValue()`, `AXUIElementPerformAction()`, and `AXObserverCreate()`/`AXObserverAddNotification()` (`HIServices.c:246-1387`).
- **Keyboard Chords & Rotor:** Registers global event tap / hotkey hooks with `SkyLightServer` for `Cmd+F5` (toggle VoiceOver), `Ctrl+Opt+Right/Left` (next/prev sibling element), `Ctrl+Opt+Shift+Down/Up` (interact with / stop interacting with container), `Ctrl+Opt+Space` (`AXPress`), `Ctrl+Opt+A` (read all from cursor), and `Ctrl` (immediate speech silence).
- **Harmony Focus-Ring Overlay:** Renders a crisp `2x` Retina borderless `NSWindow` (`ignoresMouseEvents = YES`, `level = NSScreenSaverWindowLevel`, `opaque = NO`, `backgroundColor = clearColor`) with a rounded `3 pt` high-contrast focus halo (`NSColor.controlAccentColor` + dark/light inner contrast ring) and optional bottom-left VoiceOver caption panel using Harmony frosted glass (`NSVisualEffectMaterialHUDWindow`).

---

## 5. Concrete Dual-Arch Work Packages, File Ownership & Parity Gates

All four work packages below are **strictly file-disjoint** from all existing `P8-*` packages in `Docs/fleet/ROADMAP.md` (verified against Stages 3.5–31).

### Dependency DAG

```
P8-MEDIA-2/3 (CoreAudio/AudioToolbox) ──┐
                                        ├──▶ P8-SPEECH-1 (edenspeechd + Flite + AVFAudio + SpeechSynthesis + AppKit + say)
P8-IMG-5 (ONNX Runtime) ────────────────┤         │
P8-I18N-4 (ICU 78.3) + P8-NET-4 (URL) ──┼─────────┼──▶ P8-SPEECH-2 (sherpa-onnx 2.0.4 Neural TTS + Zero-GPL G2P + WebKit)
P8-ACCEL-1 (OpenBLAS) + P8-IMG-5 ───────┼─────────┼──▶ P8-SPEECH-3 (Speech.framework + NSSpeechRecognizer + Zipformer/Whisper)
P8-DSK-2 (AXUIElement — LANDED) ────────┴─────────┴──▶ P8-SPEECH-4 (HarmonyVoiceOver + Focus Overlay + SystemSettings A11y)
```

*`P8-SPEECH-2`, `P8-SPEECH-3`, and `P8-SPEECH-4` are mutually file-disjoint and can run in parallel once `P8-SPEECH-1` lands.*

---

### `P8-SPEECH-1` — `edenspeechd`, CMU Flite 2.2 Baseline TTS, `AVFAudio`, `SpeechSynthesis`, `NSSpeechSynthesizer` & `/usr/bin/say`
- **Dependencies:** `P8-MEDIA-2` (`coreaudiod`), `P8-MEDIA-3` (`AudioToolbox` `AudioConverter`/`ExtAudioFile`).
- **Owned Paths:**
  - `contrib/flite/**` (CMU Flite `v2.2`, `MIT-CMU`)
  - `CoreServices/edenspeechd/**` (daemon core, voice registry, Flite backend, queue/clock, LaunchAgent plist)
  - `Frameworks/AVFAudio/**` (new framework: `AVSpeechSynthesizer`, `AVSpeechUtterance`, `AVSpeechSynthesisVoice`, `AVSpeechSynthesisMarker`, `AVFAudio.h`, `Makefile`, `Info.plist`)
  - `Frameworks/AVFoundation/Makefile` (additive `-Wl,-reexport_framework,AVFAudio` only)
  - `Frameworks/ApplicationServices/SpeechSynthesis/**` (replace 14-line stub with full C API)
  - `Frameworks/AppKit/NSSpeechSynthesizer.{h,m}` (new additive files + `AppKit/Makefile` list entry)
  - `BSD/usr.bin/say/**` (new CLI + `BSD/usr.bin/Makefile` `SUBDIR += say`)
  - `tools/tests/HB-P8-SPEECH-1-tts-abi-gate.sh` & C/ObjC probes
- **Dual-Arch (`arm64` HVF + `amd64` TCG) Host-vs-Guest Parity Gate (`HB-P8-SPEECH-1-tts-abi-gate.sh --arch both`):**
  1. **ABI & Re-Export Check:** Unmodified binary compiled against `MacOSX.sdk` linking `-framework AVFoundation` and `-framework ApplicationServices` resolves all `AVSpeech*` and `NewSpeechChannel`/`SpeakCFString`/`CountVoices` symbols cleanly on both `arm64` and `amd64`.
  2. **Deterministic Offline PCM Check:** `say -o /tmp/test.aiff "Hello EdenOS"` and `AVSpeechSynthesizer writeUtterance:toBufferCallback:` produce valid 16 kHz PCM with non-silent RMS energy (`RMS > 0.01`, peak `< 1.0`, duration `0.4 s <= d <= 3.5 s`) on both architectures.
  3. **Word-Boundary Ordering:** `AVSpeechSynthesizerDelegate speechSynthesizer:willSpeakRangeOfSpeechString:utterance:` and `NSSpeechSynthesizerDelegate speechSynthesizer:willSpeakWord:ofString:` emit strictly monotonic `(location, length)` ranges covering all words in `"One two three four"` before `didFinishSpeechUtterance:`.
  4. **Interrupt Latency:** Calling `stopSpeakingAtBoundary:AVSpeechBoundaryImmediate` mid-utterance halts playback and delivers `didCancelSpeechUtterance:` within `<= 100 ms`.
  5. **SPDX Gate:** Automated license scan confirms `0` GPL/LGPL symbols or headers in `contrib/flite` and `edenspeechd`.

---

### `P8-SPEECH-2` — Zero-GPL Neural TTS (`sherpa-onnx 2.0.4` + Kokoro-82M `Apache-2.0` + Permissive G2P) & WebKit Web Speech Bridge
- **Dependencies:** `P8-SPEECH-1`, `P8-IMG-5` (shared `libonnxruntime.dylib`), `P8-I18N-4` (in-tree `ICU 78.3`), `P8-NET-4` (`NSURLSession` for on-demand downloads).
- **Owned Paths:**
  - `contrib/sherpa-onnx/**` (`k2-fsa/sherpa-onnx` `v2.0.4`, `Apache-2.0`, built with `-DSHERPA_ONNX_USE_SYSTEM_ONNXRUNTIME=ON`)
  - `contrib/cmudict/**` (`cmusphinx/cmudict` `7479086`, BSD-like)
  - `CoreServices/edenspeechd/g2p/**` (pure C/C++ CMUdict + Flite LTS + ICU 78.3 IPA frontend + optional OpenJTalk hook)
  - `CoreServices/edenspeechd/backends/sherpa_tts_backend.{h,mm}` & `model_downloader.{h,mm}` (SHA-256 verified on-demand fetcher)
  - `Frameworks/WebKit/WebSpeechBridge.{h,mm}` (additive Web Speech API `window.speechSynthesis` bridge to `AVSpeechSynthesizer`)
  - `tools/tests/HB-P8-SPEECH-2-neural-tts-gate.sh`
- **Dual-Arch Parity & License Gate (`HB-P8-SPEECH-2-neural-tts-gate.sh --arch both`):**
  1. **Zero-GPL Static & Dynamic Audit:** `otool -L` on `edenspeechd` and `libsherpa-onnx.dylib` proves linkage to `/usr/lib/libonnxruntime.dylib` (no duplicate ONNX Runtime) and **zero** references to `espeak`, `espeak-ng`, `piper-phonemize`, or any `GPL`/`LGPL` library; SPDX manifest audit rejects non-allowlisted weights (`OpenRAIL-M`, `CC-BY-NC`, `GPL`).
  2. **Permissive G2P Determinism:** Unit probe verifies CMUdict hits (`"hello"` → IPA), Flite LTS OOV fallback (`"EdenOS"`), and ICU number expansion (`"$42"` → `"forty-two dollars"`) produce identical phoneme token arrays on `arm64` and `amd64`.
  3. **Neural Synthesis & Offline Fallback:** With a compact test ONNX fixture staged in `/tmp/test-models`, `sherpa_tts_backend` synthesizes 24 kHz non-silent PCM (`RMS > 0.01`, peak RSS `< 350 MiB`); when no neural model is installed, `edenspeechd` falls back transparently to Flite 2.2 with zero errors.

---

### `P8-SPEECH-3` — `Speech.framework` (`SFSpeechRecognizer`), `NSSpeechRecognizer` & On-Device ASR (`sherpa-onnx` Zipformer + `whisper.cpp`)
- **Dependencies:** `P8-SPEECH-1`, `P8-SPEECH-2` (shared `libsherpa-onnx.dylib`), `P8-IMG-5` (`libonnxruntime.dylib`), `P8-ACCEL-1` (`Accelerate.framework` / OpenBLAS), `P8-MEDIA-3` (`AudioConverter`).
- **Owned Paths:**
  - `contrib/whisper.cpp/**` (`ggml-org/whisper.cpp` `>= v1.9.5`, `MIT`, built with `-DWHISPER_FFMPEG=OFF -DWHISPER_BUILD_EXAMPLES=OFF -DWHISPER_BUILD_SERVER=OFF -DGGML_BLAS=ON`)
  - `CoreServices/edenspeechd/asr/**` (Zipformer streaming worker, `whisper.cpp` offline worker, 16 kHz `AudioConverter` ingestion ring)
  - `Frameworks/Speech/**` (new framework: `SFSpeechRecognizer`, `SFSpeechRecognitionRequest`, `SFSpeechAudioBufferRecognitionRequest`, `SFSpeechURLRecognitionRequest`, `SFSpeechRecognitionTask`, `SFSpeechRecognitionResult`, `SFTranscription`, `SFTranscriptionSegment`, `Makefile`, `Info.plist`)
  - `Frameworks/AppKit/NSSpeechRecognizer.{h,m}` (command-list recognizer backed by `SFSpeechRecognizer` + `contextualStrings`)
  - `tools/tests/HB-P8-SPEECH-3-asr-gate.sh` & bundled 16 kHz WAV test fixture (`tools/tests/fixtures/eden_hello_16k.wav`, generated permissively via Flite/CC0)
- **Dual-Arch Parity Gate (`HB-P8-SPEECH-3-asr-gate.sh --arch both`):**
  1. **FREEDOM Auth Gate:** `[SFSpeechRecognizer authorizationStatus] == SFSpeechRecognizerAuthorizationStatusAuthorized` and `requestAuthorization:` returns `.authorized` in `< 5 ms` with zero UI prompts.
  2. **Resampling & Streaming Partial Hypotheses:** Feeds a 48 kHz stereo `AVAudioPCMBuffer` into `SFSpeechAudioBufferRecognitionRequest` (`shouldReportPartialResults = YES`), verifying `AudioConverter` 48 kHz → 16 kHz mono conversion, `>= 1` partial result (`isFinal == NO`), and a final result (`isFinal == YES`) containing `"hello"` with non-empty `SFTranscriptionSegment` timestamps (`timestamp >= 0`, `duration > 0`, `confidence > 0`).
  3. **Offline File Transcription (`whisper.cpp`):** `SFSpeechURLRecognitionRequest` on `eden_hello_16k.wav` returns matching transcript on both `arm64` (NEON + OpenBLAS) and `amd64` (baseline `x86-64` TCG — verifying zero `SIGILL` from AVX/AVX2 instructions).
  4. **License & CVE Gate:** Verifies `examples/ffmpeg-transcode.cpp` and `whisper-server` are excluded from the build graph and `whisper.cpp >= v1.9.5`.

---

### `P8-SPEECH-4` — Harmony Screen Reader (`HarmonyVoiceOver`) & `SystemSettings` Accessibility Pane
- **Dependencies:** `P8-SPEECH-1`, `P8-DSK-2` (`HIServices` `AXUIElement`/`AXObserver` — **already landed**), `P8-HARM-1..4` (Harmony design tokens — **already landed**).
- **Owned Paths:**
  - `CoreServices/HarmonyVoiceOver/**` (LaunchAgent daemon, `AXObserver` event loop, VO cursor/rotor engine, global `Cmd+F5`/`Ctrl+Opt` chord handler, Retina `2x` focus-ring + HUD caption overlay window)
  - `CoreServices/SystemSettings/SSAccessibilityPane.{h,m}` (new additive Accessibility pane wired into `SSAppController.m` `allPanes`)
  - `tools/tests/HB-P8-SPEECH-4-screenreader-gate.sh`
- **Dual-Arch Parity & Visual Craft Gate (`HB-P8-SPEECH-4-screenreader-gate.sh --arch both`):**
  1. **End-to-End `AXUIElement` → Utterance Test:** Boots QEMU (`arm64` + `amd64`), launches a test AppKit window containing an `NSButton` (`"Submit"`) and `NSTextField` (`"Username"`), toggles `HarmonyVoiceOver` on, moves focus between controls, and verifies via `edenspeechd` trace log that:
     - `AXObserver` delivers `AXFocusedUIElementChanged` within `<= 150 ms`;
     - `edenspeechd` immediately interrupts the prior utterance and speaks `"Submit, button"` / `"Username, text field"`;
     - `VO+Space` invokes `AXUIElementPerformAction(elem, kAXPressAction)` and fires the button's target-action.
  2. **2x Retina Light + Dark Visual Verification (Mandatory):** Captures QMP PNG screenshots of (a) the floating focus-ring halo + VoiceOver HUD caption panel over a live app window, and (b) `SystemSettings → Accessibility` in both Light and Dark `NSAppearance`, auditing contrast, Harmony glass materials, crisp typography, and zero clipping across `>= 2` critique-and-fix passes.

---

## 6. Mandatory License-Audit Gate Specification (`SPDX` Allowlist)

Every `P8-SPEECH-*` gate script MUST invoke a shared license check verifying:
- **Allowed Code SPDX:** `MIT`, `MIT-CMU`, `BSD-2-Clause`, `BSD-3-Clause`, `Apache-2.0`, `Apache-2.0 WITH LLVM-exception`, `MPL-2.0`, `Unicode-3.0`, `0BSD`, `Zlib`.
- **Allowed Model Weight / Lexicon SPDX:** `MIT`, `MIT-CMU`, `BSD-2-Clause`, `BSD-3-Clause`, `Apache-2.0`, `CC0-1.0`, `CC-BY-4.0`.
- **Hard-Blocked (Build/CI Fail):** `GPL-*`, `AGPL-*`, `LGPL-*` (except pre-approved shared `/usr/lib/libswresample.dylib` from `P8-MEDIA-3`), `OpenRAIL-*`, `CC-BY-NC-*`, `Stellon Labs Community License`, or any binary/header referencing `espeak`, `espeak-ng`, or `piper-phonemize`.
