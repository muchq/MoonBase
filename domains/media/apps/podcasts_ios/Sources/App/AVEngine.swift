import AVFoundation
import PodcastKit

/// `AudioEngine` over `AVPlayer`. Streams remote URLs and plays local files alike.
final class AVEngine: AudioEngine {
    var onTick: (() -> Void)?
    var onFinish: (() -> Void)?
    /// A call, Siri or an alarm took the audio, or gave it back.
    var onInterruption: ((Interruption) -> Void)?

    enum Interruption {
        case began
        case ended(shouldResume: Bool)
    }

    private let player = AVPlayer()
    private var timeObserver: Any?
    private var endObserver: NSObjectProtocol?
    private var interruptionObserver: NSObjectProtocol?
    /// Seeks land asynchronously; until one does, report its target so a save
    /// in the meantime doesn't overwrite the resume point with zero.
    private var pendingSeek: TimeInterval?

    init() {
        timeObserver = player.addPeriodicTimeObserver(
            forInterval: CMTime(seconds: 5, preferredTimescale: 1), queue: .main
        ) { [weak self] _ in
            self?.onTick?()
        }
        interruptionObserver = NotificationCenter.default.addObserver(
            forName: AVAudioSession.interruptionNotification, object: AVAudioSession.sharedInstance(), queue: .main
        ) { [weak self] note in
            guard let info = note.userInfo,
                  let type = (info[AVAudioSessionInterruptionTypeKey] as? UInt).flatMap(AVAudioSession.InterruptionType.init)
            else { return }
            switch type {
            case .began:
                self?.onInterruption?(.began)
            case .ended:
                let options = AVAudioSession.InterruptionOptions(rawValue: info[AVAudioSessionInterruptionOptionKey] as? UInt ?? 0)
                self?.onInterruption?(.ended(shouldResume: options.contains(.shouldResume)))
            @unknown default:
                break
            }
        }
    }

    deinit {
        if let timeObserver { player.removeTimeObserver(timeObserver) }
        if let endObserver { NotificationCenter.default.removeObserver(endObserver) }
        if let interruptionObserver { NotificationCenter.default.removeObserver(interruptionObserver) }
    }

    /// Loads paused, so a switch mid-play isn't heard from 0 before its seek.
    func load(_ url: URL, at position: TimeInterval) {
        player.pause()
        let item = AVPlayerItem(url: url)
        // Rides out a weak signal; the system default buffers far less.
        item.preferredForwardBufferDuration = 120
        if let endObserver { NotificationCenter.default.removeObserver(endObserver) }
        endObserver = NotificationCenter.default.addObserver(
            forName: AVPlayerItem.didPlayToEndTimeNotification, object: item, queue: .main
        ) { [weak self] _ in
            self?.onFinish?()
        }
        player.replaceCurrentItem(with: item)
        pendingSeek = nil
        if position > 0 { seek(to: position) }
    }

    func play(rate: Float) {
        player.defaultRate = rate
        player.play()
    }

    func pause() {
        player.pause()
    }

    func seek(to position: TimeInterval) {
        pendingSeek = position
        player.seek(to: CMTime(seconds: position, preferredTimescale: 600)) { [weak self] finished in
            guard finished else { return }
            DispatchQueue.main.async {
                if self?.pendingSeek == position { self?.pendingSeek = nil }
            }
        }
    }

    var currentTime: TimeInterval {
        if let pendingSeek { return pendingSeek }
        let seconds = player.currentTime().seconds
        return seconds.isFinite ? seconds : 0
    }

    var duration: TimeInterval? {
        guard let seconds = player.currentItem?.duration.seconds, seconds.isFinite, seconds > 0 else { return nil }
        return seconds
    }
}

enum AudioSession {
    static func activate(music: Bool = false) throws {
        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playback, mode: music ? .default : .spokenAudio, policy: .longFormAudio)
        try session.setActive(true)
    }
}
