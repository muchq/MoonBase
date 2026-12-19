import AVFoundation
import MediaPlayer
import PodcastKit
import UIKit

protocol MusicSource: Sendable {
    func read() async throws -> MusicCatalog
    func cover(_ id: UInt64, pixels: Int) async -> UIImage?
}

/// MediaPlayer objects stay on this actor. Only value snapshots reach the UI.
actor DeviceMusic: MusicSource {
    private var items: [UInt64: MPMediaItem] = [:]
    private let images = NSCache<NSString, UIImage>()

    func read() async throws -> MusicCatalog {
        guard let library = MPMediaQuery.songs().items else { throw CocoaError(.fileReadUnknown) }
        var songs: [Song] = []
        var accessible: [UInt64: MPMediaItem] = [:]
        for item in library {
            try Task.checkCancellation()
            guard let url = item.assetURL, !item.hasProtectedAsset else { continue }
            accessible[item.persistentID] = item
            songs.append(Song(id: item.persistentID, url: url, title: item.title ?? "Untitled",
                              artist: item.artist ?? "Unknown Artist", album: item.albumTitle ?? "Unknown Album",
                              albumID: item.albumPersistentID, disc: item.discNumber, track: item.albumTrackNumber,
                              duration: item.playbackDuration))
        }
        var lists: [(UInt64, String, [UInt64])] = []
        for case let list as MPMediaPlaylist in MPMediaQuery.playlists().collections ?? [] {
            try Task.checkCancellation()
            lists.append((list.persistentID, list.name ?? "Playlist", list.items.map(\.persistentID)))
        }
        items = accessible
        images.countLimit = 160
        images.totalCostLimit = 32 * 1024 * 1024
        images.removeAllObjects()
        return MusicCatalog(songs: songs, playlists: lists)
    }

    func cover(_ id: UInt64, pixels: Int) -> UIImage? {
        guard !Task.isCancelled, let item = items[id] else { return nil }
        let album = item.albumPersistentID
        let key = "\(album == 0 ? id : album)-\(pixels)" as NSString
        if let cached = images.object(forKey: key) { return cached }
        let size = CGSize(width: pixels, height: pixels)
        guard let image = item.artwork?.image(at: size) else { return nil }
        images.setObject(image, forKey: key, cost: pixels * pixels * 4)
        return image
    }
}

/// Simulator only. Short generated chords exercise AVPlayer without a device library.
struct DemoMusic: MusicSource {
    func read() async throws -> MusicCatalog {
        let url = URL.temporaryDirectory.appending(path: "music-demo.caf")
        if !FileManager.default.fileExists(atPath: url.path) {
            let format = AVAudioFormat(standardFormatWithSampleRate: 22050, channels: 1)!
            let file = try AVAudioFile(forWriting: url, settings: format.settings)
            let audio = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 22050)!
            audio.frameLength = audio.frameCapacity
            let samples = audio.floatChannelData![0]
            for second in 0..<60 {
                let pitch = [220.0, 277.18, 329.63, 440.0][second % 4]
                for i in 0..<22050 {
                    let t = Double(i) / 22050
                    samples[i] = Float(0.06 * sin(.pi * t) * sin(2 * .pi * pitch * t))
                }
                try file.write(from: audio)
            }
        }
        let titles = ["Afterglow", "Golden Hour", "Night Ferry", "First Light", "Glass Lake", "Blue Hour"]
        let tracks = titles.enumerated().map { i, title in
            Song(id: UInt64(i + 1), url: url, title: title, artist: i < 3 ? "June Vale" : "West Harbor",
                 album: i < 3 ? "Slow Orbit" : "Daybreak", albumID: i < 3 ? 1 : 2,
                 disc: 1, track: i % 3 + 1, duration: 60)
        }
        return MusicCatalog(songs: tracks, playlists: [(1, "Evening Walk", [2, 6, 1])])
    }

    func cover(_ id: UInt64, pixels: Int) async -> UIImage? {
        let side = CGFloat(pixels)
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        return UIGraphicsImageRenderer(size: CGSize(width: side, height: side), format: format).image { renderer in
            let c = renderer.cgContext
            c.scaleBy(x: side, y: side)
            c.setFillColor((id <= 3 ? UIColor.systemIndigo : .systemTeal).cgColor)
            c.fill(CGRect(x: 0, y: 0, width: 1, height: 1))
            c.setFillColor(UIColor.systemYellow.cgColor)
            c.fillEllipse(in: CGRect(x: 0.25, y: 0.16, width: 0.5, height: 0.5))
            for i in 0..<6 {
                c.setFillColor(UIColor.black.withAlphaComponent(0.22).cgColor)
                c.fillEllipse(in: CGRect(x: CGFloat(i % 2) - 1.2, y: 0.48 + CGFloat(i) * 0.07, width: 2.4, height: 1))
            }
        }
    }
}
