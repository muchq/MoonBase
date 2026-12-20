import PodcastKit
import SwiftUI

/// The sound machine's tab: a level for each color of noise, and play.
struct SoundView: View {
    @Environment(AppModel.self) private var model

    @State private var minutes = 15

    var body: some View {
        let sound = model.sound
        List {
            Section {
                ForEach(NoiseColor.allCases) { color in
                    VStack(alignment: .leading, spacing: 4) {
                        let level = sound.mix.level(color)
                        LabeledContent {
                            Text(level, format: .percent.precision(.fractionLength(0)))
                                .monospacedDigit()
                        } label: {
                            Text(color.name).fontWeight(.medium)
                            Text(Self.sounds[color] ?? "").font(.caption)
                        }
                        .accessibilityHidden(true)
                        Slider(value: Binding(get: { sound.mix.level(color) }, set: { sound.mix.set(color, to: $0) }),
                               in: SoundMix.levels) { editing in if !editing { model.keepSoundMix() } }
                            .accessibilityLabel(color.name)
                            .accessibilityValue(Text(level, format: .percent.precision(.fractionLength(0))))
                            .accessibilityIdentifier("sound-level-\(color.rawValue)")
                    }
                }
            } footer: {
                Text(sound.mix.isSilent
                     ? "Raise a slider to hear that sound when you press Play."
                     : "Your mix is saved. It can play alongside a podcast.")
            }
            .rowsOverBackground()
            Section {
                SoundTimerMenu()
                Button {
                    if sound.isPlaying { sound.stop() }
                    else { model.queuedSound.stop(); sound.play() }
                } label: {
                    Label(sound.isPlaying ? "Stop" : "Play", systemImage: sound.isPlaying ? "stop.fill" : "play.fill")
                        .font(.title2.weight(.semibold))
                        .frame(maxWidth: .infinity)
                }
                .disabled(!sound.isPlaying && sound.mix.isSilent)
                .accessibilityIdentifier("sound-play")
            } footer: {
                if let failure = sound.failure {
                    Label(failure, systemImage: "exclamationmark.circle")
                } else {
                    Text("The timer fades out the mix over the last minute. Podcasts keep playing.")
                }
            }
            .rowsOverBackground()
            Section("Add to Up Next") {
                Picker("Duration", selection: $minutes) {
                    ForEach([1, 5, 10] + SoundTimer.minutes, id: \.self) { length in
                        Text(length == 1 ? "1 minute" : "\(length) minutes").tag(length)
                    }
                }
                Button("Play Next", systemImage: "text.line.first.and.arrowtriangle.forward") {
                    model.enqueueSound(minutes: minutes, next: true)
                }
                .accessibilityIdentifier("sound-next")
                Button("Play Last", systemImage: "text.line.last.and.arrowtriangle.forward") {
                    model.enqueueSound(minutes: minutes, next: false)
                }
                .accessibilityIdentifier("sound-last")
            }
            .disabled(sound.mix.isSilent)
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
            if let timer = sound.timer {
                TimelineView(.periodic(from: .now, by: 1)) { context in
                    LabeledContent("Timer", value: Clock.format(timer.remaining(at: context.date).rounded(.up)))
                        .monospacedDigit()
                }
            } else {
                LabeledContent("Timer", value: "Off")
            }
        }
        .tint(.primary)
        .accessibilityIdentifier("sound-timer")
    }
}
