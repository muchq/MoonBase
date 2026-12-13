import Foundation

/// The lock screen's cover for whatever is playing. Each cover loads once;
/// one that arrives after the episode changed is dropped, and a failed load
/// is tried again on the next `show`.
@MainActor
public final class NowPlayingCover<Image> {
    public private(set) var image: Image?
    private var url: URL?
    private var loading: Task<Void, Never>?
    private let load: @MainActor (URL) async -> Image?

    public init(load: @escaping @MainActor (URL) async -> Image?) {
        self.load = load
    }

    /// `loaded` runs when the cover for `url` arrives.
    public func show(_ url: URL?, loaded: @escaping @MainActor () -> Void) {
        if url == self.url, image != nil || loading != nil { return }
        loading?.cancel()
        loading = nil
        self.url = url
        image = nil
        guard let url else { return }
        loading = Task { [weak self, load] in
            let image = await load(url)
            guard let self, self.url == url, !Task.isCancelled else { return }
            self.loading = nil
            self.image = image
            if image != nil { loaded() }
        }
    }

    /// Waits for the load in flight, if any.
    func settled() async {
        while let task = loading {
            await task.value
            if loading == task { break }
        }
    }
}
