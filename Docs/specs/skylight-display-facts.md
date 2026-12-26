# SkyLight display reconfiguration facts

Clean-room facts from the reference server's display-reconfiguration notes (macOS 26.7.2 SkyLight).

## Client expectations

- The process-wide display setup (`initDisplays`, run once per process via `SLDisplayRegisterReconfigurationCallback` and related calls) registers callbacks for six process-notifier types:

| type | callback | meaning |
|---|---|---|
| `0x64` (100) | `displayWillConfigNotifyProc` | display about to be reconfigured |
| `0x70` (112) | `displayConfigAddMonitorProc` | display added |
| `0x71` (113) | `displayConfigRemoveMonitorProc` | display removed |
| `0x72` (114) | `displayConfigNotifyProc` | configuration changed |
| `0x73` (115) | `displayConfigFinalizedProc` | reconfiguration finalized; process invokes its `CGDisplayReconfigurationCallBack`s |
| `0x79` (121) | `displayAcceleratorChangedProc` | display's GPU changed |

- Callbacks do not read new geometry from the notification. They query the server (`SLSDisplayStatusQuery`, display list, bounds, modes), update their cached display list, flag changes and call registered callbacks.
- Therefore the server must (1) answer queries with the new geometry and (2) send `100`, then `114`, then `115` to every connection whose interests list includes those types.
- AppKit maps this callback to `NSApplicationDidChangeScreenParametersNotification`, which drives the desktop window, Dock and menu bar layout.

## Types and payloads

- **Type 124 (`0x7c`) carries the new display-system-state seed (8 bytes).** It is stored by the connection notifier. `get_current_display_system_state` keeps cached state while the cached seed (bytes 4..11 of the `GetDisplaySystemState` blob: 4-byte value then an 8-byte seed) equals the global seed. Without 124 a process never refetches state and keeps the old size.
- **Type 115 carries `CGDisplayChangeSummaryFlags` as 4 bytes.** `displayConfigFinalizedProc` reads the `0x7000` bits when the length is 4. HIToolbox's `CGDisplayChangedCallback` (toolbox listener `'dcf2'`, mapped to `0x73` in `gNotificationMappings`) reads `*(uint32_t *)data` without a length check; a 115 without data crashed HIToolbox clients (e.g. Spotlight, ControlCenter) with SIGSEGV at `CGDisplayChangedCallback + 12`.
- **Process interests are a separate list.** `SLSRegisterNotifyProc` of `initDisplays` sends the process's whole list (`SetProcessNotifyInterests`, mode 0 and mode 2); the connection's own list (`SetConnectionNotifyInterests`) replaces only the connection's list. The server keeps both.
- `testAndUpdateDisplayFlaggingParameters` compares display origin (`SLSGetDisplayBounds`) and current mode id (`SLSGetCurrentDisplayMode`) with cached values; a size change is flagged through the mode id (`kCGDisplaySetModeFlag`).

## Reference implementation behaviour

- With 124, 100, 114 and 115 delivered, Mac framework processes fetch the new state, but `CGDisplayRegisterReconfigurationCallback` callbacks were still not invoked in the reference's Dock.
- Interim workaround there: restart Dock, ControlCenter, Spotlight and SystemUIServer 1.5 s after the display settles, so they relaunch laid out on the new screen. Finder and the GNUstep menu bar use `NSApplicationDidChangeScreenParametersNotification`.
- Test trigger without a host window: write `WxH` to `/var/run/WindowServer.mode` (a mode the connector lists); removing the file returns to the preferred mode.
- Implementation note from the reference: `display_changed()` raises the display seed and pushes 124 (seed), 100, 114, 115 (flags) to interested connections. `WSD_NO_RESTART_CLIENTS=1` tests notifications alone. Replies to `SLSDisplayStatusQuery` after a resize were not yet verified.
