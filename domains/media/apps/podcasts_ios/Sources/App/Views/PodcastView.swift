import PodcastKit
import SwiftUI

struct PodcastView: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast
    @State private var opened: Episode?
    @Environment(\.colorScheme) private var scheme
    @State private var pastel: Int?
    @State private var settingsOpen = false
    @State private var searching = false
    @State private var unsubscribing = false
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        // Reading these re-runs the query after any library write.
        let _ = model.revision
        let _ = model.downloads.changes
        let episodes = model.episodes(of: podcast)
        let latest = model.podcast(id: podcast.id) ?? podcast
        List {
            Section {
                PodcastHeader(podcast: latest)
                    .listRowSeparator(.hidden)
                    .listRowBackground(Color.clear)
            }
            Section {
                if episodes.isEmpty {
                    ContentUnavailableView("No Episodes", systemImage: "headphones",
                                           description: Text("This feed has no playable episodes."))
                        .listRowBackground(Color.clear)
                }
                ForEach(episodes) { episode in
                    EpisodeButton(episode: episode) { opened = episode }
                }
                .listRowBackground(Color.clear)
            }
        }
        .listStyle(.plain)
        // Keep the list and its cells transparent from the first layout.
        // Changing their opacity after the first draw can leave opaque cells.
        .scrollContentBackground(.hidden)
        .background {
            ZStack {
                Color(uiColor: .systemBackground)
                if let pastel {
                    let name = "Pastel\(pastel)" + (scheme == .dark ? "Dark" : "Light")
                    if let image = UIImage(named: name) {
                        Image(uiImage: image)
                            .resizable()
                            .accessibilityElement()
                            .accessibilityIdentifier("podcast-pastel")
                            .accessibilityValue(name)
                            .accessibilityHidden(!model.isDemo)
                    }
                }
            }
            .ignoresSafeArea()
        }
        // The navigation destination owns the draw. Refreshes, sheets and tab
        // switches keep the same palette until this page is popped.
        .onChange(of: latest.randomPastel.isEnabled(defaultOn: model.randomPastelDefault), initial: true) { _, enabled in
            if !enabled {
                pastel = nil
            } else if pastel == nil {
                pastel = model.podcastPastels.draw(for: latest.id)
            }
        }
        .episodeSheet($opened)
        .navigationTitle(latest.title)
        .navigationBarTitleDisplayMode(.inline)
        .appMenu(id: "podcast-menu", label: "Podcast Options", showing: [latest.id, latest.folderID]) {
            Button("Podcast Settings…", systemImage: "slider.horizontal.3") { settingsOpen = true }
            Button("Search Transcripts", systemImage: "text.magnifyingglass") { searching = true }
            MoveToFolderMenu(podcast: latest)
            Divider()
            Button("Unsubscribe", systemImage: "trash", role: .destructive) { unsubscribing = true }
        }
        .confirmationDialog("Unsubscribe from \u{201C}\(latest.title)\u{201D}?",
                            isPresented: $unsubscribing, titleVisibility: .visible) {
            Button("Unsubscribe", role: .destructive) {
                dismiss()
                model.unsubscribe(latest)
            }
        } message: {
            Text("Its episodes, downloads and listening history go too.")
        }
        .sheet(isPresented: $settingsOpen) { PodcastSettingsView(podcast: latest) }
        .navigationDestination(isPresented: $searching) { TranscriptSearchView(podcast: latest) }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

