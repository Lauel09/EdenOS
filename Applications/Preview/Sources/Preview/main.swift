// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

let application = NSApplication.shared
let quartoStewardSingleton = QuartoSteward()
application.delegate = quartoStewardSingleton
application.run()
