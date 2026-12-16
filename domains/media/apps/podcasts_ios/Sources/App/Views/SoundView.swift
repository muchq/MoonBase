import PodcastKit
import SwiftUI

/// The sound machine's tab: a level for each color of noise, and play.
struct SoundView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let sound = model.sound
        List {
            Section {
                ForEach(NoiseColor.allCases) { color in
                    VStack(alignment: .leading, spacing: 4) {
                        LabeledContent(color.name, value: Self.sounds[color] ?? "")
                        Slider(value: Binding(get: { sound.mix.level(color) }, set: { sound.mix.set(color, to: $0) }),
                               in: SoundMix.levels) { editing in if !editing { model.keepSoundMix() } }
                            .accessibilityLabel(color.name)
                            .accessibilityIdentifier("sound-level-\(color.rawValue)")
                    }
                }
            } footer: {
                Text("Plays under an episode, so you can hear both.")
            }
            .rowsOverBackground()
            Section {
                SoundTimerMenu()
                Button {
                    sound.isPlaying ? sound.stop() : sound.play()
                } label: {
                    Label(sound.isPlaying ? "Stop" : "Play", systemImage: sound.isPlaying ? "stop.fill" : "play.fill")
                        .font(.title2.weight(.semibold))
                        .frame(maxWidth: .infinity)
                }
                .disabled(!sound.isPlaying && sound.mix.isSilent)
                .accessibilityIdentifier("sound-play")
            }
            .rowsOverBackground()
        }
        .tabBackground()
        .navigationTitle("Sound")
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }

    private static let sounds: [NoiseColor: String] = [.white: "Hiss", .pink: "Rain", .brown: "Surf"]
}

/// Stops the sound after a while, fading over the last minute. Stop ends it too.
private struct SoundTimerMenu: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let sound = model.sound
        Menu {
            ForEach(SoundTimer.minutes, id: \.self) { minutes in
                Button("\(minutes) Minutes") { sound.setTimer(minutes: minutes) }
            }
            if sound.timer != nil {
                Button("Off", role: .destructive) { sound.setTimer(minutes: nil) }
            }
        } label: {
            TimelineView(.periodic(from: .now, by: 1)) { context in
                LabeledContent("Timer", value: sound.timer.map { Clock.format($0.remaining(at: context.date)) } ?? "Off")
            }
        }
        .tint(.primary)
        .accessibilityIdentifier("sound-timer")
    }
}
