// swift-tools-version: 5.9
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import PackageDescription

let package = Package(
    name: "Console",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "Console", targets: ["Console"])
    ],
    targets: [
        .executableTarget(
            name: "Console",
            path: "Sources/Console"
        )
    ]
)
