import ImageIO
import PodcastKit
import SwiftUI
import UIKit

/// Square cover art: `size` points, or the width it is offered. Images come
/// from a shared cache, scaled down to the pixels shown: feeds send 3000px
/// covers, and the same cover appears on several screens at once.
struct Artwork: View {
    let url: URL?
    var size: CGFloat?
    @Environment(\.displayScale) private var scale
    @State private var image: UIImage?

    init(url: URL?, size: CGFloat? = nil) {
        self.url = url
        self.size = size
        _image = State(initialValue: url.flatMap { Self.shown.object(forKey: Self.key($0, size)) })
    }

    /// Covers already drawn, by URL and size. A second copy of one, such as a
    /// long-press menu's preview, starts with its image: one that loads in
    /// later rebuilds the open menu.
    private static let shown = {
        let shown = NSCache<NSString, UIImage>()
        shown.totalCostLimit = 32 << 20
        // `-artworkShownLimit N`: a cache full of a big library's covers, for UI tests.
        let arguments = ProcessInfo.processInfo.arguments
        if let flag = arguments.firstIndex(of: "-artworkShownLimit"), flag + 1 < arguments.count,
           let limit = Int(arguments[flag + 1]) {
            shown.countLimit = limit
        }
        return shown
    }()

    private static func key(_ url: URL, _ size: CGFloat?) -> NSString {
        "\(size ?? tileWidth) \(url.absoluteString)" as NSString
    }

    /// Unsized artwork fills grid tiles: three across, at most this wide.
    private static let tileWidth: CGFloat = 130
    /// Bigger images are refused before decoding. Read by the cache off the
    /// main actor.
    nonisolated private static let maxSide = 12_000
    private static let delayed = ProcessInfo.processInfo.arguments.contains("-artworkDelay")
    /// Bigger downloads are dropped as they arrive.
    nonisolated private static let maxBytes = 20 << 20

    var body: some View {
        Color.clear
            .aspectRatio(1, contentMode: .fit)
            .frame(width: size, height: size)
            .overlay {
                if let image {
                    Image(uiImage: image).resizable().scaledToFill()
                        .accessibilityIdentifier("artwork")
                } else {
                    Rectangle().fill(.quaternary).overlay(Image(systemName: "waveform").foregroundStyle(.secondary))
                }
            }
            .clipShape(RoundedRectangle(cornerRadius: (size ?? 96) / 8))
            .task(id: url) {
                guard let url else { return image = nil }
                let key = Self.key(url, size)
                if let shown = Self.shown.object(forKey: key) {
                    if image !== shown { image = shown }
                    return
                }
                image = nil
                // `-artworkDelay`: covers arrive as late as on a slow phone, for UI tests.
                if Self.delayed { do { try await Task.sleep(for: .seconds(4)) } catch { return } }
                let pixels = Int(((size ?? Self.tileWidth) * scale).rounded(.up))
                // A failed load is tried again while the artwork stays on screen.
                for wait in [0, 2, 10, 30] {
                    do { try await Task.sleep(nanoseconds: UInt64(wait) * 1_000_000_000) } catch { return }
                    let loaded = await Self.cache.image(url, pixels: pixels)
                    // A cancelled ask's load still finishes; its image is for an older url.
                    guard !Task.isCancelled else { return }
                    if let loaded {
                        Self.shown.setObject(loaded.image, forKey: key, cost: loaded.bytes)
                        return image = loaded.image
                    }
                }
            }
    }

    struct Loaded: @unchecked Sendable {
        let image: UIImage
        var bytes: Int { image.cgImage.map { $0.bytesPerRow * $0.height } ?? 0 }
    }

    /// Scaled covers on disk: Caches outlives relaunches and app updates.
    nonisolated private static let store = ArtworkStore(
        directory: URL.cachesDirectory.appending(path: "Artwork"), budget: 50 << 20)

    /// Decoded covers kept in memory, by bytes; on a miss, from disk, else the feed.
    static let cache = ArtworkCache<Loaded>(budget: 64 << 20, cost: { $0.bytes }) { key in
        await store.image(key.url, pixels: key.pixels,
                          decode: { await UIImage(data: $0)?.byPreparingForDisplay().map { Loaded(image: $0) } },
                          fetch: { await fetch(key) })
    }

    /// Scaled to `key.pixels`, with bytes to keep: JPEG, or PNG if it has transparency.
    nonisolated private static func fetch(_ key: ArtworkCache<Loaded>.Key) async -> (image: Loaded, data: Data?)? {
        guard let (bytes, response) = try? await URLSession.shared.bytes(from: key.url),
              (response as? HTTPURLResponse).map({ (200..<300).contains($0.statusCode) }) ?? true,
              response.expectedContentLength <= Artwork.maxBytes,
              let data = try? await CappedBytes.collect(bytes, limit: Artwork.maxBytes),
              let source = CGImageSourceCreateWithData(data as CFData, [kCGImageSourceShouldCache: false] as CFDictionary),
              let properties = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any],
              let width = (properties[kCGImagePropertyPixelWidth] as? NSNumber)?.intValue,
              let height = (properties[kCGImagePropertyPixelHeight] as? NSNumber)?.intValue,
              max(width, height) <= Artwork.maxSide,
              let thumbnail = CGImageSourceCreateThumbnailAtIndex(source, 0, [
                  kCGImageSourceCreateThumbnailFromImageAlways: true,
                  kCGImageSourceCreateThumbnailWithTransform: true,
                  kCGImageSourceShouldCacheImmediately: true,
                  kCGImageSourceThumbnailMaxPixelSize: key.pixels,
              ] as CFDictionary)
        else { return nil }
        let image = UIImage(cgImage: thumbnail)
        let opaque = [CGImageAlphaInfo.none, .noneSkipFirst, .noneSkipLast].contains(thumbnail.alphaInfo)
        return (Loaded(image: image), opaque ? image.jpegData(compressionQuality: 0.85) : image.pngData())
    }
}
