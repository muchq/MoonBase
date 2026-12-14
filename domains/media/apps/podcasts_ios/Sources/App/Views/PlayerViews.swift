import PodcastKit
import SwiftUI

/// A capsule over the bottom of the screens that inset it, while an
/// episode is loaded.
struct MiniPlayer: View {
    @Environment(AppModel.self) private var model
    @State private var expanded = false
    /// Play stays the biggest control as text grows.
    @ScaledMetric(relativeTo: .title3) private var playSize: CGFloat = 40

    var body: some View {
        if let episode = model.player.current {
            HStack(spacing: 12) {
                Artwork(url: episode.artworkURL ?? model.podcast(id: episode.podcastID)?.artworkURL, size: 44)
                VStack(alignment: .leading, spacing: 6) {
                    Text(episode.title).font(.subheadline.weight(.semibold)).lineLimit(1)
                        .accessibilityIdentifier("mini-player-title")
                    // Position isn't observable; ticking is how the bar moves.
                    TimelineView(.periodic(from: .now, by: 1)) { _ in progress }
                }
                Spacer(minLength: 0)
                Button { model.skip(by: -NowPlaying.skipBack) } label: {
                    Image(systemName: "gobackward.15").font(.title3)
                }
                .accessibilityLabel("Skip Back")
                Button { model.togglePlayPause() } label: {
                    Image(systemName: model.player.isPlaying ? "pause.circle.fill" : "play.circle.fill")
                        .font(.system(size: playSize))
                }
                .accessibilityLabel(model.player.isPlaying ? "Pause" : "Play")
                Button { model.skip(by: NowPlaying.skipForward) } label: {
                    Image(systemName: "goforward.30").font(.title3)
                }
                .accessibilityLabel("Skip Forward")
            }
            .buttonStyle(.plain)
            .padding(.leading, 8)
            .padding(.trailing, 12)
            .padding(.vertical, 8)
            .contentShape(Capsule())
            .onTapGesture { expanded = true }
            .glassEffect(.regular.interactive(), in: .capsule)
            .padding(.horizontal)
            .padding(.bottom, 4)
            .sheet(isPresented: $expanded) { PlayerView().coversLibrary() }
        }
    }

    @ViewBuilder private var progress: some View {
        let position = model.player.position
        let duration = model.player.duration
        HStack(spacing: 8) {
            ProgressView(value: Clock.progress(position: position, duration: duration))
                .frame(maxWidth: 120)
            if let duration {
                Text("-" + Clock.format(duration - position))
                    .font(.caption.monospacedDigit())
                    .lineLimit(1)
                    .fixedSize()
                    .foregroundStyle(.secondary)
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(Clock.remaining(position: position, duration: duration) ?? "")
    }
}

struct PlayerView: View {
    @Environment(AppModel.self) private var model
    @State private var scrubbing: TimeInterval?
    @State private var showingTranscript = false

    var body: some View {
        if let episode = model.player.current {
            VStack(spacing: 24) {
                Artwork(url: episode.artworkURL ?? model.podcast(id: episode.podcastID)?.artworkURL, size: 280)
                VStack(spacing: 4) {
                    Text(episode.title).font(.headline).multilineTextAlignment(.center)
                    if let podcast = model.podcast(id: episode.podcastID) {
                        Text(podcast.title).font(.subheadline).foregroundStyle(.secondary)
                    }
                }
                TimelineView(.periodic(from: .now, by: 0.5)) { _ in
                    scrubber
                }
                HStack(spacing: 44) {
                    Button { model.skip(by: -NowPlaying.skipBack) } label: {
                        Image(systemName: "gobackward.15").font(.title)
                    }
                    Button { model.togglePlayPause() } label: {
                        Image(systemName: model.player.isPlaying ? "pause.circle.fill" : "play.circle.fill")
                            .font(.system(size: 64))
                    }
                    Button { model.skip(by: NowPlaying.skipForward) } label: {
                        Image(systemName: "goforward.30").font(.title)
                    }
                }
                HStack(spacing: 16) {
                    Button { model.cycleSpeed() } label: {
                        Text(model.player.speed.formatted(.number.precision(.fractionLength(0...1))) + "×")
                            .font(.headline.monospacedDigit())
                    }
                    Button("Transcript", systemImage: "text.quote") { showingTranscript = true }
                }
                .buttonStyle(.bordered)
            }
            .padding()
            .presentationDragIndicator(.visible)
            .sheet(isPresented: $showingTranscript) {
                NavigationStack { TranscriptView(episode: episode) }
                    .presentationDragIndicator(.visible)
            }
        }
    }

    @ViewBuilder private var scrubber: some View {
        let duration = model.player.duration ?? 0
        let position = scrubbing ?? model.player.position
        VStack {
            Slider(
                value: Binding(get: { min(position, max(duration, 1)) }, set: { scrubbing = $0 }),
                in: 0...max(duration, 1),
                onEditingChanged: { editing in
                    if !editing, let target = scrubbing {
                        model.seek(to: target)
                        scrubbing = nil
                    }
                }
            )
            HStack {
                Text(Clock.format(position))
                Spacer()
                Text("-" + Clock.format(duration - position))
            }
            .font(.caption.monospacedDigit())
            .foregroundStyle(.secondary)
        }
    }
}
