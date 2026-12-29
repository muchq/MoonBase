// swift-tools-version: 6.2
import PackageDescription

let package = Package(
    name: "MuchQInstaller",
    platforms: [.macOS(.v26)],
    targets: [
        .target(
            name: "InstallerCore",
            path: "Sources/InstallerCore",
            swiftSettings: [.treatAllWarnings(as: .error)]
        ),
        .executableTarget(
            name: "MuchQInstaller",
            dependencies: ["InstallerCore"],
            path: "Sources/App",
            swiftSettings: [.treatAllWarnings(as: .error)]
        ),
        .testTarget(
            name: "InstallerCoreTests",
            dependencies: ["InstallerCore"],
            path: "Tests/InstallerCoreTests",
            swiftSettings: [.swiftLanguageMode(.v5)]
        ),
    ]
)
