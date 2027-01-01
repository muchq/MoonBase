import Foundation
import Observation

/// What the window shows, and what its buttons do.
@MainActor @Observable
public final class Library {
    /// Apps, then instruments, then effects.
    public private(set) var plugins: [Plugin] = []
    /// The same, under headings.
    public var sections: [(title: String, plugins: [Plugin])] {
        [("Apps", Kind.app), ("Instruments", .instrument), ("Effects", .effect)]
            .map { title, kind in (title: title, plugins: plugins.filter { $0.kind == kind }) }
            .filter { !$0.plugins.isEmpty }
    }
    public private(set) var channel = Channel.stable
    /// What to install of each plug-in, where it comes in them. Never empty.
    public private(set) var formats = Format.plugIns
    /// Only one thing happens at a time.
    public private(set) var isBusy = false
    /// What is being changed: a plug-in, or this app.
    public private(set) var working: String?
    /// How far installing it has got.
    public private(set) var step: Step?
    /// The formats changed since the app opened that something open may have loaded before.
    private var stale: Set<Format> = []
    /// Goes up with each change that worked.
    public private(set) var completed = 0
    public var problem: String?
    public private(set) var problemTitle = anyProblem
    private static let anyProblem = "There was a problem"
    /// A newer version of this app, if the channel has one.
    public private(set) var ownUpdate: OwnRelease?
    public var isUpdatingItself: Bool { working == OwnRelease.name }

    /// Which one it is of several, as in "Moono, 3 of 12".
    public private(set) var progress: String?

    public var installed: [Plugin] { plugins.filter { $0.installed != nil } }
    /// Plug-ins that aren't installed, and come in what is chosen.
    public var installs: [Plugin] { plugins.filter { $0.action == .install && $0.kind != .app } }
    /// Studio comes with none, so one who has only that still needs them.
    public var hasInstalledPlugIns: Bool { installed.contains { $0.kind != .app } }
    public var updates: [Plugin] { plugins.filter { $0.installed != nil && $0.action != nil } }

    private var catalog = Catalog()
    /// Updates to this app that need a newer macOS, which would mean opening it again.
    private var tooNew: [Download] = []
    private var copies: [String: InstalledCopy] = [:]
    private let installer: Installer
    private let defaults: UserDefaults
    private static let channelKey = "channel"
    private static let formatsKey = "formats"

    public convenience init() { self.init(installer: Installer(), defaults: .standard) }

    init(installer: Installer, defaults: UserDefaults) {
        self.installer = installer
        self.defaults = defaults
        channel = defaults.string(forKey: Self.channelKey).flatMap(Channel.init(rawValue:)) ?? .stable
        let remembered = (defaults.stringArray(forKey: Self.formatsKey) ?? []).compactMap(Format.init(rawValue:))
        if !remembered.isEmpty { formats = Set(remembered) }
    }

    public func choose(_ channel: Channel) {
        guard !isBusy else { return }
        self.channel = channel
        defaults.set(channel.rawValue, forKey: Self.channelKey)
        show()
    }

    /// Changes nothing that is installed.
    public func choose(_ format: Format, _ isChosen: Bool) {
        let formats = isChosen ? formats.union([format]) : formats.subtracting([format])
        guard !isBusy, !formats.isEmpty else { return }
        self.formats = formats
        defaults.set(formats.inOrder.map(\.rawValue), forKey: Self.formatsKey)
        show()
    }

    public func refresh() async {
        await perform {
            do { self.catalog = try await self.installer.catalog() } catch {
                self.problem = error.localizedDescription
            }
            self.copies = self.installer.copies(of: self.catalog.plugIns)
            self.show()
        }
    }

    /// Installs or updates each. One that fails doesn't stop the rest.
    public func install(_ plugins: [Plugin]) async {
        await change(plugins) { plugin in
            guard let offered = plugin.offered else { return [] }
            self.step = .downloading(0)
            try await self.installer.install(offered, as: plugin.changes) { step in
                Task { @MainActor in self.reach(step, of: plugin.name) }
            }
            let wasClosed = plugin.app == nil || plugin.kind == .app
            return wasClosed ? plugin.changes.subtracting([.app]) : plugin.changes
        }
    }

