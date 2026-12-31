# Dock — preferences and on-disk schema

Sources: `~/Library/Preferences/com.apple.dock.plist` (via `defaults read com.apple.dock`), `Dock.app/Contents/Resources/default.plist`, `com.apple.dockfixup.plist`, `DockMenus.plist`, and observable preference keys.

## Files

| File | Role |
|---|---|
| `~/Library/Preferences/com.apple.dock.plist` | Live user preferences, read/written through `CFPreferences` (`com.apple.dock`). |
| `Contents/Resources/default.plist` | First-run seed containing `version`, `persistent-apps`, and `persistent-others`. |
| `Contents/Resources/com.apple.dockfixup.plist` | Versioned migration table (`add-app`, `add-doc`, `move`, `replace`, `remove-file`, `update`, `system-apps`) used to repair/upgrade Dock layouts. |
| `Contents/Resources/DockMenus.plist` | Declarative context-menu templates keyed by tile kind (`dock`, `process`, `fileapp`, `file`, `folder`, `trash`, `minwindow`, `directory`, `directorylist`, `smartfolder`, `screensharingstack`, `docklet`, `spacer`, ...). Each item pairs a command number with a localization key. |

Dock observes preference-change notifications (`com.apple.dock.prefchanged`, `com.apple.dock.autohide`, `com.apple.ec.Dock.preferences`) and re-reads live settings without requiring a restart for most changes.

## `persistent-apps` / `persistent-others` / `recent-apps`

Each array element is a dictionary with:

- `GUID` — unsigned 32-bit identifier for the tile.
- `tile-type` — string.
- `tile-data` — dictionary.

Typical app entry (structure only; values illustrative):

```text
{
  GUID = 123456789;
  tile-type = "file-tile";
  tile-data = {
    file-label = "Example";
    bundle-identifier = "com.example.App";
    file-type = 41;
    dock-extra = 0;
    is-beta = 0;
    file-data = {
      _CFURLString = "file:///Applications/Example.app/";
      _CFURLStringType = 15;
    };
    book = <bookmark data>;
    file-mod-date = <integer>;
    parent-mod-date = <integer>;
  };
}
```

Typical folder/stack entry:

```text
{
  GUID = 123456790;
  tile-type = "directory-tile";
  tile-data = {
    file-label = "Downloads";
    file-data = {
      _CFURLString = "file:///Users/me/Downloads/";
      _CFURLStringType = 15;
    };
    arrangement = 2;
    displayas = 0;
    showas = 1;
    preferreditemsize = -1;
    "home directory relative" = "~/Downloads";
    book = <bookmark data>;
    file-type = 2;
  };
}
```

`file-mod-date` and `parent-mod-date` are integer timestamps used to detect stale bookmarks/icons. `book` is a bookmark blob so the entry survives moves/renames. `recent-apps` uses the same `file-tile` shape.

### `tile-type` values

`file-tile`, `directory-tile`, `url-tile`, `spacer-tile`, `small-spacer-tile`, `flex-spacer-tile`, `smartfolder-tile`, `screensharing-tile`, `dockling-tile`, `bezel-tile`.

### Folder-tile option values

| Key | Meaning | Values |
|---|---|---|
| `showas` | Stack presentation | `0` automatic, `1` fan, `2` grid, `3` list |
| `displayas` | Tile icon style | `0` stack, `1` folder |
| `arrangement` | Sort order | `1` name, `2` date added, `3` date modified, `4` date created, `5` kind |
| `preferreditemsize` | Preferred item size | `-1` default, or an explicit integer size |

## Preference keys

### Geometry and behaviour

| Key | Type | Notes |
|---|---|---|
| `orientation` | string | `bottom`, `left`, `right`. |
| `tilesize` | number | Normal tile size. |
| `largesize` | number | Magnified tile size. |
| `magnification` | bool | Enables fisheye magnification. |
| `autohide` | bool | Enables auto-hide. |
| `autohide-delay` | number | Auto-hide/show delay. |
| `autohide-time-modifier` | number | Multiplier for auto-hide/show animation timing. |
| `mineffect` | string | Minimize effect (`genie`, `scale`). |
| `minimize-to-application` | bool | Minimize windows into the app icon rather than separate window tiles. |
| `launchanim` | bool | Launch/bounce animations. |
| `no-bouncing` | bool | Suppresses bouncing. |
| `slow-motion-allowed` | bool | Allows slow-motion animations. |
| `show-process-indicators` | bool | Running-app indicator dots. |
| `show-recents` | bool | Recent-apps section. |
| `show-recent-count` | integer | Number of recent apps shown. |
| `trash-full` | bool | Trash tile state. |
| `mod-count` | integer | Modification counter (layout changes). |
| `version` | integer | Schema version (`1` in `default.plist`). |
| `region`, `loc` | string | Locale/region used for localized app and tile naming. |
| `lastShowIndicatorTime`, `last-analytics-stamp` | number/array | Analytics/indicator bookkeeping. |

