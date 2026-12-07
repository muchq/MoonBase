import PodcastKit
import SwiftUI

struct PodcastView: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast

    var body: some View {
        // Reading revision re-runs the query after any library write.
        let _ = model.revision
        let episodes = model.episodes(of: podcast)
        List {
            Section {
                PodcastRow(podcast: podcast)
            }
            Section {
                ForEach(episodes) { episode in
                    Button { model.play(episode) } label: { EpisodeRow(episode: episode) }
                        .buttonStyle(.plain)
                        .swipeActions(edge: .leading) {
                            if episode.isPlayed {
                                Button("Unplayed", systemImage: "circle") { model.setPlayed(false, episode) }
                            } else {
                                Button("Played", systemImage: "checkmark.circle") { model.setPlayed(true, episode) }
                                    .tint(.green)
                            }
                        }
                }
            }
        }
        .listStyle(.plain)
        .navigationTitle(podcast.title)
        .navigationBarTitleDisplayMode(.inline)
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

struct EpisodeRow: View {
    @Environment(AppModel.self) private var model
    let episode: Episode

    private var isCurrent: Bool { model.player.current?.id == episode.id }

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            if let date = episode.publishedAt {
                Text(date, format: .dateTime.day().month().year())
                    .font(.caption).foregroundStyle(.secondary)
            }
            Text(episode.title)
                .font(.body.weight(isCurrent ? .semibold : .regular))
                .lineLimit(3)
            HStack(spacing: 6) {
                if isCurrent && model.player.isPlaying {
                    Image(systemName: "speaker.wave.2.fill").foregroundStyle(.tint)
                }
                Text(status).font(.caption).foregroundStyle(.secondary)
            }
        }
        .padding(.vertical, 4)
        .opacity(episode.isPlayed ? 0.5 : 1)
        .contentShape(Rectangle())
    }

    private var status: String {
        if episode.isPlayed { return "Played" }
        if episode.position > 0, let left = Clock.remaining(position: episode.position, duration: episode.duration) {
            return left
        }
        return episode.duration.map(Clock.format) ?? ""
    }
}
