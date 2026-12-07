import PodcastKit
import SwiftUI

struct SearchView: View {
    @Environment(AppModel.self) private var model
    @State private var query = ""
    @State private var opened: URL?

    var body: some View {
        List {
            switch model.search.state {
            case .idle:
                Text("Search Apple's podcast directory, or paste a feed URL or an Apple Podcasts link.")
                    .foregroundStyle(.secondary)
            case .searching:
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
        .listStyle(.plain)
        .navigationTitle("Search")
        .searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always),
                    prompt: "Podcasts, feed URL or Apple link")
        .textInputAutocapitalization(.never)
        .autocorrectionDisabled()
        .task(id: query) {
            // Typing cancels the previous task, so this is the debounce.
            do { try await Task.sleep(for: .milliseconds(300)) } catch { return }
            await model.search.run(query)
            if case .openFeed(let url) = model.search.state { opened = url }
        }
        .navigationDestination(for: URL.self) { FeedPreviewView(feedURL: $0) }
        .navigationDestination(item: $opened) { FeedPreviewView(feedURL: $0) }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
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
