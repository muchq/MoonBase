import PodcastKit
import SwiftUI

/// The library's search: your podcasts that match, then Apple's directory.
/// A feed URL or Apple link opens on Return, through `LibraryView`, or from its row.
struct SearchResults: View {
    @Environment(AppModel.self) private var model
    let query: String
    /// Whether the directory's state is for `query`, not one typed earlier.
    let current: Bool

    var body: some View {
        let mine = Podcast.matching(query, in: model.podcasts)
        if !mine.isEmpty {
            Section("Your Podcasts") {
                ForEach(mine) { podcast in
                    NavigationLink(value: podcast.id) { PodcastRow(podcast: podcast) }
                        .contextMenu { PodcastActions(podcast: podcast) }
                        .swipeActions {
                            Button("Unsubscribe") { model.unsubscribing = podcast }.tint(.red)
                        }
                }
            }
            .rowsOverBackground()
        }
        Section("Directory") {
            switch current ? model.search.state : .searching {
            case .idle, .searching:
                HStack { Spacer(); ProgressView(); Spacer() }
            case .results(let results) where results.isEmpty:
                Text("No podcasts found.").foregroundStyle(.secondary)
            case .results(let results):
                ForEach(results) { result in
                    NavigationLink(value: result.feedURL) { SearchResultRow(result: result) }
                }
            case .openFeed(let url):
                NavigationLink(value: url) { Label(url.absoluteString, systemImage: "link") }
            case .failed(let message):
                VStack(alignment: .leading, spacing: 8) {
                    Text(message).foregroundStyle(.secondary)
                    Button("Try Again") { Task { await model.search.run(query) } }
                }
            }
        }
        .rowsOverBackground()
    }
}

struct SearchResultRow: View {
    @Environment(AppModel.self) private var model
    let result: SearchResult

    var body: some View {
        HStack(spacing: 12) {
            Artwork(url: result.artworkURL, size: 56)
            VStack(alignment: .leading, spacing: 2) {
                Text(result.title).font(.headline).lineLimit(2)
                if let author = result.author {
                    Text(author).font(.subheadline).foregroundStyle(.secondary).lineLimit(1)
                }
                if let count = result.episodeCount {
                    Text("\(count) episodes").font(.caption).foregroundStyle(.secondary)
                }
            }
            Spacer()
            if model.isSubscribed(result.feedURL) {
                Image(systemName: "checkmark.circle.fill").foregroundStyle(.tint)
                    .accessibilityLabel("Subscribed")
            }
        }
    }
}

/// A feed's episodes, which play without subscribing.
struct FeedPreviewView: View {
    @Environment(AppModel.self) private var model
    let feedURL: URL
    @State private var feed: ParsedFeed?
    @State private var failure: String?
    @State private var attempt = 0
    @State private var subscribing = false
    @State private var opened: Episode?

    var body: some View {
        // The playing episode, if it's one of this feed's.
        let current = model.player.current.flatMap { model.podcast(id: $0.podcastID)?.feedURL == feedURL ? $0.guid : nil }
        List {
            if let feed {
                Section {
                    HStack(spacing: 12) {
                        Artwork(url: feed.artworkURL, size: 88)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(feed.title).font(.headline)
                            if let author = feed.author {
                                Text(author).font(.subheadline).foregroundStyle(.secondary)
                            }
                        }
                    }
                    subscribeButton
                }
                Section("\(feed.episodes.count) episodes") {
                    ForEach(feed.episodes, id: \.guid) { episode in
                        let isCurrent = episode.guid == current
                        HStack(spacing: 12) {
                            Button { opened = model.keep(episode, of: feed, at: feedURL) } label: { PreviewEpisodeRow(episode: episode) }
                                .buttonStyle(.plain)
                                .accessibilityIdentifier("preview-episode")
                                .accessibilityHint("Opens episode details")
                            PlayPauseButton(playing: isCurrent && model.player.isPlaying, size: 32, title: episode.title) {
                                if isCurrent {
                                    model.togglePlayPause()
                                } else if let kept = model.keep(episode, of: feed, at: feedURL) {
                                    model.play(kept)
                                }
                            }
                        }
                    }
                }
            } else if let failure {
                ContentUnavailableView {
                    Label("Couldn’t Load Feed", systemImage: "exclamationmark.circle")
                } description: {
                    Text(failure)
                } actions: {
                    Button("Try Again") { attempt += 1 }
                }
            } else {
                HStack { Spacer(); ProgressView(); Spacer() }
            }
        }
        .navigationTitle(feed?.title ?? "")
        .navigationBarTitleDisplayMode(.inline)
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
        .episodeSheet($opened)
        .task(id: LoadRequest(url: feedURL, attempt: attempt)) {
            feed = nil
            failure = nil
            do {
                let loaded = try await model.preview(feedURL)
                if !Task.isCancelled { feed = loaded }
            } catch {
                if !Task.isCancelled { failure = error.localizedDescription }
            }
        }
    }

    private struct LoadRequest: Equatable {
        let url: URL
        let attempt: Int
    }

    @ViewBuilder private var subscribeButton: some View {
        if model.isSubscribed(feedURL) {
            Label("Subscribed", systemImage: "checkmark.circle.fill")
        } else if subscribing {
            ProgressView()
        } else {
            Button("Subscribe", systemImage: "plus.circle") {
                subscribing = true
                Task {
                    _ = await model.subscribe(to: feedURL)
                    subscribing = false
                }
            }
        }
    }
}

private struct PreviewEpisodeRow: View {
    let episode: ParsedEpisode

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            if let date = episode.publishedAt {
                Text(date, format: .dateTime.day().month().year())
                    .font(.caption).foregroundStyle(.secondary)
            }
            Text(episode.title).lineLimit(3)
            if let length = Clock.status(position: 0, duration: episode.duration, isPlayed: false) {
                Text(length).font(.caption).foregroundStyle(.secondary)
            }
        }
        .padding(.vertical, 4)
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
    }
}
