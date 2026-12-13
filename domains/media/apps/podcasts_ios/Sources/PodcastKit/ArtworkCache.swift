import Foundation

/// Loads each artwork once per pixel size and keeps it, up to a byte budget;
/// past it, the least recently shown go. A load runs to the end even when the
/// view that asked goes away, so a list that re-renders or scrolls mid-load
/// still gets its image on the next ask. Failures aren't kept: the next ask
/// tries again.
public actor ArtworkCache<Image: Sendable> {
    public struct Key: Hashable, Sendable {
        public let url: URL
        public let pixels: Int
    }

    private let budget: Int
    private let cost: @Sendable (Image) -> Int
    private let load: @Sendable (Key) async -> Image?
    private var loaded: [Key: (image: Image, cost: Int, used: Int)] = [:]
    private var loading: [Key: Task<Image?, Never>] = [:]
    private var total = 0
    private var clock = 0

    public init(budget: Int = .max, cost: @escaping @Sendable (Image) -> Int = { _ in 0 },
                load: @escaping @Sendable (Key) async -> Image?) {
        self.budget = budget
        self.cost = cost
        self.load = load
    }

    public func image(_ url: URL, pixels: Int) async -> Image? {
        let key = Key(url: url, pixels: pixels)
        clock += 1
        if let hit = loaded[key] {
            loaded[key]?.used = clock
            return hit.image
        }
        let task = loading[key] ?? Task { [load] in await load(key) }
        loading[key] = task
        let image = await task.value
        if loading[key] == task { loading[key] = nil }
        if let image, loaded[key] == nil { keep(image, for: key) }
        return image
    }

    private func keep(_ image: Image, for key: Key) {
        let size = cost(image)
        guard size <= budget else { return }
        loaded[key] = (image, size, clock)
        total += size
        while total > budget, let (oldest, entry) = loaded.min(by: { $0.value.used < $1.value.used }) {
            loaded[oldest] = nil
            total -= entry.cost
        }
    }
}
