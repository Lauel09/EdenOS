/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockMenuBuilder.swift -- pure context-menu model.
 *
 * Command numbers match the menu item tags stored in the user preferences.
 * Folder commands map onto the folder tile's showas / displayas / arrangement
 * values.  AppKit only turns these value objects into an NSMenu at the moment
 * the menu is shown.
 */

import Foundation

public enum DockMenuCommands {
    public static let stackOpenInFileManager = 5099
}

public struct DockMenuContext {
    public var preferences: DockPreferences
    public var trashIsNonEmpty: Bool

    public init(preferences: DockPreferences, trashIsNonEmpty: Bool = false) {
        self.preferences = preferences
        self.trashIsNonEmpty = trashIsNonEmpty
    }
}

public enum DockMenuBuilder {

    // MARK: Tile menu

    public static func tileMenu(for tile: Tile, context: DockMenuContext) -> [MenuEntry] {
        switch tile.kind {
        case .trash:
            var items: [MenuEntry] = []
            items.append(MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN)))
            items.append(MenuEntry(title: "Empty Trash", command: Int(DOCK_CMD_EMPTY_TRASH),
                                   isEnabled: context.trashIsNonEmpty))
            return items

        case .folder:
            return folderMenu(for: tile)

        case .spacer, .flexSpacer, .smallSpacer:
            return [MenuEntry(title: "Remove from Dock", command: Int(DOCK_CMD_REMOVE_FROM_DOCK))]

        case .separator:
            return []

