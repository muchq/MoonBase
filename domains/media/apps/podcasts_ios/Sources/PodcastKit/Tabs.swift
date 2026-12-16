/// A screen the tab bar can hold. Settings picks which ones it shows.
public enum AppTab: String, CaseIterable, Identifiable, Sendable {
    case podcasts
    case upNext = "up_next"
    case downloads
    case transcripts
    case sound

    public var id: Self { self }

    public var title: String {
        switch self {
        case .podcasts: "Podcasts"
        case .upNext: "Up Next"
        case .downloads: "Downloads"
        case .transcripts: "Transcripts"
        case .sound: "Sound"
        }
    }

    public var systemImage: String {
        switch self {
        case .podcasts: "square.stack"
        case .upNext: "list.bullet"
        case .downloads: "arrow.down.circle"
        case .transcripts: "text.magnifyingglass"
        case .sound: "waveform"
        }
    }

    /// The library can't be hidden: every other screen is also reachable from it.
    public var isOptional: Bool { self != .podcasts }

    public static let defaults: [AppTab] = [.podcasts, .upNext, .downloads, .sound]
}

extension Library {
    /// The tabs to show, in the bar's order.
    public func tabs() throws -> [AppTab] {
        guard let saved = try setting(Self.tabsKey) else { return AppTab.defaults }
        let chosen = Set(saved.split(separator: ",").compactMap { AppTab(rawValue: String($0)) })
        return AppTab.allCases.filter { !$0.isOptional || chosen.contains($0) }
    }

    public func setTab(_ tab: AppTab, shown: Bool) throws {
        var chosen = try tabs()
        chosen.removeAll { $0 == tab && $0.isOptional }
        if shown && !chosen.contains(tab) { chosen.append(tab) }
        try setSetting(Self.tabsKey, to: chosen.map(\.rawValue).joined(separator: ","))
    }

    private static let tabsKey = "tabs"
}
