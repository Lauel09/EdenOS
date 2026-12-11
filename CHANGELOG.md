# Changelog

## 2026-12-12 — arm64 desktop behaviour milestone

- Desktop: ravyndesk /dev/fb desktop (800x600) draws the background, menu bar and
  a button; a QMP click shows feedback; the menu's "Terminal" item opens a pty
  shell window and typed `echo hi` is visible (4 screendumps PASS, A13 r5b).
- Input: virtioinput kernel driver drives virtio-keyboard + virtio-tablet,
  buses discovered from the device tree / ECAM.
- Framebuffer: UEFI GOP handed to /dev/fb on ramfb; CoreGraphics draw reaches
  the scanout (D14 PASS: D14-FB-OK / D14-DRAW-FB-OK 800x600).
- launchd/daemons/XPC: D9a/D9b/D10/D11 PASS on arm64 (cftest, launchctl load,
  syslogd+notifyd from plists and staying up, xpctest).
- Kernel: generic-firmware pmap fix (no `/defaults`), SMP1/SMP4 to login.
- Compat: host-SDK-built C binary passes in the guest; C++/Foundation gaps open.
- Scope: this is the first-milestone /dev/fb desktop the user approved; the
  Apple-exact WindowServer/AppKit path (A14/A16) remains the binary-compat target.