/// One show's settings. Default follows Settings, and names what that is.
struct PodcastSettingsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let podcast: Podcast

    var body: some View {
        let _ = model.revision
        let latest = model.podcast(id: podcast.id) ?? podcast
        NavigationStack {
            Form {
                Section {
                    Toggle("Download New Episodes", isOn: Binding(
                        get: { latest.autoDownload },
                        set: { model.setAutoDownload($0, latest) }
                    ))
                    DownloadUnplayedButton(podcast: latest)
                    Picker("Delete Played Downloads", selection: Binding(
                        get: { latest.deletesPlayed },
                        set: { model.setDeletesPlayed($0, latest) }
                    )) {
                        Text("Default (\(model.deletesPlayedDownloads ? "On" : "Off"))").tag(Bool?.none)
                        Text("Always").tag(Bool?.some(true))
                        Text("Never").tag(Bool?.some(false))
                    }
                    .accessibilityIdentifier("podcast-delete-played")
                    Picker("Transcribe Downloads", selection: Binding(
                        get: { latest.autoTranscribes },
                        set: { model.setAutoTranscribes($0, latest) }
                    )) {
                        Text("Default (\(model.autoTranscribesDownloads ? "On" : "Off"))").tag(Bool?.none)
                        Text("Always").tag(Bool?.some(true))
                        Text("Never").tag(Bool?.some(false))
                    }
                    .accessibilityIdentifier("podcast-auto-transcribe")
                } header: {
                    Text("Downloads")
                }
                Section {
                    Picker("Speed", selection: Binding(
                        get: { latest.speed.flatMap { PlaybackRules.speeds.contains($0) ? $0 : nil } },
                        set: { model.setSpeed($0, latest) }
                    )) {
                        Text("Default (\(model.player.defaultSpeed.speedLabel))").tag(Float?.none)
                        ForEach(PlaybackRules.speeds, id: \.self) { Text($0.speedLabel).tag(Float?.some($0)) }
                    }
                    .accessibilityIdentifier("podcast-speed")
                } header: {
                    Text("Playback")
                } footer: {
                    Text("Default follows Settings. Changing the speed while this show plays changes its own speed, if it has one.")
                }
                Section {
                    Picker("Random Pastel Background", selection: Binding(
                        get: { latest.randomPastel },
                        set: { model.setRandomPastel($0, latest) }
                    )) {
                        Text("Default (\(model.randomPastelDefault ? "On" : "Off"))").tag(PodcastPastelPreference.followDefault)
                        Text("Always").tag(PodcastPastelPreference.always)
                        Text("Never").tag(PodcastPastelPreference.never)
                    }
                    .accessibilityIdentifier("podcast-random-pastel")
                } header: {
                    Text("Appearance")
                } footer: {
                    Text("Default follows Settings. When enabled, a new gradient appears each time you open this podcast.")
                }
            }
            .navigationTitle(latest.title)
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                SheetBack(label: "Close Podcast Settings", id: "podcast-settings-close") { dismiss() }
            }
        }
    }
}

/// Its own view, so a landing download redraws this row and not the pickers.
private struct DownloadUnplayedButton: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast
    @State private var asking = false

    var body: some View {
        let count = model.unplayedToDownload(podcast)
        Button { asking = true } label: {
            LabeledContent { Text(count, format: .number) } label: { Text("Download All Unplayed") }
        }
        .disabled(count == 0)
        .accessibilityIdentifier("podcast-download-unplayed")
        .confirmationDialog(count == 1 ? "Download 1 episode?" : "Download \(count) episodes?",
                            isPresented: $asking, titleVisibility: .visible) {
            Button("Download") { model.downloadUnplayed(podcast) }
        } message: {
            if let cap = model.storageCap {
                Text("Newest first, up to your \(DownloadsView.bytes(cap)) storage limit. Played downloads are removed to make room. This can use a lot of mobile data.")
            } else {
                Text("This can use a lot of storage and mobile data.")
            }
        }
    }
}

extension Float {
    /// As the player shows a speed: "1.5×", "2×".
    var speedLabel: String { formatted(.number.precision(.fractionLength(0...1))) + "×" }
}

/// A podcast page's top: the show's cover, name and host, then what it's
/// about.
struct PodcastHeader: View {
    let podcast: Podcast

