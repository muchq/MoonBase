import PodcastKit
import SwiftUI

struct MiniPlayer: View {
    @Environment(AppModel.self) private var model
    @State private var expanded = false

    var body: some View {
        if let episode = model.player.current {
            HStack(spacing: 12) {
                Artwork(url: episode.artworkURL ?? model.podcast(id: episode.podcastID)?.artworkURL, size: 44)
                Text(episode.title).font(.subheadline).lineLimit(2)
                    .accessibilityIdentifier("mini-player-title")
                Spacer()
                Button { model.togglePlayPause() } label: {
                    Image(systemName: model.player.isPlaying ? "pause.fill" : "play.fill").font(.title2)
                }
                .accessibilityLabel(model.player.isPlaying ? "Pause" : "Play")
            }
            .padding(.horizontal)
            .padding(.vertical, 8)
            .background(.bar)
            .contentShape(Rectangle())
            .onTapGesture { expanded = true }
            .sheet(isPresented: $expanded) { PlayerView() }
        }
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