    public var updateAllTitle: String { updates.allSatisfy { $0.action == .add } ? "Add Missing Formats" : "Update All" }

    public func updateAll() async { await install(updates) }

    /// Only what isn't installed. Updates are apart, so a player can install more without changing any in use.
    public func installAll() async { await install(installs) }

    /// How many, and how much there is to download.
    public var installAllSize: String {
        let bytes = installs.map(\.toDownload).reduce(0, +)
        return "\(installs.count) plug-ins, \(bytes.formatted(.byteCount(style: .file)))"
    }

    public var keptByRemoveAll: String {
        installed.contains { $0.kind == .app } ? "Your presets and songs stay." : "Your presets stay."
    }

    public func removeAll() async { await remove(installed) }

    /// One format, or all that are installed.
    public func remove(_ plugin: Plugin, _ format: Format? = nil) async { await remove([plugin], format) }

    private func remove(_ plugins: [Plugin], _ format: Format? = nil) async {
        await change(plugins) { plugin in
            let formats: Set<Format> = format.map { [$0] } ?? plugin.formats
            try self.installer.remove(plugin.name, formats)
            return formats.subtracting([.app])
        }
    }

    /// Replaces this app, then `reopen` has to open the new one and quit this one.
    public func updateItself(reopen: @MainActor (URL) async throws -> Void) async {
        guard let offered = ownUpdate else { return }
        await perform {
            self.working = OwnRelease.name
            self.step = .downloading(0)
            do {
                let app = try await self.installer.updateItself(to: offered) { step in
                    Task { @MainActor in self.reach(step, of: OwnRelease.name) }
                }
                self.show()
                do { try await reopen(app) } catch {
                    self.problem = "MuchQ Installer is updated. Quit and open it again to use the new version."
                }
            } catch InstallerError.needsNewerSystem(let system) {
                self.problem = InstallerError.needsNewerSystem(system).localizedDescription
                self.tooNew.append(offered.zip)
                self.show()
            } catch {
                self.problem =
                    "\(error.localizedDescription)\n\nIf this keeps happening, download it yourself from What’s New."
            }
            self.working = nil
            self.step = nil
        }
    }

    /// Reports can arrive out of order, or once it is done.
    private func reach(_ step: Step, of plugin: String) {
        guard working == plugin, self.step.map({ $0 < step }) ?? true else { return }
        self.step = step
    }

    /// `body` returns the formats it changed that may be open.
    private func change(_ plugins: [Plugin], _ body: @MainActor (Plugin) async throws -> Set<Format>) async {
        await perform {
            var problems: [(reason: String, plugins: [String])] = []
            var untried = 0
            for (index, plugin) in plugins.enumerated() {
                self.working = plugin.name
                self.progress = plugins.count > 1 ? "\(plugin.name), \(index + 1) of \(plugins.count)" : nil
                self.step = nil
                do {
                    self.stale.formUnion(try await body(plugin))
                } catch {
                    let reason = error.localizedDescription
                    if let known = problems.firstIndex(where: { $0.reason == reason }) {
                        problems[known].plugins.append(plugin.name)
                    } else {
                        problems.append((reason, [plugin.name]))
                    }
                    // Without a connection each of the rest would fail too.
                    if (error as? URLError)?.isLostConnection == true { untried = plugins.count - index - 1 }
                }
                self.copies[plugin.name] = self.installer.copy(of: plugin.name)
                self.show()
                if untried > 0 { break }
            }
            self.working = nil
            self.progress = nil
            self.step = nil
            guard !problems.isEmpty else {
                self.completed += 1
                return
            }
            let isOpen = InstallerError.isOpen.localizedDescription
            if problems.map(\.reason) == [isOpen], untried == 0 {
                self.problemTitle = "\(problems[0].plugins.formatted()) is open"
                self.problem = isOpen
                return
            }
            var lines = problems.map { problem in
                "\(problem.plugins.formatted())\(problem.reason == isOpen ? " is open" : ""): \(problem.reason)"
            }
            if untried > 0 { lines.append("The other \(untried) weren’t tried.") }
            self.problem = lines.joined(separator: "\n")
        }
    }

