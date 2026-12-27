import PodcastKit
import SwiftUI

/// An episode's details: what it is, its show notes, and what you can do
/// with it. Opening it doesn't play it.
struct EpisodeSheet: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @Environment(\.dynamicTypeSize) private var typeSize
    let id: Int64

    var body: some View {
        // Reading these re-reads the episode after any library or download change.
        let _ = model.revision
        let _ = model.downloads.changes
        NavigationStack {
            if let episode = model.episode(id: id) {
                ScrollView {
                    VStack(spacing: 16) {
                        header(episode)
                        EpisodePlayButton(episode: episode, size: 64)
                        actions(episode)
                        listened(episode)
                        DownloadBadge(episode: episode)
                        if model.hasDownload(episode), model.downloads.failures[id] != nil {
                            Button("Retry Download") { model.download(episode) }
                                .buttonStyle(.bordered)
                        }
                        if let summary = episode.summary {
                            Divider()
                            ShowNotesText(html: summary)
                        }
                    }
                    .padding()
                    .accessibilityElement(children: .contain)
                    .accessibilityIdentifier("episode-sheet")
                }
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    SheetBack(label: "Close Episode", id: "episode-close") { dismiss() }
                }
            }
        }
    }

    private func header(_ episode: Episode) -> some View {
        let podcast = model.podcast(id: episode.podcastID)
        return VStack(spacing: 8) {
            Artwork(url: episode.artworkURL ?? podcast?.artworkURL, size: 160)
            Text(subtitle(episode)).font(.subheadline).foregroundStyle(.secondary)
            Text(episode.title)
                .font(.title3.bold())
                .multilineTextAlignment(.center)
            if let podcast {
                Text(podcast.title).font(.subheadline).foregroundStyle(.tint)
            }
        }
    }

    /// How far you got, as a bar across the sheet, once started and until played.
    @ViewBuilder private func listened(_ episode: Episode) -> some View {
        if let fraction = Clock.listened(position: episode.position, duration: episode.duration, isPlayed: episode.isPlayed) {
            ProgressView(value: fraction)
                .accessibilityLabel("Listened")
                .accessibilityValue(Clock.remaining(position: episode.position, duration: episode.duration) ?? "")
                .accessibilityIdentifier("episode-listened")
        }
    }

    private func subtitle(_ episode: Episode) -> String {
        [episode.publishedAt?.formatted(date: .long, time: .omitted),
         Clock.status(position: episode.position, duration: episode.duration, isPlayed: episode.isPlayed)]
            .compactMap { $0 }
            .joined(separator: " · ")
    }

    private func actions(_ episode: Episode) -> some View {
        let columns = typeSize.isAccessibilitySize ? 1 : (typeSize >= .xxLarge ? 2 : 4)
        return LazyVGrid(columns: Array(repeating: GridItem(.flexible(), alignment: .top), count: columns), spacing: 16) {
            if model.hasDownload(episode) {
                action("Remove Download", "trash") { model.deleteDownload(episode) }
            } else {
                action("Download", "arrow.down.circle") { model.download(episode) }
            }
            if episode.isPlayed {
                action("Mark Unplayed", "circle") { model.setPlayed(false, episode) }
            } else {
                action("Mark Played", "checkmark.circle") { model.setPlayed(true, episode) }
            }
            if model.player.upNext.contains(episode.id) {
                action("Remove from Up Next", "text.badge.minus") { model.player.removeFromUpNext(episode.id) }
            } else if model.player.current?.id != episode.id {
                action("Play Next", "text.line.first.and.arrowtriangle.forward") { model.enqueue(episode, next: true) }
            }
            NavigationLink { TranscriptView(episode: episode) } label: {
                actionLabel("Transcript", "text.quote")
            }
        }
        .buttonStyle(.plain)
        .foregroundStyle(.tint)
    }

    private func action(_ title: String, _ image: String, _ perform: @escaping () -> Void) -> some View {
        Button(action: perform) { actionLabel(title, image) }
    }

    private func actionLabel(_ title: String, _ image: String) -> some View {
        VStack(spacing: 4) {
            Image(systemName: image).font(.title2)
            Text(title).font(.caption)
        }
        .frame(maxWidth: .infinity, minHeight: 44)
        .contentShape(Rectangle())
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(title)
        .accessibilityAddTraits(.isButton)
    }
}

/// Plays the episode, or pauses it if it's the one playing.
struct EpisodePlayButton: View {
    @Environment(AppModel.self) private var model
    let episode: Episode
    let size: CGFloat
    /// A list has one per row, so a row's says which episode it plays.
    var namesEpisode = false

    var body: some View {
        let current = model.player.current?.id == episode.id
        PlayPauseButton(playing: current && model.player.isPlaying, size: size, title: namesEpisode ? episode.title : nil) {
            if current { model.togglePlayPause() } else { model.play(episode) }
        }
    }
}

struct PlayPauseButton: View {
    let playing: Bool
    let size: CGFloat
    /// Said by VoiceOver, where a list has more than one.
    let title: String?
    let action: () -> Void
    /// Grows with Dynamic Type, as the text beside it does.
    @ScaledMetric(relativeTo: .body) private var scale: CGFloat = 1

    var body: some View {
        Button(action: action) {
            Image(systemName: playing ? "pause.circle.fill" : "play.circle.fill")
                .resizable()
                .frame(width: size * scale, height: size * scale)
                .foregroundStyle(.tint)
                .frame(minWidth: 44, minHeight: 44)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel((playing ? "Pause" : "Play") + (title.map { " \($0)" } ?? ""))
    }
}

/// A feed's HTML description, with its paragraphs, lists and links.
struct ShowNotesText: View {
    let html: String

    var body: some View {
        Text(Self.attributed(html))
            .frame(maxWidth: .infinity, alignment: .leading)
            .textSelection(.enabled)
    }

    static func attributed(_ html: String) -> AttributedString {
        let markdown = ShowNotes.markdown(fromHTML: html)
        return (try? AttributedString(
            markdown: markdown, options: .init(interpretedSyntax: .inlineOnlyPreservingWhitespace)
        )) ?? AttributedString(markdown)
    }
}

extension View {
    /// Presented by the list, not the row: in Downloads a row moves between
    /// sections or goes as its download changes, and a row's sheet would go too.
    func episodeSheet(_ opened: Binding<Episode?>) -> some View {
        sheet(item: opened) { EpisodeSheet(id: $0.id).presentationDragIndicator(.visible).coversLibrary() }
    }
}
