import SwiftUI
#if os(iOS)
import UIKit
#endif

struct GameFeedback: Sendable {
    static let hapticsKey = "wordChains.hapticsEnabled"
    static let reduceMotionKey = "wordChains.reduceMotion"
    static let soundEffectsKey = "wordChains.soundEffectsEnabled"

    let soundEffectsEnabled: Bool
    let hapticsEnabled: Bool
    let reduceMotion: Bool

    init(
        hapticsEnabled: Bool = true,
        prefersReducedMotion: Bool = false,
        systemReduceMotion: Bool = false,
        soundEffectsEnabled: Bool = true
    ) {
        self.soundEffectsEnabled = soundEffectsEnabled
        self.hapticsEnabled = hapticsEnabled
        self.reduceMotion = prefersReducedMotion || systemReduceMotion
    }

    func performHaptic(_ emit: () -> Void) {
        if hapticsEnabled { emit() }
    }

    func performSound(_ emit: () -> Void) {
        if soundEffectsEnabled { emit() }
    }

    func stopSoundIfDisabled(_ stop: () -> Void) {
        if !soundEffectsEnabled { stop() }
    }

    @MainActor
    func play(_ sounds: [GameSound]) {
        #if os(iOS)
        guard let haptic = GameHaptic.cue(for: sounds) else { return }
        performSound { GameSoundPlayer.shared.play(sounds) }
        playHaptic(haptic)
        #endif
    }

    @MainActor
    func playHaptic(_ haptic: GameHaptic) {
        #if os(iOS)
        performHaptic {
            switch haptic {
            case .step, .countdown:
                UIImpactFeedbackGenerator(style: .light).impactOccurred()
            case .undo:
                UISelectionFeedbackGenerator().selectionChanged()
            case .refusal:
                UINotificationFeedbackGenerator().notificationOccurred(.error)
            case .success:
                UINotificationFeedbackGenerator().notificationOccurred(.success)
            case .timeout:
                UINotificationFeedbackGenerator().notificationOccurred(.warning)
            case .raceFinished:
                UIImpactFeedbackGenerator(style: .soft).impactOccurred()
            }
        }
        #endif
    }
}

enum GameHaptic: Equatable {
    case step, undo, refusal, success, timeout, raceFinished, countdown

    static func cue(for sounds: [GameSound]) -> Self? {
        // A final rung and a race result can arrive together. Play one success cue.
        if sounds.contains(where: { if case .target = $0 { true } else { false } }) {
            return .success
        }
        switch sounds.last {
        case .step: return .step
        case .takeback: return .undo
        case .refusal: return .refusal
        case .target, .win, .sharedWin: return .success
        case .timeout: return .timeout
        case .raceFinished: return .raceFinished
        case nil: return nil
        }
    }
}

struct GameFeedbackSettings: DynamicProperty {
    @AppStorage var soundEffectsEnabled: Bool
    @AppStorage var hapticsEnabled: Bool
    @AppStorage var prefersReducedMotion: Bool

    init(store: UserDefaults? = nil) {
        _soundEffectsEnabled = AppStorage(wrappedValue: true, GameFeedback.soundEffectsKey, store: store)
        _hapticsEnabled = AppStorage(wrappedValue: true, GameFeedback.hapticsKey, store: store)
        _prefersReducedMotion = AppStorage(wrappedValue: false, GameFeedback.reduceMotionKey, store: store)
    }

    func feedback(systemReduceMotion: Bool) -> GameFeedback {
        GameFeedback(
            hapticsEnabled: hapticsEnabled,
            prefersReducedMotion: prefersReducedMotion,
            systemReduceMotion: systemReduceMotion,
            soundEffectsEnabled: soundEffectsEnabled
        )
    }
}

private struct GameFeedbackKey: EnvironmentKey {
    static let defaultValue = GameFeedback()
}

extension EnvironmentValues {
    var gameFeedback: GameFeedback {
        get { self[GameFeedbackKey.self] }
        set { self[GameFeedbackKey.self] = newValue }
    }
}
