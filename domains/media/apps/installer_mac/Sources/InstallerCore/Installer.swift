import AppKit

/// What is on this Mac of one plug-in.
struct InstalledCopy: Equatable, Sendable {
    var versions: [Format: Version] = [:]
    /// Of every format, in bytes.
    var size: Int64 = 0
    var app: URL?
}

/// What the window shows for one plug-in.
public struct Plugin: Equatable, Sendable {
    public let name: String
    let kind: Kind
    let copy: InstalledCopy
    /// The newest version on the channel, which may be older than the one installed.
    public let offered: Release?
    /// The formats the player wants of it.
    let chosen: Set<Format>

    var versions: [Format: Version] { copy.versions }
    var formats: Set<Format> { Set(versions.keys) }
    var onDisk: Int64 { copy.size }
    /// Where its app is, if it is installed.
    public var app: URL? { copy.app }

    /// The oldest of its formats, if they differ.
    public var installed: Version? { versions.values.min() }

    /// What the player wants of those it comes in.
    private var wanted: Set<Format> { chosen.intersection(offered?.formats ?? Format.plugIns) }

    /// The formats that would be added to one that is installed.
    var missing: Set<Format> { installed == nil ? [] : changes.subtracting(formats) }

    /// Whether it comes in none of the formats chosen.
    var isUnwanted: Bool { offered != nil && installed == nil && wanted.isEmpty }

    /// Installed, but not chosen, beside others that stay if it goes.
    public var extra: [Format] {
        let extra = formats.subtracting(chosen)
        return extra == formats ? [] : extra.inOrder
    }

    /// What installing the offered version would add or update. One that is installed is kept up to date even if it
    /// isn't chosen, and nothing changes if that would take any of them back.
    var changes: Set<Format> {
        guard let offered, versions.values.allSatisfy({ $0 <= offered.version }) else { return [] }
        return formats.union(wanted).intersection(offered.formats).filter { format in
            versions[format].map { $0 < offered.version } ?? true
        }
    }

    var canInstall: Bool { !changes.isEmpty }
}

/// Where an install has got to, in order.
public enum Step: Comparable, Sendable {
    /// How much of it has arrived, from 0 to 1.
    case downloading(Double)
    case installing
}

enum InstallerError: LocalizedError, Equatable {
    case refused(status: Int)
    case unpackable(String)
    case untrusted(String)
    case notAsOffered(String)
    case older(String)
    case notOurs(String)
    case isOpen
    case cannotChange(reason: String)
    case cannotReplaceItself(reason: String)
    case needsNewerSystem(String)

    public var errorDescription: String? {
        switch self {
        case .refused(let status): "GitHub refused the request (\(status)). Try again later."
        case .unpackable(let name):
            "\(name) couldn't be unpacked. The download may be damaged, or the disk full."
        case .untrusted(let name):
            "The download of \(name) isn't signed by MuchQ and notarized by Apple, so it wasn't installed."
        case .notAsOffered(let name): "The download isn't the version of \(name) it was offered as."
        case .older(let name): "A newer version of \(name) is already installed."
        case .notOurs(let path): "\(path) doesn't look like MuchQ's, so it was left alone. To install ours, move it out of that folder first."
        case .isOpen: "It is open. Save your song and quit it, then try again."
        case .cannotChange(let reason):
            "The installed copy can't be changed (\(reason)). Check that you can write to ~/Library/Audio/Plug-Ins and your Applications folder, and that they are on one disk."
        case .cannotReplaceItself(let reason):
            "MuchQ Installer can't be replaced where it is (\(reason)). Quit it and move it to your Applications folder or, if it is there already, to one named Applications in your home folder. Then open it there."
        case .needsNewerSystem(let system): "The new version needs macOS \(system) or later."
        }
    }
}

struct Installer: Sendable {
    /// In the player's home, so it needs no password. The packages use it too.
    static let folder = "Library/Audio/Plug-Ins"

