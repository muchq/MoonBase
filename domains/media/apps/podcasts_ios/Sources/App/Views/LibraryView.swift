import PodcastKit
import SwiftUI
import UniformTypeIdentifiers

struct LibraryView: View {
    @Environment(AppModel.self) private var model
    @State private var query = ""
    @FocusState private var searchFocused: Bool
    @State private var opened: URL?
    /// The query last sent to the directory. Returning to this screen
    /// restarts `.task`; an unchanged query is neither searched nor opened again.
    @State private var lastRun: String?
    @State private var importing = false
    @State private var shortcut: AppTab?
    @State private var folderToDelete: Folder?
    @State private var renaming = false
    @State private var folderToRename: Folder?

    private func search() async {
        lastRun = query
        await model.search.run(query)
    }

    var body: some View {
        NavigationStack {
            let _ = RedrawLog.note("LibraryView")
            let layout = model.libraryLayout
            // What the tab bar holds isn't repeated in the menu.
            let tabs = model.tabs
            let unshown = model.tabOrder.filter { !tabs.contains($0) }
            LibraryShelf(query: query, current: lastRun == query, folderToDelete: $folderToDelete, renaming: $renaming,
                         folderToRename: $folderToRename, importing: $importing, searchFocused: $searchFocused)
            .tabBackground()
            .searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always),
                        prompt: "Search podcasts or add RSS URL")
            .searchFocused($searchFocused)
            .textInputAutocapitalization(.never)
            .autocorrectionDisabled()
            .task(id: query) {
                // Typing cancels the previous task, so this is the debounce.
                guard query != lastRun else { return }
                do { try await Task.sleep(for: .milliseconds(300)) } catch { return }
                await search()
            }
            // A link is valid long before it's fully typed, so it opens on
            // Return or from its row in the results, never as you type.
            .onSubmit(of: .search) {
                Task {
                    await search()
                    if case .openFeed(let url) = model.search.state { opened = url }
                }
            }
            // Names the back button. The bar shows the leading title item below
            // instead: the system's large title is drawn on some devices and not
            // others, and a second title beside ours is the bug this avoids.
            .navigationTitle("TippyCasts")
            .navigationBarTitleDisplayMode(.inline)
            .navigationDestination(for: Int64.self) { id in
                if let podcast = model.podcast(id: id) { PodcastView(podcast: podcast) }
            }
            .navigationDestination(for: FolderRoute.self) { FolderView(folderID: $0.id) }
            .navigationDestination(for: URL.self) { FeedPreviewView(feedURL: $0) }
            .navigationDestination(item: $opened) { FeedPreviewView(feedURL: $0) }
            .navigationDestination(item: $shortcut) { TabDestination(tab: $0) }
            .toolbar {
                ToolbarItem(placement: .principal) { Color.clear.frame(width: 0, height: 0) }
                ToolbarItem(placement: .topBarLeading) {
                    HStack(spacing: 10) {
                        // On the icon, not beside the title: a wider bar
                        // folds the title and menu into an overflow button.
                        AppIconImage(size: 34).overlay { RefreshSpinner() }
                        Text("TippyCasts").font(.largeTitle.bold()).dynamicTypeSize(...DynamicTypeSize.xxxLarge)
                            .lineLimit(1).minimumScaleFactor(0.65)
                    }
                    .accessibilityElement(children: .combine)
                    .accessibilityAddTraits(.isHeader)
                    .accessibilityIdentifier("library-title")
                }
                .sharedBackgroundVisibility(.hidden)
            }
            .appMenu(id: "library-menu", label: "Library Menu", showing: [layout.rawValue] + unshown.map(\.rawValue)) {
                Button(layout == .grid ? "View as List" : "View as Grid",
                       systemImage: layout == .grid ? "list.bullet" : "square.grid.3x3") {
                    model.libraryLayout = layout == .grid ? .list : .grid
                }
                ForEach(unshown) { tab in
                    Button(tab == .transcripts ? "Search Transcripts" : tab.title,
                           systemImage: tab.systemImage) { shortcut = tab }
                }
                Button("New Folder", systemImage: "folder.badge.plus") {
                    RedrawLog.note("New Folder pressed")
                    model.requestNewFolder()
                }
                Button("Sort Folders A–Z", systemImage: "arrow.up.arrow.down") { model.sortFoldersAlphabetically() }
                Button("Sort Unfiled A–Z", systemImage: "arrow.up.arrow.down") {
                    model.sortPodcastsAlphabetically(in: nil)
                }
            }
            .deleteFolderConfirmation($folderToDelete)
            .folderNameAlert("Rename Folder", isPresented: $renaming, initial: folderToRename?.name ?? "", renaming: folderToRename?.id) { name in
                if let folder = folderToRename { model.renameFolder(folder, to: name) }
            }
            .safeAreaInset(edge: .bottom) {
                // Typing needs the room above the keyboard more.
                if !searchFocused { MiniPlayer() }
            }
        }
        .fileImporter(isPresented: $importing, allowedContentTypes: Self.opmlTypes) { result in
            if case .success(let url) = result, let data = model.readImport(url) {
                // Offered while the library is empty: nothing of yours to replace.
                Task { await model.importOPML(data, replacingSettings: true) }
            }
        }
        .folderNameAlert("New Folder", isPresented: Binding(
            get: { model.isNamingFolder },
            set: { model.isNamingFolder = $0 }
        )) { model.saveNewFolder(named: $0) }
        .confirmationDialog(
            "Unsubscribe from \u{201C}\(model.unsubscribing?.title ?? "")\u{201D}?",
            isPresented: Binding(get: { model.unsubscribing != nil }, set: { if !$0 { model.unsubscribing = nil } }),
            titleVisibility: .visible,
            presenting: model.unsubscribing
        ) { podcast in
            Button("Unsubscribe", role: .destructive) { model.unsubscribe(podcast) }
        } message: { _ in
            Text("Its episodes, downloads and listening history go too.")
        }
    }

    static let opmlTypes: [UTType] = [UTType(filenameExtension: "opml"), .xml, .data].compactMap { $0 }
}

