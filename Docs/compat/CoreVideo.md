# CoreVideo

- Framework source: `Frameworks/CoreVideo`; installs to `/System/Library/Frameworks/CoreVideo.framework/Versions/A`.
- Implemented: `CVBuffer` attachments (get/copy/set/remove/propagate), `CVPixelBuffer` on IOSurface or heap, `CVDisplayLink` as a 60 Hz dispatch timer.
- `CVPixelBuffer`: packed (`BGRA`, `L008`, `2vuy`) and planar (`420v`, `420f`, `y420`); lock/unlock accounting, per-plane base address and row bytes, `CVPixelBufferCreateWithBytes`, `CVPixelBufferCreateWithIOSurface`.
- Geometry (host-pinned by `tools/tests/F176-corevideo-accelerate`): rows are 64-byte aligned, chroma planes reuse the luma stride, base address is NULL until locked, unknown format `-6680`, zero dimension `-6661`.
- `CVDisplayLink`: no display hardware dependency; start creates a serial-queue dispatch timer at 60 Hz with monotonic host-time stamps.
- Not implemented: `CVOpenGL*`, `CVMetal*`, `CVPixelBufferPool`, `CVImageBuffer` colour attachments beyond the base dictionary.