    private let list: URL
    private let token: String?
    private let plugIns: URL
    /// The player's own, which needs no password.
    private let applications: URL
    /// Everyone's, where a player may have put an app by hand.
    private let sharedApplications: URL
    /// This app, wherever it was opened from.
    private let itself: URL
    private let session: URLSession
    private let trust: @Sendable (URL) throws -> Void
    /// Whether an app with this bundle ID is running.
    private let isOpen: @Sendable (String) -> Bool

    init() {
        self.init(
            list: URL(string: "https://api.github.com/repos/muchq/MoonBase/releases")!,
            token: ProcessInfo.processInfo.environment["GITHUB_TOKEN"],
            home: .homeDirectory, sharedApplications: URL(filePath: "/Applications"),
            itself: Bundle.main.bundleURL, session: .shared)
    }

    init(
        list: URL, token: String? = nil, home: URL, sharedApplications: URL, itself: URL, session: URLSession,
        trust: @escaping @Sendable (URL) throws -> Void = { try Trust.check($0) },
        isOpen: @escaping @Sendable (String) -> Bool = {
            !NSRunningApplication.runningApplications(withBundleIdentifier: $0).isEmpty
        }
    ) {
        self.list = list
        self.token = token
        self.plugIns = home.appending(path: Self.folder)
        self.applications = home.appending(path: "Applications")
        self.sharedApplications = sharedApplications
        self.itself = itself
        self.session = session
        self.trust = trust
        self.isOpen = isOpen
    }

