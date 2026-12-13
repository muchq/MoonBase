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

    /// Unsized artwork fills grid tiles, which are at most this wide.
    private static let tileWidth: CGFloat = 200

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
                image = await Self.cache.image(url, pixels: Int(((size ?? Self.tileWidth) * scale).rounded(.up)))?.image
            }
    }

    struct Loaded: @unchecked Sendable {
        let image: UIImage
    }

    static let cache = ArtworkCache<Loaded> { key in
        guard let (data, response) = try? await URLSession.shared.data(from: key.url),
              (response as? HTTPURLResponse).map({ (200..<300).contains($0.statusCode) }) ?? true,
              let source = CGImageSourceCreateWithData(data as CFData, [kCGImageSourceShouldCache: false] as CFDictionary),
              let thumbnail = CGImageSourceCreateThumbnailAtIndex(source, 0, [
                  kCGImageSourceCreateThumbnailFromImageAlways: true,
                  kCGImageSourceCreateThumbnailWithTransform: true,
                  kCGImageSourceShouldCacheImmediately: true,
                  kCGImageSourceThumbnailMaxPixelSize: key.pixels,
              ] as CFDictionary)
        else { return nil }
        return Loaded(image: UIImage(cgImage: thumbnail))
    }
}