    var body: some View {
        VStack(spacing: 12) {
            Artwork(url: podcast.artworkURL, size: 180)
            VStack(spacing: 4) {
                Text(podcast.title).font(.title2.bold())
                if let author = podcast.author {
                    Text(author).font(.subheadline).foregroundStyle(.secondary)
                }
            }
            .multilineTextAlignment(.center)
            if let summary = podcast.summary.map(ShowNotesText.attributed), !summary.characters.isEmpty {
                PodcastSummary(text: summary)
            }
        }
        .frame(maxWidth: .infinity)
        .padding(.vertical, 8)
    }
}

/// What a show is about, folded to three lines. More and Less are their own
/// button, shown only when the text doesn't fit: a tap on the text itself
/// would swallow its links. Both heights come from hidden copies, so folding
/// and unfolding never move what they are compared against.
private struct PodcastSummary: View {
    let text: AttributedString
    @State private var unfolded = false
    @State private var foldedHeight: CGFloat = 0
    @State private var fullHeight: CGFloat = 0

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(text)
                .lineLimit(unfolded ? nil : 3)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(alignment: .top) {
                    ZStack(alignment: .top) {
                        Text(text)
                            .lineLimit(3)
                            .onGeometryChange(for: CGFloat.self, of: \.size.height) { foldedHeight = $0 }
                        Text(text)
                            .onGeometryChange(for: CGFloat.self, of: \.size.height) { fullHeight = $0 }
                    }
                    .fixedSize(horizontal: false, vertical: true)
                    .hidden()
                }
                .accessibilityIdentifier("podcast-summary")
            if foldedHeight > 0, fullHeight > foldedHeight + 1 {
                Button(unfolded ? "Less" : "More") { withAnimation { unfolded.toggle() } }
                    .fontWeight(.semibold)
                    .buttonStyle(.borderless)
                    .accessibilityIdentifier("podcast-summary-toggle")
            }
        }
        .font(.callout)
    }
}

/// An episode row: tapping it opens the episode, its button plays it,
/// swipes set played state and download, and holding it queues it.
struct EpisodeButton: View {
    @Environment(AppModel.self) private var model
    let episode: Episode
    let open: () -> Void

    var body: some View {
        HStack(spacing: 12) {
            Button(action: open) { EpisodeRow(episode: episode) }
                .buttonStyle(.plain)
                .accessibilityIdentifier("episode-row")
                .accessibilityHint("Opens episode details")
            EpisodePlayButton(episode: episode, size: 32, namesEpisode: true)
        }
        .contextMenu {
            if model.player.upNext.contains(episode.id) {
                Button("Remove from Up Next", systemImage: "minus.circle") { model.player.removeFromUpNext(episode.id) }
            } else if model.player.current?.id != episode.id {
                Button("Play Next", systemImage: "text.line.first.and.arrowtriangle.forward") { model.enqueue(episode, next: true) }
                Button("Play Last", systemImage: "text.line.last.and.arrowtriangle.forward") { model.enqueue(episode, next: false) }
            }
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
            if model.hasDownload(episode) {
                Button("Remove Download", systemImage: "trash") { model.deleteDownload(episode) }
                    .tint(.red)
            } else {
                Button("Download", systemImage: "arrow.down.circle") { model.download(episode) }
                    .tint(.blue)
            }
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
                        .accessibilityLabel("Now Playing")
                }
                Text(status).font(.caption).foregroundStyle(.secondary)
                DownloadBadge(episode: episode)
            }
        }
        .padding(.vertical, 4)
        .foregroundStyle(episode.isPlayed && !isCurrent ? Color.secondary : Color.primary)
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
    }

    private var status: String {
        Clock.status(position: episode.position, duration: episode.duration, isPlayed: episode.isPlayed) ?? ""
    }
}

struct DownloadBadge: View {
    @Environment(AppModel.self) private var model
    let episode: Episode

    var body: some View {
        // The playing episode's cache isn't the user's download to badge.
        if episode.downloadIsCache {
        } else if let progress = model.downloads.progress[episode.id] {
            // Zero until the size is known, which a server may never say.
            Label(progress > 0 ? "\(progress)%" : "Downloading", systemImage: "arrow.down.circle")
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
