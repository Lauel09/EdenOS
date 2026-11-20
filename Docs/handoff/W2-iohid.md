# W2 design note: an Apple-faithful IOHIDFamily input path

The current ravynOS input path is deliberately **not** what macOS apps see:

```
QEMU PS/2 -> polled i8042 (ps2.c) -> /dev/input/eventN (evdev.c)
          -> libinput/libevdev (ravyn port) -> WindowServer/WSInput.m
```

evdev is a Linux ABI. Real macOS never exposes it: input flows through
IOHIDFamily, and apps see `CGEvent`/`NSEvent`. This note records the shape of
a faithful replacement so the evdev code can stay isolated (W2.md) until one
exists.

## Apple ground truth

- `IOHIDFamily` (apple-oss-distributions/IOHIDFamily): `IOHIDDevice` is the
  nub object; `IOHIDEventSystem`/`IOHIDEventSystemClient` aggregate devices;
  `IOHIDEvent` carries digitizer/keyboard/pointer data with a timestamp and
  `IOHIDEventType` (key, pointer, scroll). `IOHIDLib` (`IOHIDEventSystemClient`
  in libIOKit) is the user-space API WindowServer actually calls.
- `HIToolbox/Events.h` (Apple SDK): `kVK_*` virtual keycodes are the values
  that end up in `NSEvent.keyCode`. `tools/tests/w2-keymap.{h,c}` pins the
  PS/2 -> evdev -> kVK mapping against this header.
- `CGEvent`/`NSEvent` (ApplicationServices/AppKit) wrap `IOHIDEvent`; W1 owns
  the AppKit receive path and the `NSEvent` wiring is a W2->W1 cross-lane
  request.

## Minimal replacement, in dependency order

1. **IOHIDDevice nubs from the i8042.** Replace the polled `ps2_poll()` in
   `bsd/dev/ps2.c` with an `IOHIDDevice` subclass per port (keyboard, mouse).
   The nub publishes HID descriptor elements (usage page 0x01 Generic Desktop,
   0x07 Keyboard; usages Keyboard, Mouse, X/Y/Wheel, buttons) and calls
   `handleReport()` from the interrupt handler. This needs the per-vector
   interrupt table in `pexpert/i386/pe_interrupt.c` (W5 lane: today there is a
   single global handler), so it is a cross-lane dependency, not a local edit.
2. **IOHIDEventSystem.** Register the nubs with `IOHIDEventSystem`; it merges
   them into `IOHIDEvent`s (key down/up with `kIOHIDKeyCode`, pointer with
   x/y, scroll with axis values) and dispatches to clients. Replace the
   `evdev_inject()` calls with `IOHIDEventSystem::dispatchEvent()`.
3. **WindowServer/WSInput.m.** Swap the libinput backend for an
   `IOHIDEventSystemClient` (IOHIDLib) monitor: create the client, set a
   matching dictionary, register the callback, and translate `IOHIDEvent`
   fields into the existing internal event struct. The `WSInput.h` interface
   can stay unchanged, which keeps this a backend swap.
4. **Keep evdev as a test/diagnostic path.** The write hook and
   `/dev/input/eventN` are useful for headless gates and are not Mac-visible,
   so they can remain behind an `#if DEVIVATE` build flag or simply be left
   unreferenced once IOHID drives WSInput.

## Why not do it now

IOHIDFamily is a large framework with no port in this tree; adding it would
touch `Kernel/xnu/iokit/**` (W5), `Frameworks/**` (W4) and AppKit (W1)
simultaneously. The evdev path satisfies the sprint goal (real input reaching
the compositor) while keeping each worker in their lane. This note is the
handoff artifact for a future IOHID sprint.
