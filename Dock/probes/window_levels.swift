// Prints CoreGraphics' named window levels on this OS.
// Build: swiftc -O window_levels.swift -o /tmp/window_levels && /tmp/window_levels
import CoreGraphics

let keys: [(String, CGWindowLevelKey)] = [
    ("base", .baseWindow), ("minimum", .minimumWindow),
    ("desktop", .desktopWindow), ("desktopIcon", .desktopIconWindow),
    ("backstopMenu", .backstopMenu), ("normal", .normalWindow),
    ("floating", .floatingWindow), ("tornOffMenu", .tornOffMenuWindow),
    ("modalPanel", .modalPanelWindow), ("utility", .utilityWindow),
    ("dock", .dockWindow), ("mainMenu", .mainMenuWindow),
    ("status", .statusWindow), ("popUpMenu", .popUpMenuWindow),
    ("dragging", .draggingWindow), ("screenSaver", .screenSaverWindow),
    ("overlay", .overlayWindow), ("help", .helpWindow),
]

for (name, key) in keys {
    print("\(name.padding(toLength: 14, withPad: " ", startingAt: 0)) \(CGWindowLevelForKey(key))")
}