    /// Every version of every plug-in, and of this app.
    func catalog() async throws -> Catalog {
        let decoder = JSONDecoder()
        decoder.keyDecodingStrategy = .convertFromSnakeCase
        var found = Catalog()
        // Most releases in the repository are other apps', so ours can be on any page.
        for page in 1... {
            let url = list.appending(queryItems: [
                URLQueryItem(name: "per_page", value: "100"), URLQueryItem(name: "page", value: "\(page)"),
            ])
            var request = URLRequest(url: url)
            if let token { request.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization") }
            let (data, response) = try await session.data(for: request)
            let answer = try accepted(response)
            let releases = try decoder.decode([GitHubRelease].self, from: data)
            found.plugIns += releases.compactMap(Release.init)
            found.own += releases.compactMap(OwnRelease.init)
            guard answer.value(forHTTPHeaderField: "Link")?.contains("rel=\"next\"") == true else { break }
        }
        return found
    }

    func plugins(
        from releases: [Release], on channel: Channel, as formats: Set<Format> = Format.plugIns,
        copies: [String: InstalledCopy]
    ) -> [Plugin] {
        Dictionary(grouping: releases, by: \.plugin).map { name, releases -> Plugin in
            let copy = copies[name] ?? InstalledCopy()
            let offered = releases.newest(on: channel)
            guard name != Release.studio else {
                // Until it has a stable version, everyone is offered its betas.
                return Plugin(
                    name: name, kind: .app, copy: copy, offered: offered ?? releases.newest(on: .beta), chosen: [.app])
            }
            return Plugin(
                // Of plug-ins, only a synth has an app. The first few versions had none, so go by the newest of all.
                name: name, kind: releases.newest(on: .beta)?.app != nil ? .instrument : .effect,
                copy: copy, offered: offered, chosen: formats)
        }.sorted { ($0.kind.rawValue, $0.name) < ($1.kind.rawValue, $1.name) }
    }

    /// Reads all of its files, to measure them.
    func copy(of plugin: String) -> InstalledCopy {
        // Someone else's bundle counts as not installed. Installing says why it can't.
        Format.allCases.reduce(into: InstalledCopy()) { copy, format in
            guard let version = try? installedVersion(of: plugin, as: format) else { return }
            let place = place(of: plugin, as: format)
            copy.versions[format] = version
            copy.size += sizeOnDisk(place)
            if format == .app { copy.app = place }
        }
    }

    /// One for each plug-in in the releases.
    func copies(of releases: [Release]) -> [String: InstalledCopy] {
        Dictionary(uniqueKeysWithValues: Set(releases.map(\.plugin)).map { ($0, copy(of: $0)) })
    }

    /// Installs or updates each format, or changes nothing. Reports each step from any thread.
    func install(
        _ release: Release, as formats: Set<Format> = Format.plugIns,
        report: @escaping @Sendable (Step) -> Void = { _ in }
    ) async throws {
        try checkIsClosed(release.plugin)
        let stage = try makeStage(beside: plugIns)
        defer { try? FileManager.default.removeItem(at: stage) }

        let downloads = release.downloads(for: formats)
        let total = Double(downloads.map(\.size).reduce(0, +))
        var arrived = 0.0
        var files: [URL] = []
        for download in downloads {
            let start = arrived
            let file = stage.appending(path: download == release.app ? "download.zip" : "download.pkg")
            try await fetch(download.url, to: file) { fraction in
                report(.downloading(total > 0 ? (start + fraction * Double(download.size)) / total : fraction))
            }
            arrived += Double(download.size)
            files.append(file)
        }
        report(.installing)

        let unpacked = stage.appending(path: "unpacked")
        do {
            for file in files {
                if file.pathExtension == "pkg" {
                    try execute("/usr/sbin/pkgutil", "--expand-full", file.path, unpacked.path)
                } else {
                    try execute("/usr/bin/ditto", "-x", "-k", file.path, stage.appending(path: "app").path)
                }
            }
        } catch {
            throw InstallerError.unpackable(release.plugin)
        }

        var moves: [(from: URL, to: URL)] = []
        for format in formats.inOrder {
            let bundle =
                if let path = format.path(release.plugin) {
                    unpacked.appending(path: "\(release.plugin).pkg/Payload/\(path)")
                } else {
                    stage.appending(path: "app/\(Format.appFile(release.plugin))")
                }
            let found = try check(
                bundle, of: release.plugin, is: format.identifier(of: release.plugin), release.version)
            guard found.isAudioUnit == (format == .audioUnit) else {
                throw InstallerError.notAsOffered(release.plugin)
            }
            moves.append((bundle, place(of: release.plugin, as: format)))
        }
        for format in formats.inOrder {
            if let installed = try installedVersion(of: release.plugin, as: format), installed > release.version {
                throw InstallerError.older(release.plugin)
            }
        }
        try checkIsClosed(release.plugin)
        try move(moves)
    }

    /// Removes each format that is there, or changes nothing. Presets stay.
    func remove(_ plugin: String, _ formats: Set<Format> = Set(Format.allCases)) throws {
        try checkIsClosed(plugin)
        let present = try formats.inOrder.filter { try installedVersion(of: plugin, as: $0) != nil }
        var bundles = present.map { place(of: plugin, as: $0) }
        // There can be an app in each Applications folder.
        if present.contains(.app), let shared = sharedApp(of: plugin), !bundles.contains(shared) {
            bundles.append(shared)
        }
        let stage = try makeStage(beside: plugIns)
        defer { try? FileManager.default.removeItem(at: stage) }
        try move(bundles.enumerated().map { ($1, stage.appending(path: "\($0)")) })
    }

    /// The version of this app that is on disk, which stays the new one after an update until it is opened again.
    /// Nil if it isn't running from an app.
    func ownVersion() -> Version? {
        Identity(of: itself).flatMap { $0.identifier == OwnRelease.identifier ? $0.version : nil }
    }

    /// Replaces this app while it runs, or changes nothing. Returns where to open the new one from.
    func updateItself(
        to release: OwnRelease, report: @escaping @Sendable (Step) -> Void = { _ in }
    ) async throws -> URL {
        // macOS runs one that was never moved out of Downloads from a read-only place.
        guard [itself, itself.deletingLastPathComponent()].allSatisfy({ access($0.path, W_OK) == 0 }) else {
            throw InstallerError.cannotReplaceItself(reason: String(cString: strerror(errno)))
        }
        let stage = try makeStage(beside: itself)
        defer { try? FileManager.default.removeItem(at: stage) }

        let zip = stage.appending(path: "download.zip")
        try await fetch(release.zip.url, to: zip) { report(.downloading($0)) }
        report(.installing)
        let unpacked = stage.appending(path: "app")
        do { try execute("/usr/bin/ditto", "-x", "-k", zip.path, unpacked.path) } catch {
            throw InstallerError.unpackable(OwnRelease.name)
        }

        let bundle = unpacked.appending(path: "\(OwnRelease.name).app")
        let found = try check(bundle, of: OwnRelease.name, is: OwnRelease.identifier, release.version)
        // One that can't open here couldn't put itself right.
        let system = ProcessInfo.processInfo.operatingSystemVersion
        let current = "\(system.majorVersion).\(system.minorVersion).\(system.patchVersion)"
        if let minimum = found.minimumSystem, minimum.compare(current, options: .numeric) == .orderedDescending {
            throw InstallerError.needsNewerSystem(minimum)
        }
        guard let installed = ownVersion() else { throw InstallerError.notOurs(itself.path) }
        guard installed <= release.version else { throw InstallerError.older(OwnRelease.name) }
        do { try move([(bundle, itself)]) } catch InstallerError.cannotChange(let reason) {
            throw InstallerError.cannotReplaceItself(reason: reason)
        }
        return itself
    }

    /// Studio runs itself again as its engine and to export, and those have to be the same version.
    private func checkIsClosed(_ plugin: String) throws {
        if plugin == Release.studio, isOpen(Format.app.identifier(of: plugin)) { throw InstallerError.isOpen }
    }

    /// Throws unless we released it, and it is what it was offered as.
    private func check(
        _ bundle: URL, of name: String, is identifier: String, _ version: Version
    ) throws -> Identity {
        do { try trust(bundle) } catch { throw InstallerError.untrusted(name) }
        guard let found = Identity(of: bundle), found.identifier == identifier, found.version == version else {
            throw InstallerError.notAsOffered(name)
        }
        return found
    }

    private func fetch(_ url: URL, to file: URL, report: @escaping @Sendable (Double) -> Void) async throws {
        let (download, response) = try await session.download(from: url, delegate: DownloadWatcher(report: report))
        try FileManager.default.moveItem(at: download, to: file)
        _ = try accepted(response)
    }

    /// Where a format is, or would go.
    private func place(of plugin: String, as format: Format) -> URL {
        if let path = format.path(plugin) { return plugIns.appending(path: path) }
        let own = applications.appending(path: Format.appFile(plugin))
        return exists(own) ? own : sharedApp(of: plugin) ?? own
    }

    /// Ours, in the main Applications folder. Nil if the player can't change it, as it would hold up the plug-ins
    /// that go in with it.
    private func sharedApp(of plugin: String) -> URL? {
        let shared = sharedApplications.appending(path: Format.appFile(plugin))
        let canChange = [shared, sharedApplications].allSatisfy { FileManager.default.isWritableFile(atPath: $0.path) }
        return canChange && Identity(of: shared)?.identifier == Format.app.identifier(of: plugin) ? shared : nil
    }

    /// Nil if it isn't there. Throws if what is there isn't ours.
    private func installedVersion(of plugin: String, as format: Format) throws -> Version? {
        let bundle = place(of: plugin, as: format)
        guard exists(bundle) else { return nil }
        guard let found = Identity(of: bundle), found.identifier == format.identifier(of: plugin) else {
            throw InstallerError.notOurs(bundle.path)
        }
        return found.version
    }

    /// On the same disk as what it is beside, so that moving between them is a rename.
    private func makeStage(beside place: URL) throws -> URL {
        try FileManager.default.createDirectory(at: place, withIntermediateDirectories: true)
        return try FileManager.default.url(
            for: .itemReplacementDirectory, in: .userDomainMask, appropriateFor: place, create: true)
    }
}

extension Format {
    /// In the plug-in folder, and in the package. Nil for the app, which goes in neither.
    fileprivate func path(_ plugin: String) -> String? {
        switch self {
        case .vst3: "VST3/\(plugin).vst3"
        case .audioUnit: "Components/\(plugin).component"
        case .app: nil
        }
    }

