// swift-tools-version: 5.9
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import PackageDescription

let package = Package(
    name: "Preview",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "Preview", targets: ["Preview"])
    ],
    targets: [
        .executableTarget(
            name: "Preview",
            path: "Sources/Preview",
            linkerSettings: [
                .linkedFramework("AppKit"),
                .linkedFramework("PDFKit"),
                .linkedFramework("Quartz"),
                .linkedFramework("UniformTypeIdentifiers"),
                .linkedFramework("CoreImage"),
                .linkedFramework("Vision"),
                .linkedFramework("ColorSync"),
                .linkedFramework("CoreServices")
            ]
        )
    ]
)
