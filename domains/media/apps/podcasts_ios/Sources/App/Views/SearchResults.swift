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
                            Button("Unsubscribe", role: .destructive) { model.unsubscribing = podcast }
                        }
                }
            }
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
                Text(message).foregroundStyle(.secondary)
            }
        }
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

/// A feed's episodes before subscribing.
struct FeedPreviewView: View {
    @Environment(AppModel.self) private var model
    let feedURL: URL
    @State private var feed: ParsedFeed?
    @State private var failure: String?
    @State private var subscribing = false

    var body: some View {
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
                        VStack(alignment: .leading, spacing: 2) {
                            if let date = episode.publishedAt {
                                Text(date, format: .dateTime.day().month().year())
                                    .font(.caption).foregroundStyle(.secondary)
                            }
                            Text(episode.title).lineLimit(2)
                        }
                    }
                }
            } else if let failure {
                Text(failure).foregroundStyle(.secondary)
            } else {
                HStack { Spacer(); ProgressView(); Spacer() }
            }
        }
        .navigationTitle(feed?.title ?? "")
        .navigationBarTitleDisplayMode(.inline)
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
        .task(id: feedURL) {
            do { feed = try await model.preview(feedURL) }
            catch { failure = "Couldn't load this feed: \(error.localizedDescription)" }
        }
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