        case .url:
            var items: [MenuEntry] = []
            items.append(MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN)))
            if tile.isPersistent {
                items.append(MenuEntry(title: "Remove from Dock", command: Int(DOCK_CMD_REMOVE_FROM_DOCK)))
            }
            return items

        case .minimizedWindow:
            return [MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN_MINIMIZED))]

        default:
            break
        }

        // Applications and files (file tiles can be running apps too).
        let isRunning = tile.isRunning
        let hasPath = tile.filePath != nil
        var items: [MenuEntry] = []

        if isRunning {
            items.append(MenuEntry(title: "Show All Windows", command: Int(DOCK_CMD_SHOW_ALL_WINDOWS)))
            items.append(MenuEntry(title: "Hide", command: Int(DOCK_CMD_HIDE)))
        } else {
            items.append(MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN), isEnabled: hasPath))
        }

        // Options submenu: dock membership and reveal.
        var options: [MenuEntry] = []
        if tile.isRunning || tile.isPersistent {
            if tile.isPersistent {
                options.append(MenuEntry(title: "Remove from Dock", command: Int(DOCK_CMD_REMOVE_FROM_DOCK)))
            } else if tile.kind != .trash {
                options.append(MenuEntry(title: "Keep in Dock", command: Int(DOCK_CMD_KEEP_IN_DOCK)))
            }
        }
        if let path = tile.filePath {
            let parent = (path as NSString).deletingLastPathComponent
            if FileManager.default.fileExists(atPath: parent) {
                options.append(MenuEntry(title: "Show in Finder", command: Int(DOCK_CMD_SHOW_IN_FINDER)))
            }
        }
        if !options.isEmpty {
            items.append(MenuEntry(title: "Options", command: 0, submenu: options))
        }

        if isRunning {
            items.append(.separator)
            items.append(MenuEntry(title: "Quit", command: Int(DOCK_CMD_QUIT)))
            if tile.kind == .application {
                items.append(MenuEntry(title: "Force Quit", command: Int(DOCK_CMD_FORCE_QUIT),
                                       isEnabled: true))
            }
        }
        return items
    }

    // MARK: Folder menu (viewAs / displayAs / arrangement)

    private static func folderMenu(for tile: Tile) -> [MenuEntry] {
        let s = tile.stack
        var items: [MenuEntry] = []
        items.append(MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN)))

        let viewItems: [MenuEntry] = [
            MenuEntry(title: "Automatic", command: Int(DOCK_CMD_VIEW_AUTOMATIC),
                      isChecked: s.viewAs == .automatic),
            MenuEntry(title: "Fan", command: Int(DOCK_CMD_VIEW_FAN),
                      isChecked: s.viewAs == .fan),
            MenuEntry(title: "Grid", command: Int(DOCK_CMD_VIEW_GRID),
                      isChecked: s.viewAs == .grid),
            MenuEntry(title: "List", command: Int(DOCK_CMD_VIEW_LIST),
                      isChecked: s.viewAs == .list),
        ]
        items.append(MenuEntry(title: "View as", command: 0, submenu: viewItems))

        let displayItems: [MenuEntry] = [
            MenuEntry(title: "Stack", command: Int(DOCK_CMD_DISPLAY_AS_STACK),
                      isChecked: s.displayAs == .stack),
            MenuEntry(title: "Folder", command: Int(DOCK_CMD_DISPLAY_AS_FOLDER),
                      isChecked: s.displayAs == .folder),
        ]
        items.append(MenuEntry(title: "Display as", command: 0, submenu: displayItems))

        // Sort commands: 3001 name, 3002 date added, 3004 date modified,
        // 3003 date created, 3006 kind.
        let sortItems: [MenuEntry] = [
            MenuEntry(title: "Name", command: Int(DOCK_CMD_ARRANGE_NAME),
                      isChecked: s.arrangement == .name),
            MenuEntry(title: "Date Added", command: Int(DOCK_CMD_ARRANGE_DATE_ADDED),
                      isChecked: s.arrangement == .dateAdded),
            MenuEntry(title: "Date Modified", command: Int(DOCK_CMD_ARRANGE_DATE_MODIFIED),
                      isChecked: s.arrangement == .dateModified),
            MenuEntry(title: "Date Created", command: Int(DOCK_CMD_ARRANGE_DATE_CREATED),
                      isChecked: s.arrangement == .dateCreated),
            MenuEntry(title: "Kind", command: Int(DOCK_CMD_ARRANGE_KIND),
                      isChecked: s.arrangement == .kind),
        ]
        items.append(MenuEntry(title: "Sort By", command: 0, submenu: sortItems))

        items.append(.separator)
        if tile.isPersistent {
            items.append(MenuEntry(title: "Remove from Dock", command: Int(DOCK_CMD_REMOVE_FROM_DOCK)))
        } else {
            items.append(MenuEntry(title: "Keep in Dock", command: Int(DOCK_CMD_KEEP_IN_DOCK)))
        }
        if let path = tile.filePath {
            let parent = (path as NSString).deletingLastPathComponent
            if FileManager.default.fileExists(atPath: parent) {
                items.append(MenuEntry(title: "Show in Finder", command: Int(DOCK_CMD_SHOW_IN_FINDER)))
            }
        }
        return items
    }

    // MARK: Dock background menu

    public static func dockMenu(context: DockMenuContext) -> [MenuEntry] {
        let p = context.preferences
        let lock = p.immutable
        var items: [MenuEntry] = []
        items.append(MenuEntry(title: p.autoHide ? "Turn Hiding Off" : "Turn Hiding On",
                               command: Int(DOCK_CMD_DOCK_AUTOHIDE), isChecked: p.autoHide,
                               isEnabled: !lock.autoHide))
        items.append(MenuEntry(title: "Turn Magnification On/Off", command: Int(DOCK_CMD_DOCK_MAGNIFY),
                               isChecked: p.magnification, isEnabled: !lock.magnify))
        items.append(.separator)

        let positionItems: [MenuEntry] = [
            MenuEntry(title: "Left", command: Int(DOCK_CMD_DOCK_POSITION_LEFT),
                      isChecked: p.orientation == .left, isEnabled: !lock.position),
            MenuEntry(title: "Bottom", command: Int(DOCK_CMD_DOCK_POSITION_BOTTOM),
                      isChecked: p.orientation == .bottom, isEnabled: !lock.position),
            MenuEntry(title: "Right", command: Int(DOCK_CMD_DOCK_POSITION_RIGHT),
                      isChecked: p.orientation == .right, isEnabled: !lock.position),
        ]
        items.append(MenuEntry(title: "Position on Screen", command: 0, submenu: positionItems))
        items.append(MenuEntry(title: "Show Recent Applications", command: Int(DOCK_CMD_DOCK_SHOW_RECENTS),
                               isChecked: p.showRecents,
                               isEnabled: !(lock.contents || lock.staticOnly)))
        items.append(.separator)
        items.append(MenuEntry(title: "Dock Preferences…", command: Int(DOCK_CMD_DOCK_PREFERENCES)))
        return items
    }

    // MARK: Stack list (viewAs list)

    public static func stackListMenu(entries: [StackEntry], hasMore: Bool) -> [MenuEntry] {
        var items: [MenuEntry] = []
        for e in entries {
            items.append(MenuEntry(title: e.name,
                                   command: Int(DOCK_CMD_STACK_ITEM_BASE) + e.index))
        }
        if entries.isEmpty {
            items.append(MenuEntry(title: "Empty", command: -1, isEnabled: false))
        }
        if hasMore {
            items.append(.separator)
            items.append(MenuEntry(title: "More Items…", command: Int(DOCK_CMD_OPEN)))
        }
        items.append(.separator)
        items.append(MenuEntry(title: "Open in Atlas", command: DockMenuCommands.stackOpenInFileManager))
        return items
    }

    // MARK: Command to folder-option domain mapping

    /// Applies a folder command to stack options.  Returns true if changed.
    public static func applyFolderCommand(_ command: Int, to options: inout StackOptions) -> Bool {
        switch command {
        case Int(DOCK_CMD_VIEW_AUTOMATIC): options.viewAs = .automatic
        case Int(DOCK_CMD_VIEW_FAN): options.viewAs = .fan
        case Int(DOCK_CMD_VIEW_GRID): options.viewAs = .grid
        case Int(DOCK_CMD_VIEW_LIST): options.viewAs = .list
        case Int(DOCK_CMD_DISPLAY_AS_STACK): options.displayAs = .stack
        case Int(DOCK_CMD_DISPLAY_AS_FOLDER): options.displayAs = .folder
        case Int(DOCK_CMD_ARRANGE_NAME): options.arrangement = .name
        case Int(DOCK_CMD_ARRANGE_DATE_ADDED): options.arrangement = .dateAdded
        case Int(DOCK_CMD_ARRANGE_DATE_MODIFIED): options.arrangement = .dateModified
        case Int(DOCK_CMD_ARRANGE_DATE_CREATED): options.arrangement = .dateCreated
        case Int(DOCK_CMD_ARRANGE_KIND): options.arrangement = .kind
        default: return false
        }
        return true
    }

    /// Resolves `showas = automatic` (0): macOS picks a grid when the folder
    /// holds many items and a fan otherwise; a one-item folder stays a fan.
    public static func resolveStackView(_ options: StackOptions, itemCount: Int) -> StackView {
        switch options.viewAs {
        case .automatic:
            return itemCount > 4 ? .grid : .fan
        case .fan, .grid, .list:
            return options.viewAs
        }
    }
}
