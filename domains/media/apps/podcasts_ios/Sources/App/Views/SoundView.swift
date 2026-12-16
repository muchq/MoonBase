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
            Section {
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
        }
        .navigationTitle("Sound")
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }

    private static let sounds: [NoiseColor: String] = [.white: "Hiss", .pink: "Rain", .brown: "Surf"]
}
