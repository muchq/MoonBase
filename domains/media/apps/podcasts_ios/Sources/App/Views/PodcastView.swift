import PodcastKit
import SwiftUI

struct PodcastView: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast

    var body: some View {
        // Reading these re-runs the query after any library write.
        let _ = model.revision
        let _ = model.downloads.changes
        let episodes = model.episodes(of: podcast)
        let latest = model.podcast(id: podcast.id) ?? podcast
        List {
            Section {
                PodcastRow(podcast: podcast)
            }
            Section {
                ForEach(episodes) { episode in
                    EpisodeButton(episode: episode)
                }
            }
        }
        .listStyle(.plain)
        .navigationTitle(podcast.title)
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            Menu {
                Toggle("Download New Episodes", systemImage: "arrow.down.circle", isOn: Binding(
                    get: { latest.autoDownload },
                    set: { model.setAutoDownload($0, latest) }
                ))
                MoveToFolderMenu(podcast: latest)
            } label: {
                Image(systemName: "ellipsis.circle")
            }
        }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

/// An episode row: tapping it opens the episode, its button plays it, and
/// swipes set played state and download.
struct EpisodeButton: View {
    @Environment(AppModel.self) private var model
    let episode: Episode
    @State private var showingDetails = false

    var body: some View {
        HStack(spacing: 12) {
            Button { showingDetails = true } label: { EpisodeRow(episode: episode) }
                .buttonStyle(.plain)
                .accessibilityIdentifier("episode-row")
            EpisodePlayButton(episode: episode, size: 32, namesEpisode: true)
        }
        .swipeActions(edge: .leading) {
            if episode.isPlayed {
                Button("Unplayed", systemImage: "circle") { model.setPlayed(false, episode) }
            } else {
                Button("Played", systemImage: "checkmark.circle") { model.setPlayed(true, episode) }
                    .tint(.green)
            }
        }
        // Not destructive: the row stays. No full swipe: a download can be large.
        .swipeActions(edge: .trailing, allowsFullSwipe: false) {
            if episode.isDownloadingOrDownloaded(in: model) {
                Button("Remove Download", systemImage: "trash") { model.deleteDownload(episode) }
                    .tint(.red)
            } else {
                Button("Download", systemImage: "arrow.down.circle") { model.download(episode) }
                    .tint(.blue)
            }
        }
        .sheet(isPresented: $showingDetails) {
            EpisodeSheet(id: episode.id)
                .presentationDragIndicator(.visible)
        }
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
                DownloadBadge(episode: episode)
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

struct DownloadBadge: View {
    @Environment(AppModel.self) private var model
    let episode: Episode

    var body: some View {
        if let progress = model.downloads.progress[episode.id] {
            // Zero until the size is known, which a server may never say.
            Label(progress > 0 ? "\(Int(progress * 100))%" : "Downloading", systemImage: "arrow.down.circle")
                .font(.caption).foregroundStyle(.secondary)
        } else if model.downloads.failures[episode.id] != nil {
            Label("Download failed", systemImage: "exclamationmark.circle")
                .font(.caption).foregroundStyle(.red)
        } else if episode.download != nil {
            Image(systemName: "arrow.down.circle.fill")
                .font(.caption).foregroundStyle(.secondary)
                .accessibilityLabel("Downloaded")
        }
    }
}
