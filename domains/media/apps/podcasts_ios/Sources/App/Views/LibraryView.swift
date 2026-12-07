import PodcastKit
import SwiftUI
import UniformTypeIdentifiers

struct LibraryView: View {
    @Environment(AppModel.self) private var model
    @State private var addingURL = false
    @State private var importing = false

    var body: some View {
        NavigationStack {
            List {
                ForEach(model.podcasts) { podcast in
                    NavigationLink(value: podcast.id) {
                        PodcastRow(podcast: podcast)
                    }
                    .swipeActions {
                        Button("Unsubscribe", role: .destructive) { model.unsubscribe(podcast) }
                    }
                }
            }
            .listStyle(.plain)
            .overlay {
                if model.podcasts.isEmpty {
                    ContentUnavailableView {
                        Label("No podcasts", systemImage: "antenna.radiowaves.left.and.right")
                    } description: {
                        Text("Add a feed by URL, or import an OPML export from your old app.")
                    } actions: {
                        Button("Import OPML") { importing = true }
                        Button("Add by URL") { addingURL = true }
                    }
                }
            }
            .navigationTitle("Podcasts")
            .navigationDestination(for: Int64.self) { id in
                if let podcast = model.podcast(id: id) { PodcastView(podcast: podcast) }
            }
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    if model.isRefreshing { ProgressView() }
                }
                ToolbarItem(placement: .topBarTrailing) {
                    Menu {
                        Button("Add by URL", systemImage: "link") { addingURL = true }
                        Button("Import OPML", systemImage: "square.and.arrow.down") { importing = true }
                    } label: {
                        Image(systemName: "plus")
                    }
                }
            }
            .refreshable { await model.refreshAll() }
            .safeAreaInset(edge: .bottom) { MiniPlayer() }
        }
        .sheet(isPresented: $addingURL) { AddFeedView() }
        .fileImporter(isPresented: $importing, allowedContentTypes: Self.opmlTypes) { result in
            if case .success(let url) = result {
                Task { await model.importOPML(from: url) }
            }
        }
        .alert("Something went wrong", isPresented: Binding(
            get: { model.errorMessage != nil },
            set: { if !$0 { model.errorMessage = nil } }
        )) {
            Button("OK", role: .cancel) {}
        } message: {
            Text(model.errorMessage ?? "")
        }
    }

    static let opmlTypes: [UTType] = [UTType(filenameExtension: "opml"), .xml, .data].compactMap { $0 }
}

struct PodcastRow: View {
    let podcast: Podcast

    var body: some View {
        HStack(spacing: 12) {
            Artwork(url: podcast.artworkURL, size: 56)
            VStack(alignment: .leading, spacing: 2) {
                Text(podcast.title).font(.headline).lineLimit(2)
                if let author = podcast.author {
                    Text(author).font(.subheadline).foregroundStyle(.secondary).lineLimit(1)
                }
            }
        }
    }
}

struct Artwork: View {
    let url: URL?
    let size: CGFloat

    var body: some View {
        AsyncImage(url: url) { image in
            image.resizable().scaledToFill()
        } placeholder: {
            Rectangle().fill(.quaternary).overlay(Image(systemName: "waveform").foregroundStyle(.secondary))
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: size / 8))
    }
}

struct AddFeedView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var text = ""
    @State private var loading = false

    var body: some View {
        NavigationStack {
            Form {
                TextField("https://example.com/feed.xml", text: $text)
                    .keyboardType(.URL)
                    .textInputAutocapitalization(.never)
                    .autocorrectionDisabled()
            }
            .navigationTitle("Add by URL")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Cancel") { dismiss() } }
                ToolbarItem(placement: .confirmationAction) {
                    if loading {
                        ProgressView()
                    } else {
                        Button("Add") {
                            loading = true
                            Task {
                                let ok = await model.subscribe(to: text)
                                loading = false
                                if ok { dismiss() }
                            }
                        }
                        .disabled(text.isEmpty)
                    }
                }
            }
        }
        .presentationDetents([.medium])
    }
}
