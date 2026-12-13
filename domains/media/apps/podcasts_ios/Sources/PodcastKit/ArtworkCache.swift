import Foundation

/// Loads each artwork once per pixel size and keeps it. A load runs to the
/// end even when the view that asked goes away, so a list that re-renders or
/// scrolls mid-load still gets its image on the next ask. Failures aren't
/// kept: the next ask tries again.
public actor ArtworkCache<Image: Sendable> {
    public struct Key: Hashable, Sendable {
        public let url: URL
        public let pixels: Int
    }

    private let load: @Sendable (Key) async -> Image?
    private var loaded: [Key: Image] = [:]
    private var loading: [Key: Task<Image?, Never>] = [:]

    public init(load: @escaping @Sendable (Key) async -> Image?) {
        self.load = load
    }

    public func image(_ url: URL, pixels: Int) async -> Image? {
        let key = Key(url: url, pixels: pixels)
        if let image = loaded[key] { return image }
        let task = loading[key] ?? Task { [load] in await load(key) }
        loading[key] = task
        let image = await task.value
        loading[key] = nil
        if let image { loaded[key] = image }
        return image
    }
}
