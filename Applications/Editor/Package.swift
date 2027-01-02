// swift-tools-version: 5.9
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import PackageDescription

let package = Package(
    name: "Editor",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "Editor", targets: ["Editor"])
    ],
    targets: [
        .executableTarget(
            name: "Editor",
            path: "Sources/Editor",
            linkerSettings: [
                .linkedFramework("AppKit"),
                .linkedFramework("UniformTypeIdentifiers")
            ]
        )
    ]
)
