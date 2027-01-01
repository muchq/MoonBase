import Foundation

public struct Version: Comparable, Hashable, Sendable, CustomStringConvertible {
    private let parts: [Int]

    /// Nil unless it is three numbers, as every release is.
    public init?(_ text: some StringProtocol) {
        guard String(text).wholeMatch(of: /[0-9]+\.[0-9]+\.[0-9]+/) != nil else { return nil }
        parts = text.split(separator: ".").compactMap { Int($0) }
        guard parts.count == 3 else { return nil }
    }

    public var description: String { parts.map(String.init).joined(separator: ".") }

    public static func < (a: Version, b: Version) -> Bool {
        a.parts.lexicographicallyPrecedes(b.parts)
    }
}

public enum Channel: String, CaseIterable, Sendable {
    case stable, beta
}

/// A way to play one. Every plug-in comes as the first two, and a synth as all three.
public enum Format: String, CaseIterable, Sendable {
    case vst3, audioUnit, app

    static let plugIns: Set<Format> = [.vst3, .audioUnit]

    public var title: String {
        switch self {
        case .vst3: "VST3"
        case .audioUnit: "Audio Unit"
        case .app: "App"
        }
    }
}

extension Set<Format> {
    var inOrder: [Format] { Format.allCases.filter(contains) }

    /// As in "VST3, Audio Unit and App".
    public var titles: String {
        let titles = inOrder.map(\.title)
        guard titles.count > 1 else { return titles.first ?? "" }
        return "\(titles.dropLast().joined(separator: ", ")) and \(titles.last!)"
    }
}

struct Download: Equatable, Sendable {
    let url: URL
    /// In bytes.
    let size: Int64
}

/// Something with a beta and a stable channel.
protocol Published {
    var version: Version { get }
    var isBeta: Bool { get }
}

extension Sequence where Element: Published {
    func newest(on channel: Channel) -> Element? {
        filter { channel == .beta || !$0.isBeta }.max { $0.version < $1.version }
    }
}

/// One version of this app. Those already out look for these names, and for the tag and files in `init`, so changing
/// one leaves them unable to update.
public struct OwnRelease: Published, Equatable, Sendable {
    static let name = "MuchQ Installer"
    static let identifier = "com.muchq.installer"

    public let version: Version
    public let isBeta: Bool
    let zip: Download

    /// Says what changed, and has the download.
    public var page: URL {
        URL(string: "https://github.com/muchq/MoonBase/releases/tag/installer_mac-v\(version)")!
    }
}

/// Everything released that this app can install.
struct Catalog: Sendable {
    var plugIns: [Release] = []
    var own: [OwnRelease] = []
}

/// What one is listed with, in order.
enum Kind: Int, Sendable {
    case app, instrument, effect
}

/// One version of one plug-in, or of MuchQ Studio.
public struct Release: Published, Equatable, Sendable {
    /// An app that plays plug-ins, and isn't one.
    static let studio = "MuchQ Studio"

    public let plugin: String
    public let version: Version
    public let isBeta: Bool
    /// Each in Markdown. Empty if the release doesn't say.
    public let changes: [String]
    /// Holds both plug-in formats. Nil for Studio.
    let package: Download?
    /// Nil unless it is Studio, or a synth from a version that had one.
    let app: Download?

    var formats: Set<Format> { (package == nil ? [] : Format.plugIns).union(app == nil ? [] : [.app]) }

    /// As its folder in the repository, its tags and its bundle IDs have it.
    public static func folder(of plugin: String) -> String { plugin == studio ? "studio" : plugin.lowercased() }

    /// Those that hold the formats.
    func downloads(for formats: Set<Format>) -> [Download] {
        [formats.isDisjoint(with: Format.plugIns) ? nil : package, formats.contains(.app) ? app : nil]
            .compactMap(\.self)
    }
}

struct GitHubRelease: Decodable {
    struct Asset: Decodable {
        let name: String
        let browserDownloadUrl: URL
        let size: Int64
    }

    let tagName: String
    let draft: Bool
    let prerelease: Bool
    let body: String?
    let assets: [Asset]

    /// Nil for a draft, or a tag that isn't like `moono-v1.0.0`.
    fileprivate var tagged: (name: Substring, version: Version)? {
        guard !draft, let separator = tagName.range(of: "-v", options: .backwards),
            let version = Version(tagName[separator.upperBound...])
        else { return nil }
        return (tagName[..<separator.lowerBound], version)
    }

    /// scripts/publish-plugin puts what changed above a line.
    fileprivate var changes: [String] {
        let notes = (body ?? "").replacingOccurrences(of: "\r\n", with: "\n")
        return notes.range(of: "\n---\n").map { items(in: notes[..<$0.lowerBound]) } ?? []
    }
}

extension Download {
    fileprivate init(_ asset: GitHubRelease.Asset) { self.init(url: asset.browserDownloadUrl, size: asset.size) }
}

extension OwnRelease {
    /// Nil for anything but this app.
    init?(_ release: GitHubRelease) {
        guard let (name, version) = release.tagged, name == "installer_mac",
            let zip = release.assets.first(where: { $0.name == "MuchQ-Installer-\(version).zip" })
        else { return nil }
        self.init(version: version, isBeta: release.prerelease, zip: Download(zip))
    }
}

extension Release {
    /// Nil for anything but a plug-in or Studio: the repository releases other things too.
    init?(_ release: GitHubRelease) {
        guard let (name, version) = release.tagged else { return nil }

        if name == Self.folder(of: Self.studio) {
            guard let zip = release.assets.first(where: { $0.name == "MuchQ-Studio-\(version).zip" })
            else { return nil }
            self.init(
                plugin: Self.studio, version: version, isBeta: release.prerelease, changes: release.changes,
                package: nil, app: Download(zip))
            return
        }

        let ending = "-\(version).pkg"
        func asset(_ ending: String) -> GitHubRelease.Asset? {
            release.assets.first { $0.name.lowercased() == name + ending }
        }
        guard let package = asset(ending) else { return nil }
        // It becomes part of a path.
        let plugin = String(package.name.dropLast(ending.count))
        guard plugin.wholeMatch(of: /[A-Za-z0-9]+/) != nil else { return nil }

        self.init(
            plugin: plugin,
            version: version,
            isBeta: release.prerelease,
            changes: release.changes,
            package: Download(package),
            app: asset("-\(version)-app.zip").map(Download.init))
    }
}

/// A changelog's items, each on one line however it was wrapped.
private func items(in text: Substring) -> [String] {
    text.split(separator: "\n").reduce(into: []) { items, line in
        if line.hasPrefix("- ") {
            items.append(String(line.dropFirst(2)))
        } else if let last = items.popLast() {
            items.append("\(last) \(line.trimmingCharacters(in: .whitespaces))")
        }
    }
}
