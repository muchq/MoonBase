import Foundation

public enum AppAppearance: String, CaseIterable, Sendable {
    case system, light, dark
}

/// What the library sits on.
public enum Background: String, CaseIterable, Sendable {
    case none, photo, fractal, landscape, space

    public var name: String {
        switch self {
        case .none: "None"
        case .photo: "Photo"
        case .fractal: "Fractals"
        case .landscape: "Landscape"
        case .space: "Deep Space"
        }
    }

    /// Generated on device, frame by frame.
    public var isAnimated: Bool {
        switch self {
        case .fractal, .landscape, .space: true
        case .none, .photo: false
        }
    }

    /// An animation holds a still frame unless it is seen, Low Power Mode is
    /// off, and Reduce Motion is off.
    public static func isStill(seen: Bool, lowPower: Bool, reduceMotion: Bool) -> Bool {
        !seen || lowPower || reduceMotion
    }

    /// The library is seen when the app is in front, the library is the top
    /// screen, and no sheet covers it.
    public static func isSeen(active: Bool, onScreen: Bool, sheets: Int) -> Bool {
        active && onScreen && sheets == 0
    }
}

/// These raw values are stored in podcast.random_pastel. Version 0.1.46
/// wrote 0 for every plain show and 1 for an explicit opt-in.
public enum PodcastPastelPreference: Int64, Sendable {
    case followDefault = 0
    case always = 1
    case never = 2

    public func isEnabled(defaultOn: Bool) -> Bool {
        switch self {
        case .followDefault: defaultOn
        case .always: true
        case .never: false
        }
    }
}

/// Only the preference persists. Avoid repeating a show's last palette in this session.
public struct PodcastPastels {
    private var previous: [Int64: Int] = [:]

    public init() {}

    public mutating func draw(for podcastID: Int64) -> Int {
        let last = previous[podcastID] ?? 0
        let next = (1...8).filter { $0 != last }.randomElement() ?? 1
        previous[podcastID] = next
        return next
    }
}

extension Library {
    public func appearance() throws -> AppAppearance {
        try setting("appearance").flatMap(AppAppearance.init(rawValue:)) ?? .system
    }

    public func setAppearance(_ appearance: AppAppearance) throws {
        try setSetting("appearance", to: appearance.rawValue)
    }

    private static let backgroundKey = "background"

    public func background() throws -> Background {
        try setting(Self.backgroundKey).flatMap(Background.init(rawValue:)) ?? .none
    }

    public func setBackground(_ background: Background) throws {
        try setSetting(Self.backgroundKey, to: background == .none ? nil : background.rawValue)
    }
}

/// The app's own copy of the photo chosen as the background, so it outlives
/// the original in the photo library.
public struct BackgroundPhoto: Sendable {
    public let file: URL

    public init(directory: URL) {
        file = directory.appending(path: "background-photo")
    }

    public var exists: Bool { FileManager.default.fileExists(atPath: file.path) }

    public func load() -> Data? { try? Data(contentsOf: file) }

    public func save(_ data: Data) throws {
        try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try data.write(to: file, options: .atomic)
    }
}
