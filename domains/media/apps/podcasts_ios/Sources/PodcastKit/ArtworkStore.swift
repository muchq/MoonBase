import Foundation

/// Scaled covers on disk, so a relaunch or an app update shows them without
/// the network. Keyed like `ArtworkCache`, by url and pixel size; past
/// `budget` bytes, the least recently read go. Safe to call from any thread:
/// a lost race costs a reload, never a wrong cover.
public final class ArtworkStore: Sendable {
    private let directory: URL
    private let budget: Int
    private let now: @Sendable () -> Date

    public init(directory: URL, budget: Int, now: @escaping @Sendable () -> Date = { Date() }) {
        self.directory = directory
        self.budget = budget
        self.now = now
    }

    public func data(_ url: URL, pixels: Int) -> Data? {
        let file = file(url, pixels: pixels)
        guard let data = try? Data(contentsOf: file) else { return nil }
        try? FileManager.default.setAttributes([.modificationDate: now()], ofItemAtPath: file.path)
        return data
    }

    public func store(_ data: Data, _ url: URL, pixels: Int) {
        let files = FileManager.default
        try? files.createDirectory(at: directory, withIntermediateDirectories: true)
        let file = file(url, pixels: pixels)
        guard (try? data.write(to: file, options: .atomic)) != nil else { return }
        try? files.setAttributes([.modificationDate: now()], ofItemAtPath: file.path)
        prune()
    }

    /// Newest first, keeping what fits.
    private func prune() {
        let keys: [URLResourceKey] = [.contentModificationDateKey, .fileSizeKey]
        guard let entries = try? FileManager.default.contentsOfDirectory(at: directory, includingPropertiesForKeys: keys)
        else { return }
        let dated = entries.compactMap { file -> (URL, Date, Int)? in
            guard let values = try? file.resourceValues(forKeys: Set(keys)) else { return nil }
            return (file, values.contentModificationDate ?? .distantPast, values.fileSize ?? 0)
        }
        var kept = 0
        for (file, _, size) in dated.sorted(by: { $0.1 > $1.1 }) {
            kept += size
            if kept > budget { try? FileManager.default.removeItem(at: file) }
        }
    }

    /// A hash, since a URL can outrun a file name's 255 bytes.
    private func file(_ url: URL, pixels: Int) -> URL {
        var hash: UInt64 = 0xcbf2_9ce4_8422_2325
        for byte in "\(pixels) \(url.absoluteString)".utf8 {
            hash = (hash ^ UInt64(byte)) &* 0x100_0000_01b3
        }
        return directory.appending(path: String(hash, radix: 16))
    }
}