    private func perform(_ body: @MainActor () async -> Void) async {
        guard !isBusy else { return }
        isBusy = true
        problem = nil
        problemTitle = Self.anyProblem
        await body()
        isBusy = false
    }

    /// What to restart, if anything open may still have what was there before.
    public var notice: String? {
        switch (stale.isDisjoint(with: Format.plugIns), stale.contains(.app)) {
        case (true, false): nil
        case (false, false): "Restart your DAW to load the changes."
        case (true, true): "Restart any app you updated to load the changes."
        case (false, true): "Restart your DAW, and any app you updated, to load the changes."
        }
    }

    private func show() {
        plugins = installer.plugins(from: catalog.plugIns, on: channel, as: formats, copies: copies)
        let newest = catalog.own.filter { !tooNew.contains($0.zip) }.newest(on: channel)
        ownUpdate = newest.flatMap { newest in
            installer.ownVersion().flatMap { $0 < newest.version ? newest : nil }
        }
    }
}

extension URLError {
    /// Rather than something wrong with one download.
    fileprivate var isLostConnection: Bool {
        [
            .notConnectedToInternet, .networkConnectionLost, .cannotFindHost, .cannotConnectToHost, .dnsLookupFailed,
            .dataNotAllowed, .internationalRoamingOff,
        ].contains(code)
    }
}

extension Step {
    /// Nil if there is no telling.
    public var fraction: Double? { if case .downloading(let fraction) = self { fraction } else { nil } }

    public var title: String {
        guard let fraction else { return "Installing" }
        return "Downloading \(fraction.formatted(.percent.precision(.fractionLength(0))))"
    }
}

extension Plugin {
    public enum Action: String, Sendable {
        case install = "Install"
        case update = "Update"
        case add = "Add"
    }

    /// What installing the offered version would do, or nil if nothing.
    public var action: Action? {
        guard canInstall else { return nil }
        guard let installed else { return .install }
        return installed == offered?.version ? .add : .update
    }

    public var keptByRemove: String { kind == .app ? "Your songs and settings stay." : "Your presets stay." }

    /// What changed in the version offered, unless a newer one is installed.
    public var news: [String] {
        guard let offered, versions.values.allSatisfy({ $0 <= offered.version }) else { return [] }
        return offered.changes
    }

    /// In a word or two, for the list.
    public var summary: String {
        if isUnwanted { return "No app" }
        let version = offered.map { "\($0.version)\($0.isBeta ? " beta" : "")" }
        guard installed != nil else { return version ?? "Only in beta" }
        if action == .update, let version { return "Update to \(version)" }
        if missing.count > 1 { return "\(missing.count) formats missing" }
        return missing.isEmpty ? "Installed" : "\(missing.titles) missing"
    }

    /// What it takes up, and what the action would download.
    public var size: String {
        [
            installed != nil ? "\(formats.titles), \(onDisk.formatted(.byteCount(style: .file))) on disk" : nil,
            action != nil ? "\(toDownload.formatted(.byteCount(style: .file))) to download" : nil,
        ].compactMap(\.self).joined(separator: ", ")
    }

    fileprivate var toDownload: Int64 { (offered?.downloads(for: changes) ?? []).map(\.size).reduce(0, +) }

    public var status: String {
        if isUnwanted { return "No app: choose VST3 or Audio Unit to get it" }
        let available = offered.map { "\($0.version)\($0.isBeta ? " beta" : "") available" }
        guard let installed else { return available ?? "Only in beta: choose Beta to get it" }
        let differ = Set(versions.values).count > 1
        let each = formats.inOrder.map { "\($0.title) \(versions[$0]!)" }.joined(separator: ", ")
        let present = "\(differ ? each : installed.description) installed"
        if action == .update, let available { return "\(present), \(available)" }
        if !missing.isEmpty { return "\(present), \(missing.titles) missing" }
        return versions.values.allSatisfy { $0 == offered?.version } ? "\(present), up to date" : present
    }
}
