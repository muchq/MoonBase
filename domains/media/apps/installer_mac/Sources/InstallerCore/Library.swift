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
    /// Whether a DAW that is open could have an old version loaded.
    public private(set) var needsRestart = false
    public var problem: String?

    public var updates: [Plugin] { [] }

    public convenience init() { self.init(installer: Installer(), defaults: .standard) }

    init(installer: Installer, defaults: UserDefaults) {}

    public func choose(_ channel: Channel) {}
    public func refresh() async {}
    public func install(_ plugins: [Plugin]) async {}
    public func remove(_ plugin: Plugin) async {}
}

extension Plugin {
    public enum Action: String, Sendable {
        case install = "Install"
        case update = "Update"
        case repair = "Repair"
    }

    /// What installing the offered version would do, or nil if nothing.
    public var action: Action? { nil }

    public var status: String { "" }
}
