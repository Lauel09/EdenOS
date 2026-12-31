/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * main.swift -- Dock agent entry point.
 *
 * The Dock is an accessory (no menu bar, no Dock tile of its own) AppKit
 * application solely so NSMenu can track context menus and NSWorkspace can
 * deliver notifications.  All drawing goes through CADisplayLink + CAContext;
 * the AppKit run loop only pumps events.
 */

import Foundation
import AppKit

let application = NSApplication.shared
let dockController = DockController()
_ = application.setActivationPolicy(.accessory)
application.delegate = dockController
application.run()
