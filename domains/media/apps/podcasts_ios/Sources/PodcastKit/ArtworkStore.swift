import Foundation

/// Scaled covers on disk, so a relaunch or an app update shows them without
/// the network. Keyed like `ArtworkCache`, by url and pixel size. A cover is
/// fetched again after `maxAge`, since a feed can swap the art behind a URL;
/// past `budget` bytes, the oldest stored go. Any thread may call in: each
/// cover is one file written atomically, so a lost race costs a reload.
public final class ArtworkStore: Sendable {
    private let directory: URL
    private let budget: Int
    private let maxAge: TimeInterval
    private let now: @Sendable () -> Date

    public init(directory: URL, budget: Int, maxAge: TimeInterval = 30 * 86_400,
                now: @escaping @Sendable () -> Date = { Date() }) {
        self.directory = directory
        self.budget = budget
        self.maxAge = maxAge
        self.now = now
    }

    /// From disk if it decodes, else `fetch`, whose bytes are kept. Only web
    /// covers are kept: a data: URL costs nothing to load.
    public func image<Image>(_ url: URL, pixels: Int, decode: (Data) async -> Image?,
                             fetch: () async -> (image: Image, data: Data?)?) async -> Image? {
        let web = url.scheme == "https" || url.scheme == "http"
        if let data = data(url, pixels: pixels), let image = await decode(data) {
            return image
        }
        guard let fetched = await fetch() else { return nil }
        if web, let data = fetched.data { store(data, url, pixels: pixels) }
        return fetched.image
    }

    public func data(_ url: URL, pixels: Int) -> Data? {
        let file = file(url, pixels: pixels)
        guard let stored = try? file.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate,
              now().timeIntervalSince(stored) <= maxAge
        else { return nil }
        return try? Data(contentsOf: file)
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
