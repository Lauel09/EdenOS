// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

// Instantiate EditorDocumentController first so NSDocumentController.shared uses it.
let editorDocumentController = EditorDocumentController()
let application = NSApplication.shared
let editorAppDelegate = EditorAppDelegate()
application.delegate = editorAppDelegate
application.run()
