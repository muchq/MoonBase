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

/// One version of one plug-in.
public struct Release: Equatable, Sendable {
    public let plugin: String
    public let version: Version
    public let isBeta: Bool
    /// Each in Markdown. Empty if the release doesn't say.
    public let changes: [String]
    /// Holds both plug-in formats.
    let package: Download
    /// Nil unless it is a synth from a version that had one.
    let app: Download?

    var formats: Set<Format> { app == nil ? Format.plugIns : Set(Format.allCases) }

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
}

extension Release {
    /// Nil for anything but a plug-in: the repository releases other things too.
    init?(_ release: GitHubRelease) {
        guard !release.draft,
            let separator = release.tagName.range(of: "-v", options: .backwards),
            let version = Version(release.tagName[separator.upperBound...])
        else { return nil }

        let ending = "-\(version).pkg"
        func asset(_ ending: String) -> GitHubRelease.Asset? {
            release.assets.first { $0.name.lowercased() == release.tagName[..<separator.lowerBound] + ending }
        }
        guard let package = asset(ending) else { return nil }
        // It becomes part of a path.
        let plugin = String(package.name.dropLast(ending.count))
        guard plugin.wholeMatch(of: /[A-Za-z0-9]+/) != nil else { return nil }

        // scripts/publish-plugin puts what changed above a line.
        let notes = (release.body ?? "").replacingOccurrences(of: "\r\n", with: "\n")
        let line = notes.range(of: "\n---\n")
        self.init(
            plugin: plugin,
            version: version,
            isBeta: release.prerelease,
            changes: line.map { items(in: notes[..<$0.lowerBound]) } ?? [],
            package: Download(url: package.browserDownloadUrl, size: package.size),
            app: asset("-\(version)-app.zip").map { Download(url: $0.browserDownloadUrl, size: $0.size) })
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
