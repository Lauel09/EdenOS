<!-- SPDX-License-Identifier: MPL-2.0 -->
# CoreAudio + AudioToolbox - rolling subsystem compat notes

Frameworks: Frameworks/CoreAudio, Frameworks/AudioToolbox. macOS host is the
reference (SDK headers + .tbd stubs).

## Pinned so far (host-probed)

- CoreAudio HAL: device enumeration, default output device, ASBD and channel
  layout, property listeners, IOThreadOSWorkgroup, clocked IOProc callbacks,
  WAV sink, HostTime monotonicity. Probe: tools/tests/P3-coreaudio-probe.c,
  two identical host runs against the built framework.
- AudioToolbox: WAV/CAF AudioFile, ExtAudioFile, real ALAC decode + seek
  (corpus tools/tests/F175-audio/alac-ref.{caf,wav}), AudioConverter channel
  map and sample-rate conversion, AudioUnit output/mixer render, AudioQueue.
  Probe: tools/tests/P3-audiotoolbox-probe.c, two identical host runs.
- Guest: fleet request F175 (warm) PASS 2/2 on the arm64 baseline,
  2026-12-17; both framework binaries promoted into ../build/sysroot-arm64.

## Notes

- The default output device is a Null/Loopback HAL device; its IO thread is
  paced by mach_wait_until at the buffer duration (48 kHz / 512 frames by
  default), so render callbacks are deterministic and do not hang.
- ALAC is a clean-room decoder checked against the Apple open-source
  reference behavior; real Apple-encoded CAF must decode bit-exact.
- The HAL runs in-process; no coreaudiod daemon.
- Workgroup creation happens on the caller thread before the IO thread is
  made real-time: creating one from an RT-constrained thread faults in host
  libdispatch.

## Gaps

- AudioFile has no AIFF reader (WAV + CAF only).
- AudioQueue is minimal (no property fan-out beyond what the probe covers).