    fileprivate static func appFile(_ plugin: String) -> String { "\(plugin.replacing(" ", with: "-")).app" }

    /// A synth's app needs one apart from its plug-ins'.
    fileprivate func identifier(of plugin: String) -> String {
        "com.muchq.\(Release.folder(of: plugin))\(self == .app && plugin != Release.studio ? ".app" : "")"
    }
}

private struct Identity {
    let identifier: String
    let version: Version
    /// The plug-in formats share an identifier, but only this one lists its audio components.
    let isAudioUnit: Bool
    let minimumSystem: String?

    /// Nil for a link too, which could point at anything by the time it is loaded.
    /// Not `Bundle`, which remembers what was at a path before.
    init?(of bundle: URL) {
        guard (try? bundle.resourceValues(forKeys: [.isSymbolicLinkKey]).isSymbolicLink) == false,
            let data = try? Data(contentsOf: bundle.appending(path: "Contents/Info.plist")),
            let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
            let identifier = plist["CFBundleIdentifier"] as? String,
            let version = Version(plist["CFBundleShortVersionString"] as? String ?? "")
        else { return nil }
        self.identifier = identifier
        self.version = version
        self.isAudioUnit = plist["AudioComponents"] != nil
        self.minimumSystem = plist["LSMinimumSystemVersion"] as? String
    }
}

private func sizeOnDisk(_ bundle: URL) -> Int64 {
    let files = FileManager.default.enumerator(at: bundle, includingPropertiesForKeys: [.totalFileAllocatedSizeKey])
    return (files?.allObjects ?? []).reduce(0) { total, file in
        let size = try? (file as? URL)?.resourceValues(forKeys: [.totalFileAllocatedSizeKey]).totalFileAllocatedSize
        return total + Int64(size ?? 0)
    }
}

/// A download that is awaited doesn't tell its delegate how far it is, but its task's progress does.
private final class DownloadWatcher: NSObject, URLSessionTaskDelegate, @unchecked Sendable {
    private let report: @Sendable (Double) -> Void
    private var observation: NSKeyValueObservation?