/// Apart from `LibraryView` for the same reason as `LibraryShelf`.
private struct RefreshSpinner: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        if model.isRefreshing { ProgressView().accessibilityIdentifier("library-refreshing") }
    }
}

/// What a reload changes, apart from `LibraryView`: redrawing that would
/// redraw its menu too, and an open menu drops the tap that's under way.
private struct LibraryShelf: View {
    @Environment(AppModel.self) private var model
    let query: String
    /// Whether the query has been sent to the directory.
    let current: Bool
    @Binding var folderToDelete: Folder?
    @Binding var renaming: Bool
    @Binding var folderToRename: Folder?
    @Binding var importing: Bool
    @FocusState.Binding var searchFocused: Bool

    var body: some View {
        let _ = RedrawLog.note("LibraryShelf")
        let shelf = model.shelf
        let layout = model.libraryLayout
        let searching = SearchInput(query) != nil
        // The shelf stays under the results: swapping it out on the first
        // letter can lose the next one typed.
        ZStack {
            Group {
            if layout == .grid {
                ScrollView {
                    ShelfGrid(rows: shelf.rows, move: { if let order = model.shelf.moving($0, onto: $1) { model.reorder(order) } }, rename: { folder in
                        folderToRename = folder
                        renaming = true
                    }, delete: { folderToDelete = $0 }, file: { id, target in
                        model.shelf.filing(id, into: target).map { filed in { model.move(filed.podcast, to: filed.folderID) } }
                    })
                }
            } else {
                List {
                        // One ForEach: a List fires only the first of several onMoves.
                        ForEach(shelf.rows) { row in
                            switch row {
                            case .folder(let entry):
                                NavigationLink(value: FolderRoute(id: entry.id)) {
                                    FolderRow(entry: entry)
                                }
                                .contextMenu {
                                    Button("Rename", systemImage: "pencil") {
                                        folderToRename = entry.folder
                                        renaming = true
                                    }
                                    Button("Delete Folder", systemImage: "trash", role: .destructive) { folderToDelete = entry.folder }
                                }
                                .swipeActions(allowsFullSwipe: false) {
                                    Button("Delete Folder", role: .destructive) { folderToDelete = entry.folder }
                                }
                            case .podcast(let podcast):
                                NavigationLink(value: podcast.id) {
                                    PodcastRow(podcast: podcast)
                                }
                                .contextMenu { PodcastActions(podcast: podcast) }
                                .swipeActions {
                                    Button("Unsubscribe") { model.unsubscribing = podcast }.tint(.red)
                                }
                            }
                        }
                        .onMove { model.reorder(shelf.moving($0, to: $1)) }
                        .rowsOverBackground()
                }
                .listStyle(.plain)
            }
            }
            .opacity(searching ? 0 : 1)
            .allowsHitTesting(!searching)
            .accessibilityHidden(searching)
            if searching {
                List { SearchResults(query: query, current: current) }.listStyle(.plain)
            }
        }
        .refreshable { await model.refreshAll() }
        .overlay {
            if !searching && model.podcasts.isEmpty && model.folders.isEmpty {
                ContentUnavailableView {
                    Label("No podcasts", systemImage: "antenna.radiowaves.left.and.right")
                } description: {
                    Text("Search, paste a feed URL, or import an OPML export from your old app.")
                } actions: {
                    Button("Search") { searchFocused = true }
                    Button("Import OPML") { importing = true }
                }
            }
        }
    }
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
