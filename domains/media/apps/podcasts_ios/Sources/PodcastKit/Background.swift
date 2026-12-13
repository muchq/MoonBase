import Foundation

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

    /// An animation holds a still frame unless the app is in front, Low Power
    /// Mode is off, and Reduce Motion is off.
    public static func isStill(active: Bool, lowPower: Bool, reduceMotion: Bool) -> Bool {
        !active || lowPower || reduceMotion
    }
}

extension Library {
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

    public func remove() { try? FileManager.default.removeItem(at: file) }
}