### Managed / immutable preferences

Typically set by configuration profiles or `defaults write`:

`size-immutable`, `magnify-immutable`, `autohide-immutable`, `position-immutable`, `mineffect-immutable`, `contents-immutable`, `static-only`, `min-in-place-immutable`, `minimize-to-application-immutable`, `static-apps`, `static-others`, `allow-display-switching`.

### Hot corners

`wvous-tl-corner`, `wvous-tr-corner`, `wvous-bl-corner`, `wvous-br-corner` (integers), `wvous-tl-modifier`, `wvous-tr-modifier`, `wvous-bl-modifier`, `wvous-br-modifier`, and `wvous-corner-action-delay`.

### Mission Control / Spaces / Exposé

`spaces-preferences`, `workspaces-auto-swoosh`, `workspaces-edge-delay`, `workspaces-edge-modifier-binding`, `workspaces-maximize-to-current-space`, `expose-group-apps`, `expose-sticky-time`, `expose-debug-dual-monitor`, `mission-control-fsspace`, `mission-control-preview-windows`, `mission-control-transition`, `show-space-bindings`, `appswitcher-all-displays`, `hidden-is-suppressed`, `hilite-windows-in-expose`, `fullscreen-windows-to-ignore`.

### Launchpad / Springboard (legacy keys)

`springboard-columns`, `springboard-rows`, `springboard-show-duration`, `springboard-hide-duration`, `springboard-page-duration`, `springboard-zoom-style`, `springboard-reverse-scroll-gesture`, `springboard-edit-group-title`, `ignore-launchpad-extras`. On macOS 26.3.1 the default layout points at `/System/Applications/Apps.app`; `/System/Applications/Launchpad.app` is absent.

### Stacks, folders, spring-loading

`scroll-snap-to-row`, `mouse-over-hilite-stack`, `spring-to-expose`, `scroll-to-open`, `popup-delay`, `enable-spring-load-actions-on-all-items`, `com.apple.springing.enabled`, `com.apple.springing.delay`, `com.apple.springing.prefchanged`, `force-continuity`.

### Appearance / wallpaper / display

`menu-bar-autohide`, `reduce-desktop-tinting`, `enable-wallpaper-flattening`, `live-wallpaper-in-app-expose`, `live-wallpaper-in-mission-control`, `live-wallpaper-in-show-desktop`, `writing-direction`, `allow-display-switching`, `appswitcher-all-displays`, `bounce-secondary-duration`, `bounce-secondary-interval`, `genie-speed`, `xfade-duration`.

## Context-menu command IDs (`DockMenus.plist`)

Observed in `Dock.app/Contents/Resources/DockMenus.plist`:

| Command | Menu key | Meaning |
|---:|---|---|
| 1000 | `OPEN` / `OPEN_FILENAME` | Open tile or file |
| 1001 | `EMPTY_TRASH` | Empty Trash |
| 1002 | `KEEP_IN_DOCK` | Keep in Dock |
| 1003 | `QUIT` | Quit process |
| 1004 | `REMOVE_FROM_DOCK` | Remove tile |
| 1005 | `SHOW_IN_FINDER` | Reveal in Finder |
| 1006 / 1007 | `HIDE` / `HIDE_OTHERS` | Hide app / others |
| 1024 | `FORCE_QUIT` | Force Quit |
| 1025 | `OPEN_FILENAME` | Open minimized window |
| 1029–1031 | `MINIMIZE_USING` | Genie / Scale effect |
| 1033 | `EJECT` | Eject volume |
| 1034 | `OPEN_AT_LOGIN` | Login item |
| 1043 / 1044 | `SHOW_ALL_WINDOWS` / `SHOW_RECENTS` | App Exposé / recents |
| 6001–6004 | `AUTOMATIC` / `FAN` / `GRID` / `LIST` | Folder stack view |
| 7001 / 7002 | `DISPLAY_AS_FOLDER` / `DISPLAY_AS_STACK` | Folder display mode |
| 3001–3006 | sort-by options | Folder sort order |
