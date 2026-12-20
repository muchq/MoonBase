import MediaPlayer
import PodcastKit
import UIKit

/// Lock screen, Control Center and headphone controls.
@MainActor
final class NowPlaying {
    static let skipForward: TimeInterval = 30
    static let skipBack: TimeInterval = 15

    private weak var model: AppModel?
    private let cover = NowPlayingCover<MPMediaItemArtwork> { url in
        await Artwork.cache.image(url, pixels: NowPlaying.coverPixels).map { NowPlaying.artwork($0.image) }
    }
    /// Big enough for the lock screen's full-width art.
    private static let coverPixels = 1024

    init(model: AppModel) {
        self.model = model
        let center = MPRemoteCommandCenter.shared()
        handle(center.playCommand) { model, _ in
            if model.queuedSound.current != nil { model.queuedSound.resume(); return .success }
            if model.music.current != nil {
                if !model.music.playing { model.music.resume() }
                return .success
            }
            guard model.player.current != nil else { return .noActionableNowPlayingItem }
            if !model.player.isPlaying { model.togglePlayPause() }
            return .success
        }
        handle(center.pauseCommand) { model, _ in
            if model.queuedSound.current != nil { model.queuedSound.pause(); return .success }
            if model.music.current != nil { model.music.pause() } else { model.pause() }
            return .success
        }
        handle(center.togglePlayPauseCommand) { model, _ in
            if model.queuedSound.current != nil {
                if model.queuedSound.isPlaying { model.queuedSound.pause() } else { model.queuedSound.resume() }
                return .success
            }
            if model.music.current != nil {
                if model.music.playing { model.music.pause() } else { model.music.resume() }
                return .success
            }
            guard model.player.current != nil else { return .noActionableNowPlayingItem }
            model.togglePlayPause()
            return .success
        }
        center.skipForwardCommand.preferredIntervals = [NSNumber(value: Self.skipForward)]
        handle(center.skipForwardCommand) { model, _ in
            model.skip(by: Self.skipForward)
            return .success
        }
        center.skipBackwardCommand.preferredIntervals = [NSNumber(value: Self.skipBack)]
        handle(center.skipBackwardCommand) { model, _ in
            model.skip(by: -Self.skipBack)
            return .success
        }
        handle(center.changePlaybackPositionCommand) { model, event in
            guard let event = event as? MPChangePlaybackPositionCommandEvent else { return .commandFailed }
            if model.music.current != nil { model.music.seek(event.positionTime) }
            else { model.seek(to: event.positionTime) }
            return .success
        }
        handle(center.nextTrackCommand) { model, _ in
            if model.queuedSound.current != nil { model.queuedSound.next() } else { model.music.next() }
            return .success
        }
        handle(center.previousTrackCommand) { model, _ in
            model.music.previous()
            return .success
        }
    }

    /// MediaPlayer calls handlers on the main thread.
    private func handle(
        _ command: MPRemoteCommand,
        _ action: @escaping @MainActor (AppModel, MPRemoteCommandEvent) -> MPRemoteCommandHandlerStatus
    ) {
        command.addTarget { [weak self] event in
            MainActor.assumeIsolated {
                guard let model = self?.model else { return .commandFailed }
                return action(model, event)
            }
        }
    }

    /// MediaPlayer asks for the image off the main thread, so the handler
    /// must not inherit main-actor isolation.
    nonisolated private static func artwork(_ image: UIImage) -> MPMediaItemArtwork {
        MPMediaItemArtwork(boundsSize: image.size) { _ in image }
    }

    func update() {
        guard let model else { return }
        let music = model.music
        let center = MPRemoteCommandCenter.shared()
        let sound = model.queuedSound
        center.changePlaybackPositionCommand.isEnabled = sound.current == nil
        center.nextTrackCommand.isEnabled = music.current != nil || sound.current != nil
        center.previousTrackCommand.isEnabled = music.current != nil
        center.skipForwardCommand.isEnabled = music.current == nil && sound.current == nil
        center.skipBackwardCommand.isEnabled = music.current == nil && sound.current == nil
        if let item = sound.current {
            MPNowPlayingInfoCenter.default().nowPlayingInfo = [
                MPMediaItemPropertyTitle: item.title,
                MPMediaItemPropertyPlaybackDuration: item.duration,
                MPNowPlayingInfoPropertyElapsedPlaybackTime: item.duration - sound.remaining,
                MPNowPlayingInfoPropertyPlaybackRate: sound.isPlaying ? 1.0 : 0.0,
            ]
            return
        }
        if let song = music.current {
            var info: [String: Any] = [
                MPMediaItemPropertyTitle: song.title,
                MPMediaItemPropertyArtist: song.artist,
                MPMediaItemPropertyAlbumTitle: song.album,
                MPMediaItemPropertyPlaybackDuration: song.duration,
                MPNowPlayingInfoPropertyElapsedPlaybackTime: music.position,
                MPNowPlayingInfoPropertyPlaybackRate: music.playing ? 1.0 : 0.0,
                MPNowPlayingInfoPropertyMediaType: MPNowPlayingInfoMediaType.audio.rawValue,
            ]
            if let image = music.artwork { info[MPMediaItemPropertyArtwork] = Self.artwork(image) }
            MPNowPlayingInfoCenter.default().nowPlayingInfo = info
            return
        }
        guard let episode = model.player.current else {
            MPNowPlayingInfoCenter.default().nowPlayingInfo = nil
            return
        }
        var info: [String: Any] = [
            MPMediaItemPropertyTitle: episode.title,
            MPNowPlayingInfoPropertyElapsedPlaybackTime: model.player.position,
            MPNowPlayingInfoPropertyPlaybackRate: model.player.isPlaying ? Double(model.player.speed) : 0.0,
            MPNowPlayingInfoPropertyDefaultPlaybackRate: Double(model.player.speed),
            MPNowPlayingInfoPropertyMediaType: MPNowPlayingInfoMediaType.audio.rawValue,
        ]
        let podcast = model.podcast(id: episode.podcastID)
        if let podcast {
            info[MPMediaItemPropertyArtist] = podcast.title
            info[MPMediaItemPropertyAlbumTitle] = podcast.title
        }
        cover.show(episode.artworkURL ?? podcast?.artworkURL) { [weak self] in self?.update() }
        if let artwork = cover.image {
            info[MPMediaItemPropertyArtwork] = artwork
        }
        if let duration = model.player.duration {
            info[MPMediaItemPropertyPlaybackDuration] = duration
        }
        MPNowPlayingInfoCenter.default().nowPlayingInfo = info
    }
}
