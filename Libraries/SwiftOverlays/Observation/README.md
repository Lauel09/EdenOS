<!-- SPDX-License-Identifier: MPL-2.0 -->
# `libswiftObservation.dylib` Overlay Glue

Builds `/usr/lib/swift/libswiftObservation.dylib` directly from Apple's official open-source Swift 6.2 `Observation` sources checked out at `../build/swift-src/swift/stdlib/public/Observation/Sources/Observation/` (`Apache-2.0 WITH LLVM-exception`).

Do **not** duplicate upstream `Observation` sources into this directory. Use `tools/build-combine-observation.sh [--arch arm64|amd64|both]` to compile, verify binary hygiene & symbol parity, and stage into `../build/sysroot-{arm64,amd64}/usr/lib/swift/`.
