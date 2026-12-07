import MediaPlayer
import PodcastKit

/// Lock screen, Control Center and headphone controls.
@MainActor
final class NowPlaying {
    static let skipForward: TimeInterval = 30
    static let skipBack: TimeInterval = 15

    private weak var model: AppModel?

    init(model: AppModel) {
        self.model = model
        let center = MPRemoteCommandCenter.shared()
        handle(center.playCommand) { model, _ in
            guard model.player.current != nil else { return .noActionableNowPlayingItem }
            if !model.player.isPlaying { model.togglePlayPause() }
            return .success
        }
        handle(center.pauseCommand) { model, _ in
            model.pause()
            return .success
        }
        handle(center.togglePlayPauseCommand) { model, _ in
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
            model.seek(to: event.positionTime)
            return .success
        }
        center.nextTrackCommand.isEnabled = false
        center.previousTrackCommand.isEnabled = false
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

    func update() {
        guard let model, let episode = model.player.current else {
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
        if let podcast = model.podcast(id: episode.podcastID) {
            info[MPMediaItemPropertyArtist] = podcast.title
            info[MPMediaItemPropertyAlbumTitle] = podcast.title
        }
        if let duration = model.player.duration {
            info[MPMediaItemPropertyPlaybackDuration] = duration
        }
        MPNowPlayingInfoCenter.default().nowPlayingInfo = info
    }
}
