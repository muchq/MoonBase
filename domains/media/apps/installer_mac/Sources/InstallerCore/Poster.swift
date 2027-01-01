import Foundation

/// A plug-in's About, or MuchQ Studio's, as its docs/poster.jpg and docs/poster.json have it.
public struct Poster: Decodable, Equatable, Sendable {
    public let line: String
    /// What the plug-in is and does.
    public let about: String
    public let ink: Colour
    public let quiet: Colour
    public let accent: Colour
    public let onAccent: Colour

    /// For a plug-in newer than this app.
    public static let plain = Poster(
        line: "", about: "", ink: .init(0xF1EEFF), quiet: .init(0xD5D0EE), accent: .init(0x8F7BFF), onAccent: .init(0x120B2C))

    public struct Colour: Decodable, Equatable, Sendable {
        public let red, green, blue: Double

        init(_ rgb: UInt32) {
            red = Double(rgb >> 16 & 0xFF) / 255
            green = Double(rgb >> 8 & 0xFF) / 255
            blue = Double(rgb & 0xFF) / 255
        }

        public init(from decoder: Decoder) throws {
            let container = try decoder.singleValueContainer()
            let text = try container.decode(String.self)
            guard text.wholeMatch(of: /#[0-9A-Fa-f]{6}/) != nil, let rgb = UInt32(text.dropFirst(), radix: 16) else {
                throw DecodingError.dataCorruptedError(in: container, debugDescription: "\(text) isn't a colour")
            }
            self.init(rgb)
        }
    }

    /// Whether the words are light, so the picture is dark.
    public var isDark: Bool { ink.green > 0.5 }

    /// Those that build-app put in a folder, by what `Release.folder` gives.
    public static func all(in folder: URL) -> [String: (poster: Poster, picture: Data)] {
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
        return files.filter { $0.pathExtension == "json" }.reduce(into: [:]) { all, file in
            guard let facts = try? Data(contentsOf: file),
                let poster = try? JSONDecoder().decode(Poster.self, from: facts),
                let picture = try? Data(contentsOf: file.deletingPathExtension().appendingPathExtension("jpg"))
            else { return }
            all[file.deletingPathExtension().lastPathComponent] = (poster, picture)
        }
    }
}
