import PodcastKit
import SwiftUI
import UniformTypeIdentifiers

struct LibraryView: View {
    var body: some View {
        if probe("stack") { NavigationStack { LibraryScreen() } } else { LibraryScreen() }
    }
}

private struct MaybeStack<C: View>: View {
    @ViewBuilder let content: C
    var body: some View {
        if probe("stack") { content } else { NavigationStack { content } }
    }
}

struct LibraryScreen: View {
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
        MaybeStack {
            let shelf = model.shelf
            let layout = model.libraryLayout
            let searching = SearchInput(query) != nil
            // What the tab bar holds isn't repeated in the menu.
            let tabs = model.tabs
            let unshown = model.tabOrder.filter { !tabs.contains($0) }
            Group {
                if layout == .grid && !searching {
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
                        if searching {
                            SearchResults(query: query, current: lastRun == query)
                        } else {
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
                    }
                    .listStyle(.plain)
                }
            }
            .without("background") { $0.tabBackground() }
            .without("search") { $0.searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always),
                        prompt: "Search podcasts or add RSS URL")
            .searchFocused($searchFocused) }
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
                if !probe("principal") { ToolbarItem(placement: .principal) { Color.clear.frame(width: 0, height: 0) } }
                if !probe("leading") { ToolbarItem(placement: .topBarLeading) {
                    HStack(spacing: 10) {
                        // On the icon, not beside the title: a wider bar
                        // folds the title and menu into an overflow button.
                        AppIconImage(size: 34)
                            .overlay {
                                if model.isRefreshing {
                                    ProgressView().accessibilityIdentifier("library-refreshing")
                                }
                            }
                        Text("TippyCasts").font(.largeTitle.bold()).dynamicTypeSize(...DynamicTypeSize.xxxLarge)
                            .lineLimit(1).minimumScaleFactor(0.65)
                    }
                    .accessibilityElement(children: .combine)
                    .accessibilityAddTraits(.isHeader)
                    .accessibilityIdentifier("library-title")
                }
                .sharedBackgroundVisibility(.hidden) }
            }
            .appMenu(id: "library-menu", label: "Library Menu", showing: [layout.rawValue] + unshown.map(\.rawValue)) {
                if !probe("items") {
                Button(layout == .grid ? "View as List" : "View as Grid",
                       systemImage: layout == .grid ? "list.bullet" : "square.grid.3x3") {
                    model.libraryLayout = layout == .grid ? .list : .grid
                }
                ForEach(unshown) { tab in
                    Button(tab == .transcripts ? "Search Transcripts" : tab.title,
                           systemImage: tab.systemImage) { shortcut = tab }
                }
                Button("New Folder", systemImage: "folder.badge.plus") { model.requestNewFolder() }
                Button("Sort Folders A–Z", systemImage: "arrow.up.arrow.down") { model.sortFoldersAlphabetically() }
                Button("Sort Unfiled A–Z", systemImage: "arrow.up.arrow.down") {
                    model.sortPodcastsAlphabetically(in: nil)
                }
                }
            }
            .deleteFolderConfirmation($folderToDelete)
            .folderNameAlert("Rename Folder", isPresented: $renaming, initial: folderToRename?.name ?? "", renaming: folderToRename?.id) { name in
                if let folder = folderToRename { model.renameFolder(folder, to: name) }
            }
            .without("refresh") { $0.refreshable { await model.refreshAll() } }
            .safeAreaInset(edge: .bottom) {
                // Typing needs the room above the keyboard more.
                if !searchFocused && !probe("inset") { MiniPlayer() }
            }
        }
        .fileImporter(isPresented: $importing, allowedContentTypes: Self.opmlTypes) { result in
            if case .success(let url) = result {
                Task { await model.importOPML(from: url) }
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

func probe(_ name: String) -> Bool { ProcessInfo.processInfo.arguments.contains("-no-" + name) }
extension View {
    @ViewBuilder func without(_ name: String, @ViewBuilder _ change: (Self) -> some View) -> some View {
        if probe(name) { self } else { change(self) }
    }
}
