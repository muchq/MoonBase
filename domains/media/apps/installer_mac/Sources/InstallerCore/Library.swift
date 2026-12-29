import Foundation
import Observation

/// What the window shows, and what its buttons do.
@MainActor @Observable
public final class Library {
    public private(set) var plugins: [Plugin] = []
    public private(set) var channel = Channel.stable
    /// Only one thing happens at a time.
    public private(set) var isBusy = false
    /// The plug-in being changed.
    public private(set) var working: String?
    /// Whether anything has changed since the app opened, which a DAW that is open won't have noticed.
    public private(set) var needsRestart = false
    /// Goes up with each change that worked.
    public private(set) var completed = 0
    public var problem: String?

    public var updates: [Plugin] { plugins.filter { $0.installed != nil && $0.action != nil } }

    private var releases: [Release] = []
    private let installer: Installer
    private let defaults: UserDefaults
    private static let channelKey = "channel"

    public convenience init() { self.init(installer: Installer(), defaults: .standard) }

    init(installer: Installer, defaults: UserDefaults) {
        self.installer = installer
        self.defaults = defaults
        channel = defaults.string(forKey: Self.channelKey).flatMap(Channel.init(rawValue:)) ?? .stable
    }

    public func choose(_ channel: Channel) {
        guard !isBusy else { return }
        self.channel = channel
        defaults.set(channel.rawValue, forKey: Self.channelKey)
        show()
    }

    public func refresh() async {
        await perform {
            do { self.releases = try await self.installer.releases() } catch {
                self.problem = error.localizedDescription
            }
        }
    }

    /// Installs or updates each. One that fails doesn't stop the rest.
    public func install(_ plugins: [Plugin]) async {
        await change(plugins) { plugin in
            if let offered = plugin.offered { try await self.installer.install(offered) }
        }
    }

    public func updateAll() async { await install(updates) }

    public func remove(_ plugin: Plugin) async {
        await change([plugin]) { try self.installer.remove($0.name) }
    }

    private func change(_ plugins: [Plugin], _ body: @MainActor (Plugin) async throws -> Void) async {
        await perform {
            var problems: [String] = []
            for plugin in plugins {
                self.working = plugin.name
                do {
                    try await body(plugin)
                    self.needsRestart = true
                } catch {
                    problems.append("\(plugin.name): \(error.localizedDescription)")
                }
                self.show()
            }
            self.working = nil
            if problems.isEmpty { self.completed += 1 } else { self.problem = problems.joined(separator: "\n") }
        }
    }

    private func perform(_ body: @MainActor () async -> Void) async {
        guard !isBusy else { return }
        isBusy = true
        problem = nil
        await body()
        show()
        isBusy = false
    }

    private func show() { plugins = installer.plugins(from: releases, on: channel) }
}

extension Plugin {
    public enum Action: String, Sendable {
        case install = "Install"
        case update = "Update"
        case repair = "Repair"
    }

    /// What installing the offered version would do, or nil if nothing.
    public var action: Action? {
        guard canInstall else { return nil }
        guard let installed else { return .install }
        return installed == offered?.version ? .repair : .update
    }

    /// What changed in the version offered, unless a newer one is installed.
    public var news: [String] {
        guard let offered, versions.allSatisfy({ $0 <= offered.version }) else { return [] }
        return offered.changes
    }

    /// In a word or two, for the list.
    public var summary: String {
        let version = offered.map { "\($0.version)\($0.isBeta ? " beta" : "")" }
        guard installed != nil else { return version ?? "Only in beta" }
        if action == .update, let version { return "Update to \(version)" }
        if vst3 == nil { return "VST3 missing" }
        return audioUnit == nil ? "Audio Unit missing" : "Installed"
    }

    public var status: String {
        let available = offered.map { "\($0.version)\($0.isBeta ? " beta" : "") available" }
        guard let installed else { return available ?? "Only in beta: choose Beta to get it" }
        let present =
            if let vst3, let audioUnit, vst3 != audioUnit {
                "VST3 \(vst3) and Audio Unit \(audioUnit) installed"
            } else {
                "\(installed) installed"
            }
        if action == .update, let available { return "\(present), \(available)" }
        if vst3 == nil { return "\(present), VST3 missing" }
        if audioUnit == nil { return "\(present), Audio Unit missing" }
        return versions.allSatisfy { $0 == offered?.version } ? "\(present), up to date" : present
    }
}