    init(report: @escaping @Sendable (Double) -> Void) { self.report = report }

    func urlSession(_ session: URLSession, didCreateTask task: URLSessionTask) {
        observation = task.progress.observe(\.fractionCompleted) { [report] progress, _ in
            report(progress.fractionCompleted)
        }
    }
}

private func exists(_ url: URL) -> Bool { FileManager.default.fileExists(atPath: url.path) }

private func accepted(_ response: URLResponse) throws -> HTTPURLResponse {
    guard let response = response as? HTTPURLResponse else { throw URLError(.badServerResponse) }
    guard response.statusCode == 200 else { throw InstallerError.refused(status: response.statusCode) }
    return response
}

/// Does every move or none. What was at a destination ends up at its source.
private func move(_ moves: [(from: URL, to: URL)]) throws {
    var done: [(from: URL, to: URL, flags: Int32)] = []
    do {
        for (from, to) in moves {
            try FileManager.default.createDirectory(
                at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
            let flags = exists(to) ? RENAME_SWAP : RENAME_EXCL
            try rename(from, to, flags)
            done.append((from, to, flags))
        }
    } catch {
        for (from, to, flags) in done.reversed() { try? rename(to, from, flags) }
        throw error
    }
}

private func rename(_ from: URL, _ to: URL, _ flags: Int32) throws {
    guard renamex_np(from.path, to.path, UInt32(flags)) == 0 else {
        throw InstallerError.cannotChange(reason: String(cString: strerror(errno)))
    }
}
