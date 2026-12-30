import MediaPlayer
import PodcastKit
import SwiftUI

struct MusicView: View {
    @Environment(AppModel.self) private var model
    private var section: MusicSection { model.musicSection }
    @State private var search = ""
    @State private var listing: Listing?

    private struct Order: Equatable, Sendable {
        let catalogID: UUID
        let section: MusicSection
        let sort: MusicSort
        let reversed: Bool
        var usesIndex: Bool { sort == .name && !reversed }
    }

    private struct Listing: Sendable {
        let order: Order
        let songs: [Song]
        let groups: [SongGroup]

        init(_ catalog: MusicCatalog, order: Order) {
            self.order = order
            songs = order.section == .songs ? catalog.songs(sortedBy: order.sort, reversed: order.reversed) : []
            groups = catalog.groups(in: order.section, sortedBy: order.sort, reversed: order.reversed)
        }
    }

    @State private var showProgress = false
    private var music: MusicPlayer { model.music }

    var body: some View {
        Group {
            if let catalog = music.catalog {
                browser(catalog)
            } else if music.loading {
                // Avoid flashing the progress indicator while opening a cached index.
                ProgressView("Reading music…")
                    .opacity(showProgress ? 1 : 0)
                    .task {
                        showProgress = false
                        try? await Task.sleep(for: .milliseconds(250))
                        if !Task.isCancelled { showProgress = true }
                    }
            } else if music.readFailed {
                ContentUnavailableView {
                    Label("Couldn’t Read Music", systemImage: "music.note")
                } actions: {
                    Button("Try Again") { music.refresh() }
                }
            } else {
                access
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .navigationTitle("Music")
        // Its own menu wherever it opens, so sorting is always at hand.
        .appMenu(id: "music-menu", label: "Music Menu", showing: music.catalog == nil ? [] :
            [section.rawValue, model.musicSort.rawValue, "\(model.musicSortReversed)"]) {
            if music.catalog != nil { sortMenu }
        }
        .tabBackground()
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
        .onAppear { music.prepare() }
    }

    private var sortMenu: some View {
        @Bindable var model = model
        let sort = model.musicSort
        return Menu("Sort Music", systemImage: "arrow.up.arrow.down") {
            Picker("Sort by", selection: $model.musicSort) {
                ForEach(section.sorts, id: \.self) { option in
                    Text(option.title).tag(option)
                }
            }
            .pickerStyle(.inline)
            Divider()
            Picker("Direction", selection: $model.musicSortReversed) {
                Text(sort.direction(reversed: false)).tag(false)
                Text(sort.direction(reversed: true)).tag(true)
            }
            .pickerStyle(.inline)
        }
        .accessibilityValue("\(sort.title), \(sort.direction(reversed: model.musicSortReversed))")
        .accessibilityIdentifier("music-sort")
    }

    private var access: some View {
        ContentUnavailableView {
            Label("Music on This iPhone", systemImage: "music.note.list")
        } description: {
            Text(music.access == .restricted ? "Music access is restricted on this iPhone." :
                 "Allow access to browse your library and play available songs. Your library stays on this iPhone.")
        } actions: {
            if music.access == .denied, let url = URL(string: UIApplication.openSettingsURLString) {
                Link("Open Settings", destination: url)
            } else if music.access == .notDetermined {
                Button("Allow Music Access") { Task { await music.request() } }.buttonStyle(.borderedProminent)
            }
        }
    }

    private func browser(_ catalog: MusicCatalog) -> some View {
        @Bindable var model = model
        let order = Order(catalogID: catalog.id, section: section, sort: model.musicSort,
                          reversed: model.musicSortReversed)
        // The index already has name order. Other sorts run once per change,
        // independently of search text, artwork and player updates.
        let rows = order.usesIndex ? Listing(catalog, order: order) : listing
        return List {
            Section {
                Picker("Browse", selection: $model.musicSection) {
                    ForEach(MusicSection.allCases, id: \.self) { Text($0.rawValue).tag($0) }
                }
                .pickerStyle(.segmented)
                .listRowInsets(EdgeInsets())
                .listRowBackground(Color.clear)
                if music.readFailed {
                    Button("Refresh failed. Try again") { music.refresh() }
                }
            }
            if let rows, rows.order == order {
                results(rows)
            } else {
                ProgressView("Sorting music…").listRowBackground(Color.clear)
            }
        }
        .task(id: order) {
            guard !order.usesIndex else { listing = nil; return }
            let result = await Task.detached(priority: .userInitiated) {
                Listing(catalog, order: order)
            }.value
            guard !Task.isCancelled else { return }
            listing = result
        }
        .searchable(text: $search, prompt: "Search \(section.rawValue.lowercased())")
        .refreshable { await music.rescan() }
    }

    @ViewBuilder private func results(_ rows: Listing) -> some View {
        if section == .songs {
            let tracks = search.isEmpty ? rows.songs : rows.songs.filter { $0.matches(search) }
            if tracks.isEmpty { empty }
            else { MusicTracks(music: music, songs: tracks) }
        } else {
            let groups = search.isEmpty ? rows.groups : rows.groups.filter { $0.name.localizedStandardContains(search) }
            if groups.isEmpty { empty }
            ForEach(groups) { group in
                NavigationLink {
                    MusicCollection(music: music, section: section, id: group.id)
                } label: {
                    HStack(spacing: 12) {
                        if let first = group.songs.first { SongCover(song: first, size: 60) }
                        VStack(alignment: .leading, spacing: 4) {
                            Text(group.name).font(.headline)
                            if section == .albums {
                                Text(group.albumArtist).lineLimit(1).foregroundStyle(.secondary)
                            }
                            Text(songCount(group.songs.count)).font(.caption).foregroundStyle(.secondary)
                        }
                    }
                }
                .accessibilityIdentifier("music-group-\(group.id)")
                .contextMenu {
                    Button("Play", systemImage: "play.fill") { music.play(group.songs) }
                    QueueActions(music: music, songs: group.songs)
                }
            }
            .rowsOverBackground()
        }
    }

    private var empty: some View {
        ContentUnavailableView {
            Label(search.isEmpty ? "No Available \(section.rawValue)" : "No Matches", systemImage: "music.note")
        } description: {
            Text(search.isEmpty ? "Try downloading songs in Music. Some downloads can only play in Apple Music." : "Try a different search.")
        }
        .listRowBackground(Color.clear)
    }
}

private func songCount(_ count: Int) -> String {
    count == 1 ? "1 song" : "\(count.formatted()) songs"
}

private struct MusicCollection: View {
    let music: MusicPlayer
    let section: MusicSection
    let id: UInt64
    @State private var confirmingClear = false

    var body: some View {
        Group {
            if let catalog = music.catalog, let group = catalog.groups(in: section).first(where: { $0.id == id }) {
                List {
                    if let song = group.songs.first {
                        VStack(spacing: 12) {
                            SongCover(song: song, size: 196)
                            Text(group.name).font(.title2.bold())
                            if section == .albums { Text(group.albumArtist).foregroundStyle(.secondary) }
                        }
                        .multilineTextAlignment(.center)
                        .frame(maxWidth: .infinity)
                        .listRowBackground(Color.clear)
                    }
                    MusicTracks(music: music, songs: group.songs)
                }
                .appMenu(id: "music-collection-menu", label: "\(group.name) Menu", showing: catalog.id) {
                    QueueActions(music: music, songs: group.songs)
                    ClearUpNextButton(confirming: $confirmingClear)
                }
                .clearUpNextConfirmation($confirmingClear)
            } else {
                ContentUnavailableView("No Longer Available", systemImage: "music.note")
            }
        }
        .navigationBarTitleDisplayMode(.inline)
        .tabBackground()
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

private struct QueueActions: View {
    let music: MusicPlayer
    let songs: [Song]

    var body: some View {
        Button("Play Next", systemImage: "text.line.first.and.arrowtriangle.forward") {
            music.enqueue(songs, next: true)
        }
        Button("Play Last", systemImage: "text.line.last.and.arrowtriangle.forward") {
            music.enqueue(songs, next: false)
        }
    }
}

private struct MusicTracks: View {
    let music: MusicPlayer
    let songs: [Song]

    var body: some View {
        Section {
            ForEach(songs.indices, id: \.self) { index in
                let song = songs[index]
                Button { music.play(songs, at: index) } label: {
                    HStack(spacing: 12) {
                        SongCover(song: song, size: 48)
                        SongTitle(song: song)
                        if music.current?.id == song.id {
                            Image(systemName: "waveform").foregroundStyle(.tint)
                        }
                        Text(Clock.format(song.duration)).font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                    }
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityIdentifier("song-\(song.id)")
                .contextMenu {
                    Button("Play", systemImage: "play.fill") { music.play(songs, at: index) }
                    QueueActions(music: music, songs: [song])
                }
            }
            .rowsOverBackground()
        } header: {
            VStack(alignment: .leading, spacing: 12) {
                HStack(spacing: 12) {
                    Button { music.play(songs) } label: {
                        Label("Play", systemImage: "play.fill").frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier("music-play-all")
                    Button { music.play(songs, shuffled: true) } label: {
                        Label("Shuffle", systemImage: "shuffle").frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.bordered)
                    // Bordered's own tint is too faint to read over a photo.
                    .background(.background, in: .capsule)
                    .accessibilityIdentifier("music-shuffle")
                }
                .font(.headline)
                .buttonBorderShape(.capsule)
                .controlSize(.large)
                // Color.primary: in a header, plain .primary is the header's grey.
                Text(songCount(songs.count)).foregroundStyle(Color.primary)
                    .accessibilityIdentifier("music-song-count")
            }
            .padding(.bottom, 4)
            .textCase(nil)
        }
    }
}

private struct SongTitle: View {
    let song: Song
    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(song.title).font(.subheadline.weight(.semibold))
            Text(song.artist).font(.caption).foregroundStyle(.secondary)
        }
        .lineLimit(1)
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

private struct SongCover: View {
    @Environment(AppModel.self) private var model
    let song: Song
    let size: CGFloat
    @State private var image: UIImage?

    var body: some View {
        CoverImage(image: image)
            .frame(width: size, height: size)
            .task(id: song.id) {
                image = nil
                let result = await model.music.source.cover(song.id, pixels: size > 64 ? 640 : 160)
                if !Task.isCancelled { image = result }
            }
    }
}

private struct CoverImage: View {
    let image: UIImage?

    var body: some View {
        ZStack {
            Color.secondary.opacity(0.14)
            if let image {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                Image(systemName: "music.note").foregroundStyle(.secondary)
            }
        }
        .aspectRatio(1, contentMode: .fit)
        .clipShape(RoundedRectangle(cornerRadius: 9))
        .accessibilityHidden(true)
    }
}

struct MusicBar: View {
    let music: MusicPlayer
    let song: Song
    @State private var expanded = false

    var body: some View {
        HStack(spacing: 8) {
            Button { expanded = true } label: {
                HStack(spacing: 10) {
                    CoverImage(image: music.artwork).frame(width: 44, height: 44)
                    SongTitle(song: song)
                }
                .contentShape(Rectangle())
            }
            .accessibilityIdentifier("music-player")
            MusicToggle(music: music)
            Button { music.next() } label: {
                Image(systemName: "forward.fill").font(.title2).frame(width: 44, height: 44)
            }
            .accessibilityLabel("Next Song")
        }
        .buttonStyle(.plain)
        .padding(10)
        .glassEffect(.regular.interactive(), in: .capsule)
        .padding(.horizontal)
        .padding(.bottom, 4)
        .sheet(isPresented: $expanded) { MusicDetails(music: music).coversLibrary() }
        .onChange(of: music.problem) { if music.problem != nil { expanded = true } }
    }
}

private struct MusicToggle: View {
    let music: MusicPlayer
    var body: some View {
        Button {
            if music.playing { music.pause() } else { music.resume() }
        } label: {
            Image(systemName: music.playing ? "pause.circle.fill" : "play.circle.fill")
                .font(.system(size: 42)).frame(width: 48, height: 48)
        }
        .accessibilityLabel(music.playing ? "Pause Music" : "Play Music")
    }
}

private struct MusicDetails: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let music: MusicPlayer
    @State private var dragging: Double?
    @State private var confirmingClear = false

    var body: some View {
        NavigationStack {
            List {
                if let song = music.current {
                    VStack(spacing: 10) {
                        CoverImage(image: music.artwork).frame(maxWidth: 248, maxHeight: 248)
                            .shadow(color: .black.opacity(0.15), radius: 10, y: 5)
                        Text(song.title).font(.title2.bold()).accessibilityIdentifier("playing-song")
                        Text("\(song.artist) · \(song.album)").foregroundStyle(.secondary)
                        if let problem = music.problem { Text(problem).foregroundStyle(.red) }
                        timeline(song)
                        transport
                    }
                    .multilineTextAlignment(.center)
                    .frame(maxWidth: .infinity)
                    .listRowBackground(Color.clear)
                    .id(song.id)
                }
                Section {
                    if !music.queue.upcoming.isEmpty {
                        UpcomingTracks(music: music)
                    } else if !model.player.pending.isEmpty {
                        PendingRows()
                    } else {
                        Text("End of Queue").foregroundStyle(.secondary)
                    }
                } header: {
                    HStack {
                        Text("Up Next")
                        Spacer()
                        if model.hasUpcomingItems {
                            Button("Clear") { confirmingClear = true }
                                .font(.subheadline)
                                .accessibilityLabel("Clear Up Next")
                                .accessibilityIdentifier("playing-clear")
                        }
                    }
                }
            }
            .clearUpNextConfirmation($confirmingClear)
            .navigationTitle("Now Playing")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                SheetBack(label: "Close Now Playing", id: "music-close") { dismiss() }
                ToolbarItem(placement: .topBarTrailing) {
                    Button { music.stop(); dismiss() } label: { Text("Stop Music").roomForButtonShapes() }
                }
            }
        }
    }

    private func timeline(_ song: Song) -> some View {
        TimelineView(.periodic(from: .now, by: 1)) { _ in
            let duration = max(1, song.duration)
            let elapsed = min(duration, dragging ?? music.position)
            Slider(value: Binding(get: { elapsed }, set: { dragging = $0 }), in: 0...duration) { editing in
                if !editing, let target = dragging { music.seek(target); dragging = nil }
            }
            .accessibilityLabel("Song Position")
            HStack {
                Text(Clock.format(elapsed))
                Spacer()
                Text(Clock.format(duration))
            }
            .font(.caption.monospacedDigit())
            .foregroundStyle(.secondary)
        }
    }

    private var transport: some View {
        HStack(spacing: 4) {
            Button { music.cycleRepeat() } label: {
                Image(systemName: music.queue.repeatMode == .one ? "repeat.1" : "repeat")
                    .foregroundStyle(music.queue.repeatMode == .off ? Color.secondary : Color.accentColor)
                    .frame(width: 44, height: 44)
            }
            .disabled(!model.player.pending.isEmpty)
            .accessibilityLabel("Repeat")
            .accessibilityValue(String(describing: music.queue.repeatMode))
            Spacer()
            Button { music.previous() } label: { Image(systemName: "backward.fill").frame(width: 44, height: 44) }
                .accessibilityLabel("Previous Song")
            MusicToggle(music: music)
                .accessibilityIdentifier("music-detail-toggle")
            Button { music.next() } label: { Image(systemName: "forward.fill").frame(width: 44, height: 44) }
                .accessibilityLabel("Next Song")
                .accessibilityIdentifier("music-detail-next")
            Spacer()
            Button { music.seek(0) } label: { Image(systemName: "arrow.counterclockwise").frame(width: 44, height: 44) }
                .accessibilityLabel("Restart Song")
        }
        .font(.title2)
        .buttonStyle(.plain)
    }
}

struct UpcomingTracks: View {
    let music: MusicPlayer

    var body: some View {
        let upcoming = music.queue.upcoming
        ForEach(upcoming.indices, id: \.self) { index in
            if let song = music.catalog?.song(id: upcoming[index]) {
                Button { music.select(index) } label: {
                    HStack {
                        SongCover(song: song, size: 44)
                        SongTitle(song: song)
                    }
                }
                .buttonStyle(.plain)
            }
        }
        .onDelete { offsets in
            let start = music.queue.index + 1
            for offset in offsets.reversed() { music.remove(start + offset) }
        }
    }
}
