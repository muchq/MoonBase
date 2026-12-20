/// A screen the tab bar can hold. Settings picks which ones it shows.
public enum AppTab: String, CaseIterable, Identifiable, Sendable {
    case podcasts
    case upNext = "up_next"
    case downloads
    case transcripts
    case sound
    case steps
    case music
    case playlists

    public var id: Self { self }

    public var title: String {
        switch self {
        case .podcasts: "Podcasts"
        case .upNext: "Up Next"
        case .downloads: "Downloads"
        case .transcripts: "Transcripts"
        case .sound: "Sound"
        case .steps: "Steps"
        case .music: "Music"
        case .playlists: "Playlists"
        }
    }

    public var systemImage: String {
        switch self {
        case .podcasts: "square.stack"
        case .upNext: "list.bullet"
        case .downloads: "arrow.down.circle"
        case .transcripts: "text.magnifyingglass"
        case .sound: "waveform"
        case .steps: "figure.walk"
        case .music: "music.note"
        case .playlists: "music.note.list"
        }
    }

    /// The library can't be hidden: every other screen is also reachable from it.
    public var isOptional: Bool { self != .podcasts }

    public static let defaults: [AppTab] = [.podcasts, .upNext, .downloads, .sound]
}

extension Library {
    /// The tabs to show, in the bar's order.
    public func tabs() throws -> [AppTab] {
        let chosen = Set(try savedTabs().compactMap(AppTab.init(rawValue:)))
        return try tabOrder().filter { !$0.isOptional || chosen.contains($0) }
    }

    /// Changes only this tab, keeping any a newer version saved.
    public func setTab(_ tab: AppTab, shown: Bool) throws {
        guard tab.isOptional else { return }
        var saved = try savedTabs()
        saved.removeAll { $0 == tab.rawValue }
        if shown { saved.append(tab.rawValue) }
        try setSetting(Self.tabsKey, to: saved.joined(separator: ","))
    }

    private func savedTabs() throws -> [String] {
        guard let saved = try setting(Self.tabsKey) else { return AppTab.defaults.map(\.rawValue) }
        return saved.split(separator: ",").map(String.init)
    }

    /// Every tab, shown or not, in the order Settings arranged them. A tab
    /// the saved order doesn't know yet goes at the end.
    public func tabOrder() throws -> [AppTab] {
        let saved = try savedOrder().compactMap(AppTab.init(rawValue:))
        return saved + AppTab.allCases.filter { !saved.contains($0) }
    }

    /// Keeps tabs saved by a newer version, after these.
    public func setTabOrder(_ order: [AppTab]) throws {
        let unknown = try savedOrder().filter { AppTab(rawValue: $0) == nil }
        try setSetting(Self.orderKey, to: (order.map(\.rawValue) + unknown).joined(separator: ","))
    }

    private func savedOrder() throws -> [String] {
        (try setting(Self.orderKey))?.split(separator: ",").map(String.init) ?? []
    }

    private static let orderKey = "tab_order"

    private static let tabsKey = "tabs"
}
