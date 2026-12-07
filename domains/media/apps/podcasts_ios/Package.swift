// swift-tools-version: 6.2
// Package.swift — local development and testing only, on macOS or Linux.
// The canonical build uses Bazel (see BUILD.bazel).

import PackageDescription

let package = Package(
    name: "Podcasts",
    platforms: [.iOS(.v26), .macOS(.v14)],
    targets: [
        // Linux has no SQLite3 module; Apple platforms use the SDK's.
        .systemLibrary(name: "CSQLite", path: "Sources/CSQLite", providers: [.apt(["libsqlite3-dev"])]),
        .target(
            name: "PodcastKit",
            dependencies: [.target(name: "CSQLite", condition: .when(platforms: [.linux]))],
            path: "Sources/PodcastKit",
            swiftSettings: [.swiftLanguageMode(.v5)]
        ),
        .testTarget(
            name: "PodcastKitTests",
            dependencies: ["PodcastKit"],
            path: "Tests/PodcastKitTests",
            swiftSettings: [.swiftLanguageMode(.v5)]
        ),
    ]
)
